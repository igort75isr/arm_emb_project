import unittest

from test.support import ServerHarness


class InvalidStartTest(unittest.TestCase):
    def test_invalid_start_is_rejected_and_recorded(self):
        with ServerHarness() as server:
            self.assertEqual(
                server.request("START 91 0"),
                "ERROR INVALID_START Expected: START <latitude> <longitude>\n",
            )
            records = server.records()

        self.assertEqual(records, [{
            "event": "error",
            "client": "127.0.0.1",
            "code": "INVALID_START",
        }])


if __name__ == "__main__":
    unittest.main()
