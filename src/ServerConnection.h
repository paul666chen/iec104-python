/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
 * FIT SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef C104_SERVER_CONNECTION_H
#define C104_SERVER_CONNECTION_H

#include "types.h"

class Server;

/** State of one accepted server-side transport session. */
enum class ServerConnectionState : uint8_t {
  ESTABLISHED = 0,
  ACTIVE = 1,
  INACTIVE = 2,
  CLOSED = 3,
  FAILED = 4,
  REJECTED = 5
};

/** Stable, protocol-neutral close categories for audit and alarm rules. */
enum class ServerConnectionCloseReason : uint8_t {
  NONE = 0,
  REMOTE_OR_IO_ERROR = 1,
  LOCAL_REQUEST = 2,
  SERVER_STOPPED = 3,
  PROTOCOL_ERROR = 4,
  T1_TIMEOUT = 5,
  T3_TIMEOUT = 6,
  SECURITY_ERROR = 7,
  TLS_HANDSHAKE_FAILED = 8,
  UNKNOWN = 9,
  POLICY_REJECTED = 10,
  CONNECTION_LIMIT = 11,
  RESOURCE_LIMIT = 12
};

/**
 * Thread-safe identity and lifecycle record for one server-side connection.
 *
 * Instances remain valid after disconnect and are moved from Server.connections
 * to Server.connection_history. Observed endpoints are never overwritten;
 * bridge/proxy integrations may provide the effective remote endpoint and a
 * correlation ID separately.
 */
class ServerConnection {
public:
  uint64_t getId() const { return id; }
  std::string getRemoteIP() const;
  uint16_t getRemotePort() const;
  std::string getObservedRemoteIP() const { return observedRemoteIP; }
  uint16_t getObservedRemotePort() const { return observedRemotePort; }
  std::string getLocalIP() const { return localIP; }
  uint16_t getLocalPort() const { return localPort; }
  std::string getCorrelationId() const;
  bool isSecure() const { return secure; }
  ServerConnectionState getState() const { return state.load(); }
  std::chrono::system_clock::time_point getAttemptedAt() const {
    return attemptedAt;
  }
  std::optional<std::chrono::system_clock::time_point> getConnectedAt() const;
  std::optional<std::chrono::system_clock::time_point>
  getDisconnectedAt() const;
  std::optional<std::chrono::milliseconds> getDuration() const;
  ServerConnectionCloseReason getCloseReason() const {
    return closeReason.load();
  }
  int getErrorCode() const { return errorCode.load(); }
  std::string getErrorMessage() const;
  std::optional<std::string> getTlsVersion() const;
  std::optional<std::string> getCipherSuite() const;
  std::optional<std::string> getClientCertificateSha256() const;
  uint64_t getBytesSent() const { return bytesSent.load(); }
  uint64_t getBytesReceived() const { return bytesReceived.load(); }
  uint64_t getFramesSent() const { return framesSent.load(); }
  uint64_t getFramesReceived() const { return framesReceived.load(); }
  std::optional<std::chrono::system_clock::time_point> getLastActivityAt() const;
  std::string toString() const;

private:
  friend class Server;

  ServerConnection(uint64_t connectionId, std::string observedRemoteIp,
                   uint16_t observedRemotePort, std::string localIp,
                   uint16_t localPort, bool tls,
                   ServerConnectionState initialState);

  void setState(ServerConnectionState value);
  void close(ServerConnectionCloseReason reason, int nativeErrorCode,
             const std::string &message);
  void setOrigin(const std::string &remoteIp, uint16_t remotePort,
                 const std::string &correlationId);
  void setSecurityMetadata(const std::string &version,
                           const std::string &suite,
                           const std::string &certificateSha256);
  void recordActivity(bool sent, std::size_t size);

  const uint64_t id;
  const std::string observedRemoteIP;
  const uint16_t observedRemotePort;
  const std::string localIP;
  const uint16_t localPort;
  const bool secure;
  const std::chrono::system_clock::time_point attemptedAt;
  const std::chrono::steady_clock::time_point attemptedMonotonic;

  mutable std::mutex mutex{};
  std::string remoteIP;
  uint16_t remotePort;
  std::string correlationId{};
  std::optional<std::chrono::system_clock::time_point> connectedAt{};
  std::optional<std::chrono::system_clock::time_point> disconnectedAt{};
  std::optional<std::chrono::steady_clock::time_point> connectedMonotonic{};
  std::optional<std::chrono::steady_clock::time_point> disconnectedMonotonic{};
  std::string errorMessage{};
  std::optional<std::string> tlsVersion{};
  std::optional<std::string> cipherSuite{};
  std::optional<std::string> clientCertificateSha256{};
  std::optional<std::chrono::system_clock::time_point> lastActivityAt{};
  std::atomic<ServerConnectionState> state;
  std::atomic<ServerConnectionCloseReason> closeReason{
      ServerConnectionCloseReason::NONE};
  std::atomic_int errorCode{0};
  std::atomic_uint64_t bytesSent{0};
  std::atomic_uint64_t bytesReceived{0};
  std::atomic_uint64_t framesSent{0};
  std::atomic_uint64_t framesReceived{0};
};

using ServerConnectionVector = std::vector<std::shared_ptr<ServerConnection>>;

#endif // C104_SERVER_CONNECTION_H
