import shutil
import subprocess
import unittest

from test.support import SystemHarness, wait_until

INSIDE = "START 32.0779 34.7741"


class LoggingTest(unittest.TestCase):
    def test_database_open_failure_is_an_error(self):
        with SystemHarness() as system:
            system.stop_database()
            system.database_file.unlink()
            system.database_file.mkdir()
            result = subprocess.run(
                [system.build / "parking-db", "-c", system.config],
                capture_output=True,
                timeout=5,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertRegex(
                system.database_log.read_text(), r"Z ERROR +parking-db  .*cannot open"
            )

    def test_price_updates_are_logged(self):
        with SystemHarness() as system:
            system.add_lot()
            system.updater("remove", "--city", "Tel Aviv", "--lot", "Nowhere")
            for program in ("parking-db", "parking-price-updater"):
                log = (system.directory / "log" / f"{program}.log").read_text()
                self.assertRegex(log, rf"Z INFO +{program}  .*applied.*Dizengoff")
                self.assertRegex(log, rf"Z WARNING +{program}  .*rejected.*Nowhere")

    def test_configured_level_hides_info(self):
        with SystemHarness(config="log_level = warning\n") as system:
            system.request("PAUSE")
            log = system.server_log.read_text()
            self.assertIn("WARNING", log)
            self.assertNotIn("INFO", log)

    @unittest.skipUnless(shutil.which("journalctl"), "needs the systemd journal")
    def test_messages_reach_the_journal_with_their_priority(self):
        def journal(server, priority):
            command = [
                "journalctl", "-t", "parking-server", f"_PID={server.process.pid}",
                "-p", priority, "-o", "cat", "--no-pager",
            ]
            return subprocess.run(command, capture_output=True, text=True).stdout

        with SystemHarness(config="log_to_journal = yes\n") as system:
            system.add_lot()
            system.request(INSIDE)
            system.request("PAUSE")
            wait_until(
                lambda: "UNKNOWN_COMMAND" in journal(system, "warning..warning"),
                "warning in the journal",
            )
            self.assertIn("parking started", journal(system, "info..info"))
            self.assertNotIn("parking started", journal(system, "warning"))


if __name__ == "__main__":
    unittest.main()
