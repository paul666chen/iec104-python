/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
 * FIT SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "ServerConnection.h"

ServerConnection::ServerConnection(const uint64_t connectionId,
                                   std::string observedRemoteIp,
                                   const uint16_t observedRemotePort,
                                   std::string localIp,
                                   const uint16_t localPort, const bool tls,
                                   const ServerConnectionState initialState)
    : id(connectionId), observedRemoteIP(std::move(observedRemoteIp)),
      observedRemotePort(observedRemotePort), localIP(std::move(localIp)),
      localPort(localPort), secure(tls),
      attemptedAt(std::chrono::system_clock::now()),
      attemptedMonotonic(std::chrono::steady_clock::now()),
      remoteIP(observedRemoteIP), remotePort(observedRemotePort),
      state(initialState) {
  if (initialState != ServerConnectionState::FAILED &&
      initialState != ServerConnectionState::REJECTED) {
    connectedAt = attemptedAt;
    connectedMonotonic = attemptedMonotonic;
    lastActivityAt = attemptedAt;
  }
}

std::string ServerConnection::getRemoteIP() const {
  std::lock_guard<std::mutex> lock(mutex);
  return remoteIP;
}

uint16_t ServerConnection::getRemotePort() const {
  std::lock_guard<std::mutex> lock(mutex);
  return remotePort;
}

std::string ServerConnection::getCorrelationId() const {
  std::lock_guard<std::mutex> lock(mutex);
  return correlationId;
}

std::optional<std::chrono::system_clock::time_point>
ServerConnection::getConnectedAt() const {
  std::lock_guard<std::mutex> lock(mutex);
  return connectedAt;
}

std::optional<std::chrono::system_clock::time_point>
ServerConnection::getDisconnectedAt() const {
  std::lock_guard<std::mutex> lock(mutex);
  return disconnectedAt;
}

std::optional<std::chrono::milliseconds> ServerConnection::getDuration() const {
  std::lock_guard<std::mutex> lock(mutex);
  if (!connectedMonotonic)
    return std::nullopt;
  const auto end =
      disconnectedMonotonic.value_or(std::chrono::steady_clock::now());
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      end - *connectedMonotonic);
}

std::string ServerConnection::getErrorMessage() const {
  std::lock_guard<std::mutex> lock(mutex);
  return errorMessage;
}

std::optional<std::string> ServerConnection::getTlsVersion() const {
  std::lock_guard<std::mutex> lock(mutex);
  return tlsVersion;
}

std::optional<std::string> ServerConnection::getCipherSuite() const {
  std::lock_guard<std::mutex> lock(mutex);
  return cipherSuite;
}

std::optional<std::string>
ServerConnection::getClientCertificateSha256() const {
  std::lock_guard<std::mutex> lock(mutex);
  return clientCertificateSha256;
}

std::optional<std::chrono::system_clock::time_point>
ServerConnection::getLastActivityAt() const {
  std::lock_guard<std::mutex> lock(mutex);
  return lastActivityAt;
}

void ServerConnection::setState(const ServerConnectionState value) {
  state.store(value);
}

void ServerConnection::close(const ServerConnectionCloseReason reason,
                             const int nativeErrorCode,
                             const std::string &message) {
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!disconnectedAt) {
      disconnectedAt = std::chrono::system_clock::now();
      disconnectedMonotonic = std::chrono::steady_clock::now();
    }
    errorMessage = message;
  }
  closeReason.store(reason);
  errorCode.store(nativeErrorCode);
  const auto currentState = state.load();
  if (currentState != ServerConnectionState::FAILED &&
      currentState != ServerConnectionState::REJECTED)
    state.store(ServerConnectionState::CLOSED);
}

void ServerConnection::setSecurityMetadata(
    const std::string &version, const std::string &suite,
    const std::string &certificateSha256) {
  std::lock_guard<std::mutex> lock(mutex);
  if (!version.empty() && version != "unknown TLS version")
    tlsVersion = version;
  if (!suite.empty())
    cipherSuite = suite;
  if (!certificateSha256.empty())
    clientCertificateSha256 = certificateSha256;
}

void ServerConnection::recordActivity(const bool sent, const std::size_t size) {
  if (sent) {
    bytesSent.fetch_add(size);
    framesSent.fetch_add(1);
  } else {
    bytesReceived.fetch_add(size);
    framesReceived.fetch_add(1);
  }
  std::lock_guard<std::mutex> lock(mutex);
  lastActivityAt = std::chrono::system_clock::now();
}

void ServerConnection::setOrigin(const std::string &remoteIp,
                                 const uint16_t effectiveRemotePort,
                                 const std::string &newCorrelationId) {
  std::lock_guard<std::mutex> lock(mutex);
  remoteIP = remoteIp;
  remotePort = effectiveRemotePort;
  correlationId = newCorrelationId;
}

std::string ServerConnection::toString() const {
  std::ostringstream oss;
  oss << "<104.ServerConnection id=" << id << ", remote=" << getRemoteIP()
      << ":" << getRemotePort() << ", observed=" << observedRemoteIP << ":"
      << observedRemotePort << ", state=" << static_cast<int>(state.load())
      << ", secure=" << (secure ? "True" : "False") << ">";
  return oss.str();
}
