import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SCRIPTS = Path(__file__).resolve().parents[2] / "scripts"
SERVICES = ("parking-db.service", "parking-server.service")


class ServiceScriptsTest(unittest.TestCase):
    """Runs the scripts with stand-ins for the commands that change the computer."""

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="parking-scripts-ut-")
        self.addCleanup(directory.cleanup)
        self.directory = Path(directory.name)
        self.units = self.directory / "config" / "systemd" / "user"
        self.calls = self.directory / "calls"
        commands = self.directory / "bin"
        commands.mkdir()
        for name in ("make", "systemctl", "loginctl"):
            command = commands / name
            command.write_text(f'#!/bin/sh\necho "{name} $*" >> "{self.calls}"\n')
            command.chmod(0o755)
        self.environment = dict(
            os.environ,
            PATH=f"{commands}:{os.environ['PATH']}",
            XDG_CONFIG_HOME=str(self.directory / "config"),
        )

    def run_script(self, name, *arguments):
        """Returns the exit code and the commands that the script called."""
        self.calls.write_text("")
        result = subprocess.run(
            [SCRIPTS / name, *arguments], env=self.environment, capture_output=True
        )
        return result.returncode, self.calls.read_text()

    def test_start_installs_and_starts_but_does_not_enable(self):
        code, calls = self.run_script("start.sh")
        self.assertEqual(code, 0)
        self.assertIn("restart " + " ".join(SERVICES), calls)
        self.assertNotIn("enable", calls)
        for service in SERVICES:
            unit = (self.units / service).read_text()
            self.assertIn(f'ExecStart="{SCRIPTS.parent}/build/local/', unit)
            self.assertIn("WantedBy=default.target", unit)

    def test_boot_option_enables_the_services(self):
        code, calls = self.run_script("start.sh", "--boot")
        self.assertEqual(code, 0)
        self.assertIn("systemctl --user enable " + " ".join(SERVICES), calls)
        self.assertIn("loginctl enable-linger", calls)
        self.assertIn("restart", calls)

    def test_unknown_option_changes_nothing(self):
        code, calls = self.run_script("start.sh", "--bot")
        self.assertEqual(code, 2)
        self.assertEqual(calls, "")

    def test_remove_disables_the_services(self):
        self.run_script("start.sh", "--boot")
        code, calls = self.run_script("stop.sh", "--remove")
        self.assertEqual(code, 0)
        self.assertIn("systemctl --user disable", calls)
        self.assertEqual(list(self.units.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
