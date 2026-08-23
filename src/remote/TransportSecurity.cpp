/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
 * FIT
 *
 * This file is part of iec104-python.
 * iec104-python is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * iec104-python is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with iec104-python. If not, see <https://www.gnu.org/licenses/>.
 *
 *  See LICENSE file for the complete license text.
 *
 *
 * @file TransportSecurity.cpp
 * @brief manage transport layer security for 60870-5-104 communication
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "TransportSecurity.h"
#include "Helper.h"
#include <mbedtls/sha256.h>

#include <iomanip>

using namespace Remote;

namespace {
std::string certificateSha256(TLSConnection connection) {
  int certificateSize = 0;
  uint8_t *certificate =
      TLSConnection_getPeerCertificate(connection, &certificateSize);
  if (!certificate || certificateSize <= 0)
    return {};

  unsigned char digest[32]{};
  if (mbedtls_sha256(certificate, static_cast<size_t>(certificateSize), digest,
                     0) != 0)
    return {};

  std::ostringstream result;
  result << std::hex << std::setfill('0');
  for (const unsigned char byte : digest)
    result << std::setw(2) << static_cast<unsigned int>(byte);
  return result.str();
}
} // namespace

static void debug_handler(void *ctx, int level, const char *file, int line,
                          const char *str) {
  fprintf(stderr, "[c104.TransportSecurity] TLS(%d): %s", level, str);
}

void TransportSecurity::eventHandler(void *parameter, TLSEventLevel eventLevel,
                                     int eventCode, const char *msg,
                                     TLSConnection con) {
  std::shared_ptr<TransportSecurity> instance{};
  try {
    instance = static_cast<TransportSecurity *>(parameter)->shared_from_this();
  } catch (const std::bad_weak_ptr &e) {
    if (DEBUG_ANY(Debug::Server | Debug::Client)) {
      std::cout << "[c104.TransportSecurity] failed to handle event: instance "
                   "already removed"
                << std::endl;
    }
    return;
  }

  char peerAddrBuf[61]{};
  char localAddrBuf[61]{};
  char *peerAddr = nullptr;
  char *localAddr = nullptr;
  const char *tlsVersion = "unknown";
  const char *cipherSuite = nullptr;
  std::string peerCertificateSha256;

  if (con) {
    peerAddr = TLSConnection_getPeerAddress(con, peerAddrBuf);
    localAddr = TLSConnection_getLocalAddress(con, localAddrBuf);
    tlsVersion = TLSConfigVersion_toString(TLSConnection_getTLSVersion(con));
    cipherSuite = TLSConnection_getCipherSuite(con);
    if (eventCode == TLS_EVENT_CODE_INF_SESSION_ESTABLISHED)
      peerCertificateSha256 = certificateSha256(con);
  }

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    printf("[c104.TransportSecurity] %s (t: %i, c: %i, version: %s remote-ip: "
           "%s)\n",
           msg ? msg : "", eventLevel, eventCode, tlsVersion,
           peerAddr ? peerAddr : "unknown");
  }

  std::vector<SecurityEventObserver> observers;
  {
    std::lock_guard<std::mutex> lock(instance->eventObserverMutex);
    observers.reserve(instance->eventObservers.size());
    for (const auto &entry : instance->eventObservers)
      observers.push_back(entry.second);
  }

  for (const auto &observer : observers) {
    try {
      observer(eventLevel, eventCode, msg ? msg : "", peerAddr ? peerAddr : "",
               localAddr ? localAddr : "", tlsVersion ? tlsVersion : "",
               cipherSuite ? cipherSuite : "", peerCertificateSha256);
    } catch (const std::exception &e) {
      DEBUG_PRINT(Debug::Server,
                  "TLS event observer failed: " + std::string(e.what()));
    }
  }
}

void TransportSecurity::addEventObserver(void *owner,
                                         SecurityEventObserver observer) {
  std::lock_guard<std::mutex> lock(eventObserverMutex);
  eventObservers[owner] = std::move(observer);
}

void TransportSecurity::removeEventObserver(void *owner) {
  std::lock_guard<std::mutex> lock(eventObserverMutex);
  eventObservers.erase(owner);
}

TransportSecurity::TransportSecurity(const bool validate,
                                     const bool only_known) {
  config = TLSConfiguration_create();
  TLSConfiguration_setEventHandler(config, &TransportSecurity::eventHandler,
                                   this);
  TLSConfiguration_setChainValidation(config, validate);
  TLSConfiguration_setTimeValidation(config, validate);
  TLSConfiguration_setAllowOnlyKnownCertificates(config, only_known);

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    std::cout << "[c104.TransportSecurity] Created" << std::endl;
  }
}

TransportSecurity::~TransportSecurity() {
  TLSConfiguration_destroy(config);

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    std::cout << "[c104.TransportSecurity] Removed" << std::endl;
  }
}

void TransportSecurity::setCertificate(const std::string &cert,
                                       const std::string &key,
                                       const std::string &passphrase) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  if (key.empty()) {
    throw std::invalid_argument("Missing value for key argument");
  }
  if (!file_exists(key)) {
    throw std::invalid_argument("Provided key filepath does not exist: " +
                                cert);
  }
  if (passphrase.empty()) {
    if (!TLSConfiguration_setOwnKeyFromFile(config, key.c_str(), nullptr)) {
      throw std::invalid_argument("Passphrase required to decrypt the key");
    }
  } else {
    if (!TLSConfiguration_setOwnKeyFromFile(config, key.c_str(),
                                            passphrase.c_str())) {
      throw std::invalid_argument("Invalid passphrase to decrypt the key");
    }
  }
  TLSConfiguration_setOwnCertificateFromFile(config, cert.c_str());
}

void TransportSecurity::setCACertificate(const std::string &cert) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  TLSConfiguration_addCACertificateFromFile(config, cert.c_str());
}

void TransportSecurity::setCipherSuites(
    const std::vector<TLSCipherSuite> &ciphers) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (ciphers.empty()) {
    throw std::invalid_argument("Missing value for allowed ciphers");
  }

  TLSConfiguration_clearCipherSuiteList(config);

  for (const auto &cipher : ciphers) {
    TLSConfiguration_addCipherSuite(config, static_cast<int>(cipher));
  }
}

void TransportSecurity::setRenegotiationTime(
    const std::optional<std::chrono::milliseconds> &interval) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (interval.has_value()) {
    if (interval.value() < std::chrono::minutes(5) ||
        interval.value() > std::chrono::hours(24)) {
      throw std::invalid_argument(
          "The value must be between 5 minutes and 1 day.");
    }
    TLSConfiguration_setRenegotiationTime(config, interval.value().count());
  } else {
    // default: no automatic renegotiation (-1)
    TLSConfiguration_setRenegotiationTime(config, -1);
  }
}

void TransportSecurity::setResumptionInterval(
    const std::optional<std::chrono::seconds> &interval) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (interval.has_value()) {
    if (interval.value() < std::chrono::minutes(5) ||
        interval.value() > std::chrono::hours(168)) {
      throw std::invalid_argument(
          "The value must be between 1 second and 7 days.");
    }
    // default: 6 hours
    TLSConfiguration_enableSessionResumption(config, true);
    TLSConfiguration_setSessionResumptionInterval(config,
                                                  interval.value().count());
  } else {
    TLSConfiguration_enableSessionResumption(config, false);
  }
}

void TransportSecurity::addAllowedRemoteCertificate(const std::string &cert) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  TLSConfiguration_addAllowedCertificateFromFile(config, cert.c_str());
}

void TransportSecurity::setHostnameVerification(
    std::optional<std::string> hostname) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  if (hostname.has_value()) {
    if (hostname.value().empty()) {
      throw std::invalid_argument("Provided hostname is empty, please provide "
                                  "explicitly None to disable verification");
    }
    if (!TLSConfiguration_setHostnameVerification(config,
                                                  hostname.value().c_str())) {
      throw std::invalid_argument(
          "Failed to set hostname verification, failed to allocate memory");
    }
  } else {
    TLSConfiguration_setHostnameVerification(config, nullptr);
  }
}

void TransportSecurity::setVersion(const TLSConfigVersion min,
                                   const TLSConfigVersion max) {
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
  TLSConfiguration_setMinTlsVersion(config, min);
  TLSConfiguration_setMaxTlsVersion(config, max);
}

TLSConfiguration TransportSecurity::get() {
  readonly.store(true);
  // set the debug handler for the whole lifetime of this configuration
  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    TLSConfiguration_setDebugHandler(config, debug_handler);
  } else {
    TLSConfiguration_setDebugHandler(config, nullptr);
  }
  return config;
}
