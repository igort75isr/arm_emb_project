import time
import unittest

from test.support import SystemHarness, wait_until

INSIDE = "START 32.0779 34.7741"
STATUS = "SELECT status FROM customer_data ORDER BY session_id"


class CustomerRecordsTest(unittest.TestCase):
    def wait_for_status(self, system, *expected):
        rows = [(status,) for status in expected]
        wait_until(lambda: system.query(STATUS) == rows, f"status {expected}")

    def test_session_creates_one_complete_row(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE)
            self.wait_for_status(system, "ACTIVE")
            time.sleep(1.1)
            reply = system.request("END")
            self.wait_for_status(system, "COMPLETED")
            row = system.query(
                "SELECT customer_id, latitude, longitude, city, lot_name, "
                "price_per_minute, duration_sec, fee FROM customer_data"
            )
            self.assertEqual(
                row, [("127.0.0.1", 32.0779, 34.7741, "Tel Aviv", "Dizengoff", 25, 1, 25)]
            )
            self.assertIn("duration_sec=1 price=0.25", reply)
            (started, ended), = system.query(
                "SELECT started_at, ended_at FROM customer_data"
            )
            self.assertLess(started, ended)

    def test_clients_have_separate_rows(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE, "127.0.0.2")
            system.request(INSIDE, "127.0.0.3")
            system.request("END", "127.0.0.2")
            self.wait_for_status(system, "COMPLETED", "ACTIVE")
            self.assertEqual(
                system.query("SELECT customer_id FROM customer_data ORDER BY session_id"),
                [("127.0.0.2",), ("127.0.0.3",)],
            )
            table = system.updater("customers").stdout
            self.assertEqual(len(table.splitlines()), 3)
            self.assertIn("127.0.0.2", table)

    def test_rejected_requests_create_no_rows(self):
        with SystemHarness() as system:
            system.add_lot()
            for line in ("END", "START 0 0", "START x", "PAUSE"):
                self.assertTrue(system.request(line).startswith("ERROR"))
            system.request(INSIDE)
            system.request(INSIDE)
            self.wait_for_status(system, "ACTIVE")

    def test_stop_saves_waiting_records(self):
        # The database reads shared memory only once in 10 minutes by itself.
        with SystemHarness(config="db_sync_interval_ms = 600000\n") as system:
            system.add_lot()
            system.request(INSIDE)
            system.request("END")
            self.assertEqual(system.query(STATUS), [])
            system.stop_database()
            self.assertEqual(system.database.returncode, 0)
            self.assertEqual(system.query(STATUS), [("COMPLETED",)])
            system.stop()
            self.assertEqual(system.process.returncode, 0)

    def test_server_stop_waits_for_the_database(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE)
            system.request("END")
            system.stop()
            self.assertEqual(system.query(STATUS), [("COMPLETED",)])

    def test_records_wait_while_the_database_is_stopped(self):
        with SystemHarness() as system:
            system.add_lot()
            system.stop_database()
            system.request(INSIDE)
            system.request("END")
            system.stop()
            system.start_database()
            self.wait_for_status(system, "COMPLETED")

    def test_server_crash_interrupts_active_sessions(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE)
            system.process.kill()
            system.process.wait()
            system.start_server()
            self.wait_for_status(system, "INTERRUPTED")
            self.assertEqual(system.request("END"), "ERROR NO_ACTIVE_PARKING\n")
            self.assertTrue(system.request(INSIDE).startswith("OK"))
            self.wait_for_status(system, "INTERRUPTED", "ACTIVE")

    def test_restart_after_clock_rollback_interrupts_old_sessions(self):
        with SystemHarness() as system:
            system.add_lot()
            # As if earlier sessions were numbered while the clock was far ahead.
            system.stop()
            ahead = 4_000_000_000_000_000
            (system.directory / "next_session_id").write_text(f"{ahead}\n")
            system.start_server()
            system.request(INSIDE)
            self.wait_for_status(system, "ACTIVE")
            system.process.kill()
            system.process.wait()
            system.start_server()
            self.wait_for_status(system, "INTERRUPTED")
            system.request(INSIDE)
            self.wait_for_status(system, "INTERRUPTED", "ACTIVE")
            ids = [row[0] for row in system.query(
                "SELECT session_id FROM customer_data ORDER BY rowid")]
            self.assertEqual(ids[0], ahead)
            self.assertGreater(ids[1], ahead)

    def test_event_with_a_used_session_id_is_kept(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE)
            self.wait_for_status(system, "ACTIVE")
            used_id = system.query("SELECT session_id FROM customer_data")[0][0]
            system.stop()
            # As if an old copy of this file was put back.
            (system.directory / "next_session_id").write_text(f"{used_id}\n")
            system.start_server()
            system.request(INSIDE, "127.0.0.2")
            system.request(INSIDE, "127.0.0.3")
            wait_until(
                lambda: len(system.query("SELECT * FROM customer_data")) == 2,
                "the event after the conflict is stored",
            )
            self.assertEqual(
                system.query(
                    "SELECT session_id, customer_id, event FROM conflicting_events"
                ),
                [(used_id, "127.0.0.2", "START")],
            )
            self.assertEqual(
                system.query("SELECT customer_id FROM customer_data ORDER BY session_id"),
                [("127.0.0.1",), ("127.0.0.3",)],
            )

    def test_full_queue_is_reported_and_keeps_the_session(self):
        # This memory has room for only a few events.
        config = "shm_size_bytes = 4096\nmax_lots = 4\n"
        with SystemHarness(config=config) as system:
            system.add_lot()
            system.stop_database()
            replies = []
            while not replies or replies[-1].startswith("OK"):
                self.assertLess(len(replies), 50)
                source = f"127.0.1.{len(replies) + 1}"
                replies.append(system.request(INSIDE, source))
            self.assertEqual(replies[-1], "ERROR DATABASE_BUSY\n")
            self.assertEqual(system.request("END", "127.0.1.1"), "ERROR DATABASE_BUSY\n")
            system.start_database()
            accepted = len(replies) - 1
            self.wait_for_status(system, *["ACTIVE"] * accepted)
            self.assertTrue(system.request("END", "127.0.1.1").startswith("OK"))


if __name__ == "__main__":
    unittest.main()
