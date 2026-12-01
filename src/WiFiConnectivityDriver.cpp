/**
 * @file WiFiConnectivityDriver.cpp
 * @brief Implements Wi-Fi provisioning, connection checks, and socket access.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <WiFiClientSecure.h>
#endif // ARDUINO_ARCH_ESP32
#include "WiFiConnectivityDriver.h"
#include "ModestLog.h"

namespace {
[[maybe_unused]] static constexpr char LOG_TAG[] = "WiFi";
static constexpr unsigned long CONNECTION_POLL_INTERVAL_MILLISECONDS = 100UL;
}

WiFiConnectivityDriver::WiFiConnectivityDriver(const char* ssid, const char* password)
    : networkSsidIdentifier(ssid),
      networkPasswordCredential(password),
      provisioningRequested(false),
      lastConnectAttemptTimestamp(0),
      reconnectIntervalMilliseconds(DEFAULT_RECONNECT_INTERVAL_MILLISECONDS),
      hardwareSocket(new WiFiClient()),
      activeNetworkSocket(hardwareSocket)
#if defined(ARDUINO_ARCH_ESP32)
      , secureSocket(nullptr)
#endif // ARDUINO_ARCH_ESP32
{
    // Prevents the underlying Espressif SDK from writing Wi-Fi credentials to the physical NVS flash sector
    // during every connection loop.
    WiFi.persistent(false);
}

WiFiConnectivityDriver::~WiFiConnectivityDriver() {
#if defined(ARDUINO_ARCH_ESP32)
    delete secureSocket;
    secureSocket = nullptr;
#endif // ARDUINO_ARCH_ESP32
    if (hardwareSocket != nullptr) {
        delete hardwareSocket;
        hardwareSocket = nullptr;
    }
}

void WiFiConnectivityDriver::connect() {
    // Avoid re-triggering allocation requests if connection handshakes are actively executing
    // unless the cooldown period has expired to allow recovering from transient AP outages.
    if (WiFi.status() != WL_CONNECTED) {
        if (const unsigned long currentTimestamp = millis(); !provisioningRequested || lastConnectAttemptTimestamp == 0 ||
                                                       currentTimestamp - lastConnectAttemptTimestamp >= reconnectIntervalMilliseconds) {
            provisioningRequested = true;
            lastConnectAttemptTimestamp = currentTimestamp;
            MODEST_LOG_I(LOG_TAG, "Initiating Wi-Fi connection to SSID: %s", networkSsidIdentifier);
            WiFi.begin(networkSsidIdentifier, networkPasswordCredential);
        }
    }
}

bool WiFiConnectivityDriver::isConnected() {
    const bool currentLinkStatus = WiFi.status() == WL_CONNECTED;
    if (currentLinkStatus) {
        provisioningRequested = false; // Reset volatile transit flag upon verified link auth
    }
    return currentLinkStatus;
}

bool WiFiConnectivityDriver::canTransmit() {
    // Acts strictly as an agnostic Layer 1-4 validation checkpoint
    return isConnected();
}

bool WiFiConnectivityDriver::transmit(const char* target, const char* data) {
    (void)target;
    (void)data;
    // Wi-Fi telemetry transmission is mediated via getNetworkSocket() and GatewayClient instances.
    return false;
}

NetworkClient& WiFiConnectivityDriver::getNetworkSocket() const {
    return *activeNetworkSocket;
}

void WiFiConnectivityDriver::setReconnectInterval(const unsigned long intervalInMilliseconds) {
    reconnectIntervalMilliseconds = intervalInMilliseconds;
}

unsigned long WiFiConnectivityDriver::getReconnectInterval() const {
    return reconnectIntervalMilliseconds;
}

// ReSharper disable once CppMemberFunctionMayBeStatic
wl_status_t WiFiConnectivityDriver::getWiFiStatus() const {
    return WiFi.status();
}

void WiFiConnectivityDriver::disconnect() {
    WiFi.disconnect();
    provisioningRequested = false;
}

// ReSharper disable once CppMemberFunctionMayBeStatic
IPAddress WiFiConnectivityDriver::getLocalIpAddress() const {
    return WiFi.localIP();
}

// ReSharper disable once CppMemberFunctionMayBeStatic
int32_t WiFiConnectivityDriver::getSignalStrengthInDbm() const {
    return WiFi.RSSI();
}

bool WiFiConnectivityDriver::waitForConnection(const unsigned long timeoutMilliseconds) {
    if (isConnected()) {
        return true;
    }
    connect();
    unsigned long startTimestamp = millis();
    while (millis() - startTimestamp < timeoutMilliseconds) {
        if (isConnected()) {
            return true;
        }
        delay(CONNECTION_POLL_INTERVAL_MILLISECONDS);
    }
    return isConnected();
}

#if defined(ARDUINO_ARCH_ESP32)
bool WiFiConnectivityDriver::configureSecureSocket(const char* caCertificate) {
    if (caCertificate == nullptr || caCertificate[0] == '\0') {
        return false;
    }

    if (secureSocket == nullptr) {
        secureSocket = new NetworkClientSecure();
    }
    secureSocket->setCACert(caCertificate);
    activeNetworkSocket = secureSocket;
    secureNetworkSocket.configure(*secureSocket, true);
    return true;
}

const SecureNetworkSocket* WiFiConnectivityDriver::getSecureNetworkSocket() const {
    return secureNetworkSocket.isConfigured() ? &secureNetworkSocket : nullptr;
}

bool WiFiConnectivityDriver::configureInsecureSocket() {
    if (secureSocket == nullptr) {
        secureSocket = new NetworkClientSecure();
    }
    secureSocket->setInsecure();
    activeNetworkSocket = secureSocket;
    secureNetworkSocket.configure(*secureSocket, false);
    return true;
}
#endif // ARDUINO_ARCH_ESP32
