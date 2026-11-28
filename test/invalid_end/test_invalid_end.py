import unittest

from test.support import ServerHarness


class InvalidEndTest(unittest.TestCase):
    def test_end_arguments_are_rejected_and_recorded(self):
        with ServerHarness() as server:
            self.assertEqual(server.request("END now"), "ERROR INVALID_END Expected: END\n")
            records = server.records()

        self.assertEqual(records[0]["event"], "error")
        self.assertEqual(records[0]["code"], "INVALID_END")


if __name__ == "__main__":
    unittest.main()
