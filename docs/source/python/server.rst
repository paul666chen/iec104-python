.. _c104.Server:

Server
###########

.. autoclass:: c104.Server
   :members:
   :exclude-members: __new__

Connection lifecycle and audit history
--------------------------------------

``Server.connections`` contains current transport sessions and
``Server.connection_history`` contains the most recent closed, failed, or
rejected attempts (100 by default). ``REJECTED`` records are created for
admission-policy decisions (including application allow/blocklists), connection
limits, and unavailable connection resources; they have ``connected_at=None``.
``ESTABLISHED`` is emitted only after a configured TLS handshake succeeds.
Durations use a monotonic clock, while the exposed timestamps are wall-clock
datetimes.

.. code-block:: python

   def on_connection_state_change(
       server: c104.Server,
       connection: c104.ServerConnection,
       state: c104.ServerConnectionState,
   ) -> None:
       print(connection.id, connection.remote_ip, state,
             connection.close_reason, connection.duration)
       print(connection.tls_version, connection.cipher_suite,
             connection.client_certificate_sha256)
       print(connection.bytes_received, connection.bytes_sent,
             connection.last_activity_at)

   server.on_connection_state_change(callable=on_connection_state_change)

When TLS is terminated by a bridge, the socket endpoint observed by the IEC104
server can be a loopback address. The bridge must pass its own correlation ID
and the endpoint captured at its public listener to the adapter:

.. code-block:: python

   server.set_connection_origin(
       id=connection.id,
       remote_ip=bridge_client_ip,
       remote_port=bridge_client_port,
       correlation_id=bridge_session_id,
   )

``observed_remote_ip`` and ``observed_remote_port`` always retain the socket
endpoint seen by c104, so proxy attribution remains auditable. Never treat a
loopback ``observed_remote_ip`` as the original client identity.

``bytes_received`` and ``bytes_sent`` count IEC 60870-5-104 frames delivered to
the protocol stack (including the 104 frame header). With TLS they do not count
TLS record overhead or handshake traffic. ``last_activity_at`` is initialized
when a session is established and updated for every sent or received frame.
The client-certificate fingerprint is lowercase SHA-256 over the DER
certificate; it is ``None`` when the peer did not present a certificate, as is
normal for one-way TLS.

.. autoclass:: c104.ServerConnection
   :members:
   :exclude-members: __new__
