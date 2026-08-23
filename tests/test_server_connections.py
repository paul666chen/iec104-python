"""Server-side connection lifecycle integration tests."""

import socket
import time
import unittest

import c104


def wait_for(predicate, timeout=2.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if predicate():
            return
        time.sleep(0.01)
    raise AssertionError("condition not reached before timeout")


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


class ServerConnectionHistoryTest(unittest.TestCase):
    def test_lifecycle_endpoints_bridge_origin_and_history(self):
        events = []

        def on_state_change(
            server: c104.Server,
            connection: c104.ServerConnection,
            state: c104.ServerConnectionState,
        ) -> None:
            events.append((connection.id, state))

        port = free_port()
        server = c104.Server(
            ip="127.0.0.1", port=port, connection_history_size=2
        )
        server.on_connection_state_change(callable=on_state_change)
        server.start()
        client = None
        try:
            client = socket.create_connection(("127.0.0.1", port))
            wait_for(lambda: len(server.connections) == 1)

            connection = server.connections[0]
            self.assertGreater(connection.id, 0)
            self.assertEqual(connection.observed_remote_ip, "127.0.0.1")
            self.assertGreater(connection.observed_remote_port, 0)
            self.assertEqual(connection.local_ip, "127.0.0.1")
            self.assertEqual(connection.local_port, port)
            self.assertIsNotNone(connection.connected_at)
            self.assertIsNone(connection.disconnected_at)

            self.assertTrue(
                server.set_connection_origin(
                    id=connection.id,
                    remote_ip="192.0.2.10",
                    remote_port=2404,
                    correlation_id="bridge-session-1",
                )
            )
            self.assertEqual(connection.remote_ip, "192.0.2.10")
            self.assertEqual(connection.observed_remote_ip, "127.0.0.1")
            self.assertEqual(connection.correlation_id, "bridge-session-1")

            # STARTDT_ACT changes the IEC-104 session from established to active.
            client.sendall(bytes.fromhex("680407000000"))
            wait_for(lambda: connection.state == c104.ServerConnectionState.ACTIVE)
            wait_for(lambda: connection.bytes_received >= 6)
            self.assertGreaterEqual(connection.bytes_sent, 6)
            self.assertGreaterEqual(connection.frames_received, 1)
            self.assertGreaterEqual(connection.frames_sent, 1)
            self.assertIsNotNone(connection.last_activity_at)
            self.assertIsNone(connection.tls_version)
            self.assertIsNone(connection.cipher_suite)
            self.assertIsNone(connection.client_certificate_sha256)
            client.close()
            client = None
            wait_for(lambda: len(server.connection_history) == 1)

            history = server.connection_history[0]
            self.assertEqual(history.id, connection.id)
            self.assertEqual(history.state, c104.ServerConnectionState.CLOSED)
            self.assertIsNotNone(history.disconnected_at)
            self.assertIsNotNone(history.duration)
            self.assertEqual(
                history.close_reason,
                c104.ServerConnectionCloseReason.REMOTE_OR_IO_ERROR,
            )
            wait_for(lambda: len(events) == 3)
            self.assertEqual(
                [state for _, state in events],
                [
                    c104.ServerConnectionState.ESTABLISHED,
                    c104.ServerConnectionState.ACTIVE,
                    c104.ServerConnectionState.CLOSED,
                ],
            )
        finally:
            if client is not None:
                client.close()
            server.stop()

    def test_history_is_bounded(self):
        port = free_port()
        server = c104.Server(
            ip="127.0.0.1", port=port, connection_history_size=2
        )
        server.start()
        try:
            for _ in range(3):
                client = socket.create_connection(("127.0.0.1", port))
                wait_for(lambda: len(server.connections) == 1)
                client.close()
                wait_for(lambda: len(server.connections) == 0)

            self.assertEqual(len(server.connection_history), 2)
            ids = [record.id for record in server.connection_history]
            self.assertEqual(ids, sorted(ids))
            self.assertEqual(len(set(ids)), 2)
        finally:
            server.stop()

    def test_policy_rejection_is_audited_without_established_session(self):
        events = []

        def reject(server: c104.Server, ip: str) -> bool:
            return False

        def on_state_change(
            server: c104.Server,
            connection: c104.ServerConnection,
            state: c104.ServerConnectionState,
        ) -> None:
            events.append((connection.id, state))

        port = free_port()
        server = c104.Server(ip="127.0.0.1", port=port)
        server.on_connect(callable=reject)
        server.on_connection_state_change(callable=on_state_change)
        server.start()
        client = None
        try:
            client = socket.create_connection(("127.0.0.1", port))
            wait_for(lambda: len(server.connection_history) == 1)
            record = server.connection_history[0]
            self.assertEqual(record.state, c104.ServerConnectionState.REJECTED)
            self.assertEqual(
                record.close_reason,
                c104.ServerConnectionCloseReason.POLICY_REJECTED,
            )
            self.assertIsNone(record.connected_at)
            self.assertIsNotNone(record.disconnected_at)
            self.assertIsNone(record.duration)
            self.assertEqual(record.remote_ip, "127.0.0.1")
            self.assertGreater(record.remote_port, 0)
            self.assertEqual(record.local_port, port)
            self.assertEqual(len(server.connections), 0)
            wait_for(lambda: len(events) == 1)
            self.assertEqual(events[0][1], c104.ServerConnectionState.REJECTED)
        finally:
            if client is not None:
                client.close()
            server.stop()

    def test_connection_limit_rejection_is_audited(self):
        port = free_port()
        server = c104.Server(ip="127.0.0.1", port=port, max_connections=1)
        server.start()
        first = None
        second = None
        try:
            first = socket.create_connection(("127.0.0.1", port))
            wait_for(lambda: len(server.connections) == 1)
            second = socket.create_connection(("127.0.0.1", port))
            wait_for(lambda: len(server.connection_history) == 1)
            rejected = server.connection_history[0]
            self.assertEqual(rejected.state, c104.ServerConnectionState.REJECTED)
            self.assertEqual(
                rejected.close_reason,
                c104.ServerConnectionCloseReason.CONNECTION_LIMIT,
            )
            self.assertIsNone(rejected.connected_at)
            self.assertEqual(len(server.connections), 1)
        finally:
            if second is not None:
                second.close()
            if first is not None:
                first.close()
            server.stop()


if __name__ == "__main__":
    unittest.main()
