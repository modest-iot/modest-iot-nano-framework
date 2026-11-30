/**
 * @file SecureNetworkSocket.h
 * @brief Declares a capability handle for an explicitly configured secure network socket.
 * @ingroup connectivity_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-29
 * @version 1.0
 */

#ifndef SECURE_NETWORK_SOCKET_H
#define SECURE_NETWORK_SOCKET_H

#include <WiFi.h>

class HttpGatewayClient;
class WiFiConnectivityDriver;

/**
 * @brief Non-owning handle for a TLS network socket configured by the connectivity driver.
 * @ingroup connectivity_module
 * @note Only the connectivity driver can configure this handle; TLS certificate validation
 *       depends on whether validated or explicitly insecure mode was selected.
 */
class SecureNetworkSocket {
    friend class HttpGatewayClient;
    friend class WiFiConnectivityDriver;

    NetworkClient* networkSocket;

    SecureNetworkSocket() : networkSocket(nullptr) {}
    void configure(NetworkClient& socket) {
        networkSocket = &socket;
    }

public:
    /**
     * @brief Indicates whether a TLS socket has been configured.
     * @return `true` after a connectivity driver selects its TLS socket.
     */
    [[nodiscard]] bool isConfigured() const {
        return networkSocket != nullptr;
    }
};

#endif // SECURE_NETWORK_SOCKET_H