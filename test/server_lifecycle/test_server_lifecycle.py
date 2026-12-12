import signal
import socket
import threading
import unittest

from test.support import ServerHarness, wait_until


class ServerLifecycleTest(unittest.TestCase):
    def test_stop_signals_end_the_server_cleanly(self):
        for stop_signal in (signal.SIGTERM, signal.SIGINT):
            with self.subTest(stop_signal), ServerHarness() as server:
                server.process.send_signal(stop_signal)
                self.assertEqual(server.process.wait(timeout=5), 0)
                self.assertIn("server stopped", server.server_log.read_text())

    def test_events_are_logged_with_their_level(self):
        with ServerHarness() as server:
            server.request("START 10 20")
            server.request("PAUSE")
            server.stop()
            log = server.server_log.read_text()

        self.assertRegex(log, r"Z INFO +parking-server  parking started client=127\.0\.0\.1")
        self.assertRegex(log, r"Z WARNING +parking-server  request rejected .*UNKNOWN_COMMAND")

    def test_too_long_request_gets_one_error_reply(self):
        for size in (2047, 2048, 10000):
            with self.subTest(size), ServerHarness() as server:
                with socket.create_connection(("127.0.0.1", server.port), 2) as client:
                    client.sendall(b"X" * size)
                    client.settimeout(2)
                    reply = b""
                    while chunk := client.recv(1024):
                        reply += chunk
                self.assertEqual(reply, b"ERROR REQUEST_TOO_LONG\n")

    def test_too_long_request_does_not_hold_the_connection(self):
        with ServerHarness() as server:
            with socket.create_connection(("127.0.0.1", server.port), 2) as client:
                client.sendall(b"X" * 3000)
                # The client never closes and ignores the reply.
                wait_until(
                    lambda: server.server_log.read_text().count("client disconnected") > 1,
                    "server closes the connection",
                )

    def test_endless_request_does_not_block_other_clients(self):
        with ServerHarness() as server:
            stop = threading.Event()

            def flood():
                with socket.create_connection(("127.0.0.1", server.port), 2) as client:
                    try:
                        while not stop.is_set():
                            client.sendall(b"X" * 65536)
                    except OSError:
                        pass  # The server closed the connection.

            sender = threading.Thread(target=flood)
            sender.start()
            try:
                for _ in range(20):
                    self.assertEqual(server.request("END"), "ERROR NO_ACTIVE_PARKING\n")
                sender.join(timeout=5)
                self.assertFalse(sender.is_alive())
            finally:
                stop.set()
                sender.join()


if __name__ == "__main__":
    unittest.main()
