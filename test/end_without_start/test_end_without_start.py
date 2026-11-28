import unittest

from test.support import ServerHarness


class EndWithoutStartTest(unittest.TestCase):
    def test_end_without_active_session_is_rejected_and_recorded(self):
        with ServerHarness() as server:
            self.assertEqual(server.request("END"), "ERROR NO_ACTIVE_PARKING\n")
            records = server.records()

        self.assertEqual(records[0]["event"], "error")
        self.assertEqual(records[0]["code"], "NO_ACTIVE_PARKING")


if __name__ == "__main__":
    unittest.main()
