import contextlib
import itertools
import json
import os
from pathlib import Path
import signal
import socket
import sqlite3
import subprocess
import tempfile
import time


def _process_executable(pid):
    try:
        return Path(f"/proc/{pid}/exe").resolve(strict=True)
    except (FileNotFoundError, PermissionError, OSError):
        return None


def _is_stopped(pid):
    try:
        status = Path(f"/proc/{pid}/stat").read_text()
    except (FileNotFoundError, PermissionError, OSError):
        return True
    return status[status.rfind(")") + 2] == "Z"


def stop_existing_server(binary):
    executable = Path(binary).resolve(strict=True)
    pids = [
        int(entry.name)
        for entry in Path("/proc").iterdir()
        if entry.name.isdigit()
        and int(entry.name) != os.getpid()
        and _process_executable(int(entry.name)) == executable
    ]

    for pid in pids:
        try:
            os.kill(pid, signal.SIGTERM)
        except ProcessLookupError:
            continue
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and not _is_stopped(pid):
            time.sleep(0.05)
        if not _is_stopped(pid):
            raise RuntimeError(f"server process {pid} did not stop after SIGTERM")


# Parking lots that the server loads at startup: city,lot,lat,lon,radius,price.
DEFAULT_LOTS = (
    "Test City,First,10,20,100,0.25\n"
    "San Francisco,Market Street,37.7749,-122.4194,100,0.10\n"
)


_numbers = itertools.count()


class ServerHarness:
    def __init__(self, lots=DEFAULT_LOTS, config=""):
        binary = os.environ.get("PARKING_SERVER")
        if not binary:
            raise RuntimeError("PARKING_SERVER must point to the LOCAL_UT executable")
        self.binary = str(Path(binary).resolve(strict=True))
        self._temporary_directory = None
        self.process = None
        self._log = None
        self.port = None
        self.record_file = None
        self.lots = lots
        self.extra_config = config
        self.shm_name = f"parking-ut-{os.getpid()}-{next(_numbers)}"

    def __enter__(self):
        stop_existing_server(self.binary)
        self._temporary_directory = tempfile.TemporaryDirectory(
            prefix="parking-server-ut-"
        )
        self.record_file = Path(self._temporary_directory.name) / "records.jsonl"
        with socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            self.port = reservation.getsockname()[1]

        environment = os.environ.copy()
        environment["LOCAL_UT_RECORD_FILE"] = str(self.record_file)
        directory = Path(self._temporary_directory.name)
        self.directory = directory
        (directory / "prices.csv").write_text(self.lots, encoding="utf-8")
        self.server_log = directory / "log" / "parking-server.log"
        self.config = directory / "parking.conf"
        self.config.write_text(self.config_text(), encoding="utf-8")
        self._log = open(
            Path(self._temporary_directory.name) / "server.log",
            "w",
            encoding="utf-8",
        )
        try:
            self.start_processes(environment)
            return self
        except Exception:
            self.__exit__(None, None, None)
            raise

    def start_processes(self, environment):
        self.start_server(environment)

    def start_server(self, environment=None):
        self.process = subprocess.Popen(
            [self.binary, "-c", str(self.config), "-p", str(self.port)],
            env=environment,
            stdout=self._log,
            stderr=subprocess.STDOUT,
        )
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                self._log.flush()
                raise RuntimeError(
                    f"server exited during startup:\n"
                    f"{Path(self._log.name).read_text(encoding='utf-8')}"
                )
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=0.1):
                    return
            except OSError:
                time.sleep(0.05)
        raise RuntimeError("server did not start listening within 5 seconds")

    def config_text(self):
        return (
            "data_dir = .\nlog_dir = log\nlog_to_journal = no\n"
            f"shm_name = /{self.shm_name}\n{self.extra_config}"
        )

    def request(self, line, source="127.0.0.1"):
        """Sends one line. Another source address acts as another customer."""
        with socket.create_connection(
            ("127.0.0.1", self.port), timeout=2, source_address=(source, 0)
        ) as client:
            client.settimeout(2)
            client.sendall((line + "\n").encode("ascii"))
            response = bytearray()
            while not response.endswith(b"\n"):
                chunk = client.recv(1024)
                if not chunk:
                    break
                response.extend(chunk)
            return response.decode("ascii")

    def stop(self):
        if self.process is None or self.process.poll() is not None:
            return
        self.process.terminate()
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired as error:
            raise RuntimeError("test server did not stop after SIGTERM") from error

    def records(self):
        self.stop()
        if not self.record_file.exists():
            return []
        return [
            json.loads(line)
            for line in self.record_file.read_text(encoding="utf-8").splitlines()
        ]

    def __exit__(self, _exception_type, _exception, _traceback):
        try:
            self.stop()
        finally:
            Path("/dev/shm", self.shm_name).unlink(missing_ok=True)
            if self._log is not None:
                self._log.close()
            if self._temporary_directory is not None:
                self._temporary_directory.cleanup()


class SystemHarness(ServerHarness):
    """Runs the server and the database process, and calls the price updater."""

    def __init__(self, config=""):
        super().__init__(lots="", config="db_sync_interval_ms = 50\n" + config)
        self.build = Path(os.environ["PARKING_BUILD_DIR"])
        self.database = None

    def start_processes(self, environment):
        self.database_file = self.directory / "parking.db"
        self.database_log = self.directory / "log" / "parking-db.log"
        self.start_database()
        super().start_processes(environment)

    def start_database(self):
        self.database = subprocess.Popen(
            [self.build / "parking-db", "-c", self.config],
            stdout=self._log,
            stderr=subprocess.STDOUT,
        )
        wait_until(self._database_is_ready, "database start")

    def _database_is_ready(self):
        """The process writes its id to the pid file and creates the tables."""
        pid_file = self.directory / "parking-db.pid"
        if not pid_file.exists() or pid_file.read_text() != f"{self.database.pid}\n":
            return False
        try:
            self.query("SELECT 1 FROM price_updates")
        except sqlite3.OperationalError:
            return False
        return True

    def stop_database(self):
        if self.database is not None and self.database.poll() is None:
            self.database.terminate()
            self.database.wait(timeout=5)

    def updater_command(self, *arguments):
        program = self.build / "parking-price-updater"
        return [str(program), "-c", str(self.config), *map(str, arguments)]

    def updater(self, *arguments):
        return subprocess.run(
            self.updater_command(*arguments), capture_output=True, text=True, timeout=10
        )

    def change(self, *arguments):
        """Runs the price updater and requires that the change was applied."""
        result = self.updater(*arguments)
        if result.returncode != 0:
            raise AssertionError(f"updater exit {result.returncode}: {result.stderr}")

    def add_lot(self, lot="Dizengoff", lat=32.0779, lon=34.7741, radius=150, price=0.25):
        self.change("add", "--city", "Tel Aviv", "--lot", lot, "--lat", lat,
                    "--lon", lon, "--radius", radius, "--price", price)

    def query(self, sql):
        with contextlib.closing(sqlite3.connect(self.database_file)) as connection:
            return connection.execute(sql).fetchall()

    def __exit__(self, *exception):
        try:
            self.stop()
            self.stop_database()
        finally:
            super().__exit__(*exception)


def wait_until(condition, description, timeout=5):
    deadline = time.monotonic() + timeout
    while not condition():
        if time.monotonic() > deadline:
            raise AssertionError(f"timeout: {description}")
        time.sleep(0.02)
