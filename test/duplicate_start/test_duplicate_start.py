import unittest

from test.support import ServerHarness


class DuplicateStartTest(unittest.TestCase):
    def test_duplicate_start_is_rejected_and_recorded(self):
        with ServerHarness() as server:
            self.assertTrue(server.request("START 10 20").startswith("OK"))
            self.assertEqual(
                server.request("START 11 21"), "ERROR PARKING_ALREADY_STARTED\n"
            )
            records = server.records()

        self.assertEqual(
            [(record["event"], record.get("code")) for record in records],
            [("start", None), ("error", "PARKING_ALREADY_STARTED")],
        )


if __name__ == "__main__":
    unittest.main()
