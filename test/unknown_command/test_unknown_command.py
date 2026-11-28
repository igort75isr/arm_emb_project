import unittest

from test.support import ServerHarness


class UnknownCommandTest(unittest.TestCase):
    def test_unknown_command_is_rejected_and_recorded(self):
        with ServerHarness() as server:
            response = server.request("PAUSE")
            self.assertTrue(response.startswith("ERROR UNKNOWN_COMMAND"))
            records = server.records()

        self.assertEqual(records[0]["event"], "error")
        self.assertEqual(records[0]["code"], "UNKNOWN_COMMAND")


if __name__ == "__main__":
    unittest.main()
