#ifndef WIFI_CONNECTIVITY_DRIVER_H
#define WIFI_CONNECTIVITY_DRIVER_H

/**
 * @file WiFiConnectivityDriver.h
 * @brief Declares an ESP32 Wi-Fi implementation of `ConnectivityDriver`.
 * @ingroup connectivity_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include <WiFi.h>
#include "ConnectivityDriver.h"
#include "SecureNetworkSocket.h"

// Forward declarations keep socket implementation details out of callers.
#if defined(ARDUINO_ARCH_ESP32)
class NetworkClientSecure;
#endif // ARDUINO_ARCH_ESP32

/**
 * @brief Connectivity adapter that manages Wi-Fi provisioning and socket access.
 * @ingroup connectivity_module
 */
class WiFiConnectivityDriver : public ConnectivityDriver {
public:
    static constexpr size_t MAX_NETWORK_SSID_LENGTH = 32; ///< Maximum SSID length in bytes.
    static constexpr size_t MAX_NETWORK_PASSWORD_LENGTH = 64; ///< Maximum WPA passphrase or hexadecimal PSK length in bytes.

private:
    static constexpr unsigned long DEFAULT_RECONNECT_INTERVAL_MILLISECONDS = 10000UL;

    char networkSsidIdentifier[MAX_NETWORK_SSID_LENGTH + 1]{}; ///< Owned SSID of the network.
    char networkPasswordCredential[MAX_NETWORK_PASSWORD_LENGTH + 1]{}; ///< Owned network password.
    bool configurationValid{}; ///< Whether the supplied Wi-Fi credentials fit the supported limits.

    // Aligned Naming Rule: Variables represent properties without 'is' prefixes
    volatile bool provisioningRequested; ///< Flag indicating if provisioning was requested.
    unsigned long lastConnectAttemptTimestamp; ///< Timestamp of the last connection attempt.
    unsigned long reconnectIntervalMilliseconds; ///< Cooldown interval between reconnection attempts in milliseconds.

    // The driver owns both transports and exposes only the generic network client.
    WiFiClient* hardwareSocket{}; ///< Pointer to the hardware socket.
    NetworkClient* activeNetworkSocket{}; ///< Currently selected network socket.
#if defined(ARDUINO_ARCH_ESP32)
    NetworkClientSecure* secureSocket{}; ///< Optional driver-owned TLS socket.
    SecureNetworkSocket secureNetworkSocket; ///< Capability handle for the configured TLS socket.
#endif // ARDUINO_ARCH_ESP32

public:

    /**
     * @brief Constructs a Wi-Fi connectivity adapter.
     * @param ssid Wireless local network access point name.
     * @param password Authentication credential passphrase; an empty string is allowed for open networks.
     * @note Credentials are copied into fixed-capacity storage. SSIDs must contain 1–32 bytes;
     *       passwords may be empty, up to 63 bytes, or exactly 64 hexadecimal PSK characters.
     *       Null pointers, oversized values, and non-hexadecimal 64-byte passwords are invalid.
     */
    WiFiConnectivityDriver(const char* ssid, const char* password);

    WiFiConnectivityDriver(const WiFiConnectivityDriver&) = delete;
    WiFiConnectivityDriver& operator=(const WiFiConnectivityDriver&) = delete;
    WiFiConnectivityDriver(WiFiConnectivityDriver&&) = delete;
    WiFiConnectivityDriver& operator=(WiFiConnectivityDriver&&) = delete;

    ~WiFiConnectivityDriver() override;

    /**
     * @brief Asynchronously initiates connection sequences to the wireless access point.
     */
    void connect() override;

    /**
     * @brief Inquires whether the local interface is fully authenticated with an IP allocation.
     * @return `true` if Wi-Fi association and IP allocation are complete.
     */
    [[nodiscard]] bool isConnected() override;

    /**
     * @brief Reports whether the constructor credentials fit the supported Wi-Fi limits.
     */
    [[nodiscard]] bool isConfigurationValid() const;

    /**
     * @brief Intention-Revealing Query: Verifies whether the link layer is clear and ready.
     * @return `true` if the adapter can transmit outbound payloads.
     */
    [[nodiscard]] bool canTransmit() override;

    /**
     * @brief Evaluates whether outbound transmission is possible.
     * @note WiFiConnectivityDriver delegates actual payload transmission to socket-based GatewayClient instances.
     * @param target Target identifier (unused).
     * @param data Payload data string (unused).
     * @return `false` as Wi-Fi telemetry is managed via Client socket gateways.
     */
    bool transmit(const char* target, const char* data) override;

    /**
     * @brief Returns the selected network socket through the generic network API.
     * @return Reference to the driver's plain or configured secure network socket.
     */
    [[nodiscard]] NetworkClient& getNetworkSocket() const;

    /**
     * @brief Sets the cooldown interval between Wi-Fi connection attempts.
     * @param intervalInMilliseconds Cooldown period in milliseconds (default: 10000ms).
     */
    void setReconnectInterval(unsigned long intervalInMilliseconds);

    /**
     * @brief Gets the configured cooldown interval between Wi-Fi connection attempts.
     * @return Cooldown period in milliseconds.
     */
    [[nodiscard]] unsigned long getReconnectInterval() const;

    /**
     * @brief Returns the detailed Wi-Fi connection status from the ESP32 SDK.
     * @return Raw wl_status_t value (WL_CONNECTED, WL_NO_SSID_AVAIL, etc.).
     */
    [[nodiscard]] wl_status_t getWiFiStatus() const;

    /**
     * @brief Disconnects from the current Wi-Fi access point.
     * @note Useful before entering deep sleep to conserve power.
     */
    void disconnect();

    /**
     * @brief Returns the IP address assigned by the access point.
     * @return The local IP address after a successful connection.
     */
    [[nodiscard]] IPAddress getLocalIpAddress() const;

    /**
     * @brief Returns the signal strength in dBm.
     * @return RSSI value (negative, e.g., -50 dBm for strong signal).
     */
    [[nodiscard]] int32_t getSignalStrengthInDbm() const;

    /**
     * @brief Blocks until Wi-Fi connects or the timeout expires.
     * @param timeoutMilliseconds Maximum time to wait in milliseconds.
     * @return `true` if connected within the timeout, `false` otherwise.
     */
    bool waitForConnection(unsigned long timeoutMilliseconds);

#if defined(ARDUINO_ARCH_ESP32)
    /**
     * @brief Configures the driver-owned socket to validate server certificates.
     * @param caCertificate Non-empty CA certificate in PEM format used as a trust anchor.
     *               This configures CA validation; it is not leaf-certificate pinning.
     * @return `true` when a non-empty CA certificate is supplied and the TLS socket is selected;
     *         `false` when the certificate is null or empty. Certificate validation occurs
     *         when the socket connects to a server.
     * @note Configure the transport before constructing gateways that retain its socket.
     */
    bool configureSecureSocket(const char* caCertificate);

    /**
     * @brief Returns the TLS socket capability after a TLS mode is configured.
     * @return Pointer to the configured handle, or `nullptr` before configuration.
     * @note The handle and its socket are owned by this driver.
     */
    [[nodiscard]] const SecureNetworkSocket* getSecureNetworkSocket() const;

    /**
     * @brief Configures the driver-owned socket to skip server-certificate validation.
     * @return `true` when the TLS socket is selected with peer verification disabled.
     * @note Configure the transport before constructing gateways that retain its socket.
     * @warning This disables peer identity verification and is only suitable for
     *          isolated development/testing; never use it for production traffic.
     */
    bool configureInsecureSocket();
#endif // ARDUINO_ARCH_ESP32
};

#endif // WIFI_CONNECTIVITY_DRIVER_H
