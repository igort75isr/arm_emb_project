import subprocess
import unittest

from test.support import SystemHarness

LOT = ("--city", "Tel Aviv", "--lot", "Dizengoff")
INSIDE = "START 32.0779 34.7741"
MOVED = "START 32.0900 34.7800"


class PriceUpdatesTest(unittest.TestCase):
    def park(self, system, start=INSIDE, source="127.0.0.1"):
        """Parks for less than a minute and returns the END reply."""
        self.assertTrue(system.request(start, source).startswith("OK"))
        return system.request("END", source)

    def test_added_lot_is_charged(self):
        with SystemHarness() as system:
            self.assertEqual(system.request(INSIDE), "ERROR NO_PARKING_LOT\n")
            system.add_lot()
            self.assertIn("price=0.25 currency=ILS", self.park(system))

    def test_price_change_applies_without_restart(self):
        with SystemHarness() as system:
            system.add_lot()
            server_pid = system.process.pid
            for price in ("0.30", "1.00", "0.05"):
                system.change("update", *LOT, "--price", price)
                self.assertIn(f"price={price} ", self.park(system))
            self.assertIsNone(system.process.poll())
            self.assertEqual(system.process.pid, server_pid)
            self.assertEqual(
                system.query("SELECT center_lat, center_lon, radius_m FROM prices"),
                [(32.0779, 34.7741, 150)],
            )

    def test_moved_center_changes_where_parking_is_accepted(self):
        with SystemHarness() as system:
            system.add_lot()
            self.assertEqual(system.request(MOVED), "ERROR NO_PARKING_LOT\n")
            system.change("update", *LOT, "--lat", "32.09", "--lon", "34.78")
            self.assertEqual(system.request(INSIDE), "ERROR NO_PARKING_LOT\n")
            self.assertIn("price=0.25 ", self.park(system, MOVED))

    def test_negative_coordinates_are_accepted(self):
        with SystemHarness() as system:
            system.add_lot(lat="-33.5", lon="-70.25")
            self.assertIn("price=0.25 ", self.park(system, "START -33.5 -70.25"))

    def test_changed_radius_changes_the_zone(self):
        near = "START 32.0800 34.7741"  # 233 m from the center
        with SystemHarness() as system:
            system.add_lot()
            self.assertEqual(system.request(near), "ERROR NO_PARKING_LOT\n")
            system.change("update", *LOT, "--radius", 300)
            self.assertIn("OK PARKING_ENDED", self.park(system, near))

    def test_removed_lot_is_not_accepted(self):
        with SystemHarness() as system:
            system.add_lot()
            system.change("remove", *LOT)
            self.assertEqual(system.request(INSIDE), "ERROR NO_PARKING_LOT\n")
            self.assertEqual(system.query("SELECT * FROM prices"), [])

    def test_price_at_start_applies_while_parked(self):
        with SystemHarness() as system:
            system.add_lot()
            system.request(INSIDE)
            system.change("update", *LOT, "--price", "9.99")
            self.assertIn("price=0.25 ", system.request("END"))
            system.request(INSIDE)
            system.change("remove", *LOT)
            self.assertIn("price=9.99 ", system.request("END"))

    def test_impossible_changes_are_rejected(self):
        with SystemHarness() as system:
            system.add_lot()
            before = system.query("SELECT * FROM prices")
            unknown = ("--city", "Tel Aviv", "--lot", "Nowhere")
            position = ("--lat", 1, "--lon", 2, "--radius", 3)
            for arguments in (
                ("update", *unknown, "--price", 1),
                ("remove", *unknown),
                ("add", *LOT, *position, "--price", 1),
            ):
                with self.subTest(arguments):
                    result = system.updater(*arguments)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn("Rejected", result.stderr)
            self.assertEqual(system.query("SELECT * FROM prices"), before)

    def test_wrong_arguments_change_nothing(self):
        with SystemHarness() as system:
            system.add_lot()
            before = system.query("SELECT * FROM prices")
            updates = system.directory / "price_updates.csv"
            file_before = updates.read_bytes()
            for arguments in (
                (),
                ("raise", *LOT, "--price", 1),
                ("update", "--lot", "Dizengoff", "--price", 1),
                ("update", "--city", "Tel Aviv", "--price", 1),
                ("update", *LOT),
                ("update", *LOT, "--price", "cheap"),
                ("update", *LOT, "--price", "-1"),
                ("update", *LOT, "--price", "0.123"),
                ("update", *LOT, "--lat", 32),
                ("update", *LOT, "--lat", 91, "--lon", 34),
                ("update", *LOT, "--lat", 32, "--lon", 181),
                ("update", *LOT, "--radius", 0),
                ("update", "--city", "a,b", "--lot", "c", "--price", 1),
                ("update", *LOT, "--color", "red"),
                ("update", *LOT, "extra", "--price", 1),
                ("add", *LOT, "--price", 1),
                ("remove", *LOT, "--price", 1),
                ("list", *LOT),
            ):
                with self.subTest(arguments):
                    self.assertEqual(system.updater(*arguments).returncode, 2)
            self.assertEqual(system.query("SELECT * FROM prices"), before)
            self.assertEqual(updates.read_bytes(), file_before)

    def test_change_waits_for_a_stopped_database(self):
        with SystemHarness() as system:
            system.add_lot()
            system.stop_database()
            result = system.updater("update", *LOT, "--price", "0.40")
            self.assertEqual(result.returncode, 3)
            self.assertIn("price=0.25 ", self.park(system))
            system.start_database()
            # The next change is applied after the waiting one.
            system.change("update", *LOT, "--radius", 151)
            self.assertIn("price=0.40 ", self.park(system))

    def test_changes_at_the_same_moment_are_all_applied(self):
        count = 20
        with SystemHarness() as system:
            processes = [
                subprocess.Popen(
                    system.updater_command(
                        "add", "--city", "Haifa", "--lot", f"Lot {i}", "--lat", i,
                        "--lon", i, "--radius", 100, "--price", i,
                    ),
                    stdout=subprocess.DEVNULL,
                )
                for i in range(count)
            ]
            self.assertEqual([p.wait(timeout=10) for p in processes], [0] * count)
            self.assertEqual(system.query("SELECT COUNT(*) FROM prices"), [(count,)])
            self.assertEqual(
                system.query("SELECT seq FROM price_updates ORDER BY seq"),
                [(i + 1,) for i in range(count)],
            )

    def test_broken_line_does_not_stop_later_changes(self):
        with SystemHarness() as system:
            with open(system.directory / "price_updates.csv", "w") as updates:
                updates.write("this is not an update\n5,unfinished")
            system.add_lot()
            self.assertIn("price=0.25 ", self.park(system))

    def test_server_start_without_database_uses_the_price_file(self):
        with SystemHarness() as system:
            system.add_lot()
            system.stop()
            system.stop_database()
            system.start_server()
            self.assertIn("price=0.25 ", self.park(system))

    def test_list_shows_current_prices(self):
        with SystemHarness() as system:
            self.assertEqual(system.updater("list").stdout, "No parking lots.\n")
            system.add_lot()
            system.change("update", *LOT, "--price", "0.30")
            header, row = system.updater("list").stdout.splitlines()
            self.assertEqual(header.split("\t")[0], "city")
            self.assertEqual(
                row.split("\t")[:6],
                ["Tel Aviv", "Dizengoff", "32.0779", "34.7741", "150.0", "0.30"],
            )


if __name__ == "__main__":
    unittest.main()
