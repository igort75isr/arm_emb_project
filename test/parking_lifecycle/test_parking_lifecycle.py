import unittest

from test.support import ServerHarness


class ParkingLifecycleTest(unittest.TestCase):
    def test_start_acknowledgement_and_end_are_recorded(self):
        with ServerHarness() as server:
            start_response = server.request("START 37.7749 -122.4194")
            self.assertTrue(start_response.startswith("OK PARKING_STARTED"))
            end_response = server.request("END")
            self.assertTrue(end_response.startswith("OK PARKING_ENDED"))

            records = server.records()

        self.assertEqual([record["event"] for record in records], ["start", "end"])
        self.assertEqual(records[0]["latitude"], 37.7749)
        self.assertEqual(records[0]["longitude"], -122.4194)
        self.assertGreaterEqual(records[1]["duration_sec"], 0)


if __name__ == "__main__":
    unittest.main()
