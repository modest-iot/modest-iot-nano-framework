#ifndef HTTP_GATEWAY_CLIENT_H
#define HTTP_GATEWAY_CLIENT_H

/**
 * @file HttpGatewayClient.h
 * @brief Declares an HTTP client for sending serialized telemetry payloads with authentication support.
 * @ingroup gateway_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "GatewayClient.h"
#include "TelemetryPackage.h"
#include <HTTPClient.h>
#include <atomic>
#if defined(ARDUINO_ARCH_ESP32)
class SecureNetworkSocket;
#endif

/**
 * @brief Gateway adapter that sends `TelemetryPackage` payloads to an HTTP endpoint
 *        using configurable HTTP methods (GET, POST, PUT, PATCH, DELETE).
 * @ingroup gateway_module
 */
class HttpGatewayClient : public GatewayClient {
public:
    /**
     * @brief Strongly-typed HTTP method enumeration for switch-based dispatch.
     */
    enum class HttpMethod : uint8_t {
        Get,    ///< HTTP GET method for retrieving resources.
        Post,   ///< HTTP POST method for creating resources.
        Put,    ///< HTTP PUT method for replacing resources.
        Patch,  ///< HTTP PATCH method for partial updates.
        Delete  ///< HTTP DELETE method for removing resources.
    };

private:
    static constexpr size_t SERIALIZATION_BUFFER_SIZE = 512; ///< Maximum serialized payload size in bytes.
    static constexpr size_t MAX_AUTHORIZATION_HEADER_LENGTH = 512; ///< Maximum authorization value length including null terminator.
    static constexpr size_t RESPONSE_BUFFER_SIZE = 512; ///< Maximum response body size in bytes.
    static constexpr uint16_t DEFAULT_CONNECTION_TIMEOUT_MILLISECONDS = 5000;
    static constexpr uint16_t DEFAULT_RESPONSE_TIMEOUT_MILLISECONDS = 5000;

    const char* contentTypeHeader; ///< Content-Type header for the HTTP request.
    char authorizationHeader[MAX_AUTHORIZATION_HEADER_LENGTH]{}; ///< Owned, bounded Authorization header value.
    bool authorizationHeaderConfigured = false; ///< Indicates a validated Authorization header is stored.
    HttpMethod httpMethod; ///< HTTP method for requests (GET, POST, PUT, PATCH, DELETE).
    int lastResponseStatusCode; ///< Last HTTP response status code from the server.
    std::atomic<uint32_t> sendsSucceededCount; ///< Successful telemetry transmissions.
    std::atomic<uint32_t> sendsFailedCount; ///< Failed telemetry transmissions.
    bool lastTelemetryFailurePermanent = false; ///< True when the last telemetry packet cannot succeed on retry.
    uint16_t connectionTimeoutMilliseconds = DEFAULT_CONNECTION_TIMEOUT_MILLISECONDS;
    uint16_t responseTimeoutMilliseconds = DEFAULT_RESPONSE_TIMEOUT_MILLISECONDS;
    HTTPClient httpClientEndpoint; ///< HTTP client instance for sending requests.
#if defined(ARDUINO_ARCH_ESP32)
    const SecureNetworkSocket* secureNetworkSocket; ///< Non-owning TLS capability for HTTPS endpoints.
#endif

    char serializationBuffer[SERIALIZATION_BUFFER_SIZE]; ///< Fixed-size buffer for JSON serialization.
    char responseBuffer[RESPONSE_BUFFER_SIZE]; ///< Fixed-size buffer for HTTP response bodies.
    size_t responseBodyLength; ///< Length of the last response body received.

    static constexpr auto HTTP_HEADER_CONTENT_TYPE = "Content-Type"; ///< HTTP Content-Type header name.
    static constexpr auto HTTP_HEADER_AUTHORIZATION = "Authorization"; ///< HTTP Authorization header name.
    static constexpr auto DEFAULT_CONTENT_TYPE = "application/json"; ///< Default Content-Type for JSON payloads.
    void clearAuthorizationHeader();

    /**
     * @brief Executes an HTTP request with the specified method and payload.
     * @param method HTTP method enum value.
     * @param payload Optional JSON payload body.
     * @return True if the server responded with a valid success status code (2xx).
     */
    bool executeHttpRequest(HttpMethod method, const char* payload);

public:
    /**
     * @param transportDriver Abstract reference handling physical link status.
     * @param targetEndpoint The RESTful API URL destination.
     * @param method HTTP method for requests. Default: Post.
     */
    HttpGatewayClient(ConnectivityDriver& transportDriver, const char* targetEndpoint,
                      HttpMethod method = HttpMethod::Post);
#if defined(ARDUINO_ARCH_ESP32)
    /**
     * @brief Constructs an HTTPS gateway using a driver-configured TLS socket capability.
     * @param transportDriver Abstract reference handling physical link status.
     * @param secureNetworkSocket Handle returned after the driver configures TLS.
     * @param targetEndpoint HTTPS REST API URL destination.
     * @param method HTTP method for requests. Default: Post.
     */
    HttpGatewayClient(ConnectivityDriver& transportDriver, const SecureNetworkSocket& secureNetworkSocket,
                      const char* targetEndpoint, HttpMethod method = HttpMethod::Post);
#endif
    ~HttpGatewayClient() override;

    /**
     * @brief Sets the Authorization header for subsequent HTTP requests.
     * @param authorizationHeaderValue Authorization header value (e.g., "Bearer <token>" or "ApiKey <key>").
     *        Pass nullptr to remove the authorization header.
     * @return `true` when removed or copied successfully; `false` for empty, oversized, or
     *         control-character-containing values (the previously stored value is cleared).
     * @note Requests containing an Authorization header are rejected unless the endpoint uses HTTPS
     *       with a certificate-validating TLS socket.
     */
    bool setAuthorizationHeader(const char* authorizationHeaderValue);

    /**
     * @brief Configures finite HTTP connect and response-operation timeouts.
     * @param connectionTimeoutMilliseconds Maximum socket connection wait in milliseconds.
     * @param responseTimeoutMilliseconds Maximum response/read wait in milliseconds.
     * @return `true` when both non-zero timeout values are accepted; otherwise leaves the
     *         previous settings unchanged.
     * @note These settings bound the ESP32 HTTP client's socket connect/read waits, but do
     *       not make DNS resolution or all SDK scheduling behavior hard real-time.
     */
    bool setOperationTimeouts(uint16_t connectionTimeoutMilliseconds,
                              uint16_t responseTimeoutMilliseconds);

    /**
     * @brief Sets the HTTP method for subsequent requests.
     * @param method HTTP method enum value (Get, Post, Put, Patch, Delete).
     */
    void setHttpMethod(HttpMethod method);

    /**
     * @brief Returns the last HTTP response status code from the server.
     * @return HTTP status code (e.g., 200, 201, 400, 401, 403, 429, 500), or 0 if no request was made.
     */
    [[nodiscard]] int getLastResponseStatusCode() const;

    /**
     * @brief Returns the response body from the last HTTP request.
     * @return Null-terminated response body, or nullptr if no response was received.
     *         Only the prefix fitting the fixed internal buffer is retained. The buffer
     *         is overwritten on each request; copy the data if it must persist.
     */
    [[nodiscard]] const char* getResponseBody() const;

    /**
     * @brief Returns the size of the response body from the last HTTP request.
     * @return Retained response prefix length in bytes, or 0 if no response was received.
     */
    [[nodiscard]] size_t getResponseBodyLength() const;

    /**
     * @brief Clears the stored response body, including sensitive authentication data.
     */
    void clearResponseBody();

    /**
     * @brief Inquires whether the underlying transport driver is connected.
     * @return `true` if the transport driver reports a connected state.
     */
    [[nodiscard]] bool isConnected() override;

    /**
     * @brief Returns send success/failure counters for diagnostics aggregation.
     * @return Statistics struct with cumulative send counts.
     */
    [[nodiscard]] GatewayStatistics getStatistics() const override;

    /**
     * @brief Sends a general HTTP request with an optional payload, independent of TelemetryPackage.
     *
     * Enables common patterns like fetching configuration (GET), sending commands (POST),
     * or clearing resources (DELETE) without requiring a TelemetryPackage. Uses the same
     * authentication, content-type, and statistics tracking as sendTelemetryRecord().
     * Must be called from the network task context (e.g., processQueuedTelemetryData or
     * maintainNetworkServices) for thread safety.
     *
     * @param method HTTP method enum value (Get, Post, Put, Patch, Delete).
     * @param payload Optional JSON payload body. Pass nullptr for GET/DELETE requests.
     * @return True if the server responded with a valid success status code (2xx).
     * @runs_on{network}
     */
    bool sendRequest(HttpMethod method, const char* payload = nullptr);

    /**
     * @brief Polling contract hook: Serializes and ships the payload via HTTP.
     * @param telemetryPackage The payload to serialize and transmit.
     * @return True if the server responded with a valid success status code (2xx).
     */
    bool sendTelemetryRecord(const TelemetryPackage& telemetryPackage) override;

    /** @copydoc GatewayClient::sendTelemetryRecordWithDisposition() */
    DeliveryDisposition sendTelemetryRecordWithDisposition(
        const TelemetryPackage& telemetryPackage) override;
};

#endif // HTTP_GATEWAY_CLIENT_H
