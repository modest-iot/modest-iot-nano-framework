/**
 * @file HttpGatewayClient.cpp
 * @brief Implements HTTP transport for serialized telemetry packages with authentication support.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "HttpGatewayClient.h"
#include "ModestLog.h"
#if defined(ARDUINO_ARCH_ESP32)
#include "SecureNetworkSocket.h"
#endif // ARDUINO_ARCH_ESP32
#include <Arduino.h>
#include <Stream.h>
#include <cstddef>
#include <cstring>

namespace {
static constexpr char LOG_TAG[] = "HTTP";
static constexpr char HTTPS_SCHEME[] = "https://";
static constexpr size_t HTTPS_SCHEME_LENGTH = sizeof(HTTPS_SCHEME) - 1;
static constexpr int HTTP_SUCCESS_STATUS_MIN = 200;
static constexpr int HTTP_SUCCESS_STATUS_MAX = 299;
static constexpr int HTTP_CLIENT_ERROR_STATUS_MIN = 400;
static constexpr int HTTP_CLIENT_ERROR_STATUS_MAX = 499;
static constexpr int HTTP_REQUEST_TIMEOUT_STATUS = 408;
static constexpr int HTTP_TOO_EARLY_STATUS = 425;
static constexpr int HTTP_TOO_MANY_REQUESTS_STATUS = 429;

class BoundedResponseStream final : public Stream {
private:
    char* buffer;
    size_t bufferSize;
    size_t storedLength = 0;

public:
    BoundedResponseStream(char* buffer, const size_t bufferSize)
        : buffer(buffer), bufferSize(bufferSize) {
        if (bufferSize > 0) {
            buffer[0] = '\0';
        }
    }

    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}

    size_t write(const uint8_t value) override {
        return write(&value, 1);
    }

    size_t write(const uint8_t* source, const size_t sourceLength) override {
        if (bufferSize == 0 || source == nullptr) {
            return 0;
        }

        const size_t availableLength = bufferSize - 1 - storedLength;
        const size_t copyLength = sourceLength < availableLength ? sourceLength : availableLength;
        if (copyLength > 0) {
            memcpy(buffer + storedLength, source, copyLength);
            storedLength += copyLength;
            buffer[storedLength] = '\0';
        }
        // Consume all input bytes while retaining only the bounded response prefix.
        return sourceLength;
    }

    [[nodiscard]] size_t getStoredLength() const { return storedLength; }
};
}

HttpGatewayClient::HttpGatewayClient(ConnectivityDriver& transportDriver, const char* targetEndpoint,
                                     const HttpMethod method)
    : GatewayClient(transportDriver, targetEndpoint),
      contentTypeHeader(DEFAULT_CONTENT_TYPE),
      httpMethod(method),
      lastResponseStatusCode(0),
      sendsSucceededCount(0),
      sendsFailedCount(0),
#if defined(ARDUINO_ARCH_ESP32)
      secureNetworkSocket(nullptr),
#endif
      serializationBuffer{},
      responseBuffer{},
      responseBodyLength(0)
{
}

#if defined(ARDUINO_ARCH_ESP32)
HttpGatewayClient::HttpGatewayClient(ConnectivityDriver& transportDriver,
                                     const SecureNetworkSocket& secureNetworkSocket,
                                     const char* targetEndpoint,
                                     const HttpMethod method)
    : HttpGatewayClient(transportDriver, targetEndpoint, method) {
    this->secureNetworkSocket = &secureNetworkSocket;
}
#endif

HttpGatewayClient::~HttpGatewayClient() {
    clearAuthorizationHeader();
    clearResponseBody();
}

void HttpGatewayClient::clearAuthorizationHeader() {
    volatile char* storedHeader = authorizationHeader;
    for (size_t index = 0; index < sizeof(authorizationHeader); ++index) {
        storedHeader[index] = '\0';
    }
    authorizationHeaderConfigured = false;
}

bool HttpGatewayClient::setAuthorizationHeader(const char* authorizationHeaderValue) {
    clearAuthorizationHeader();
    if (authorizationHeaderValue == nullptr) {
        return true;
    }

    size_t length = 0;
    while (authorizationHeaderValue[length] != '\0') {
        const unsigned char character = static_cast<unsigned char>(authorizationHeaderValue[length]);
        if (length >= sizeof(authorizationHeader) - 1 || character < 0x20 || character == 0x7f) {
            clearAuthorizationHeader();
            return false;
        }
        ++length;
    }
    if (length == 0) {
        return false;
    }

    std::memcpy(authorizationHeader, authorizationHeaderValue, length);
    authorizationHeader[length] = '\0';
    authorizationHeaderConfigured = true;
    return true;
}

bool HttpGatewayClient::setOperationTimeouts(const uint16_t connectionTimeoutMillisecondsValue,
                                              const uint16_t responseTimeoutMillisecondsValue) {
    if (connectionTimeoutMillisecondsValue == 0 || responseTimeoutMillisecondsValue == 0) {
        return false;
    }
    connectionTimeoutMilliseconds = connectionTimeoutMillisecondsValue;
    responseTimeoutMilliseconds = responseTimeoutMillisecondsValue;
    return true;
}

void HttpGatewayClient::setHttpMethod(const HttpMethod method) {
    httpMethod = method;
}

int HttpGatewayClient::getLastResponseStatusCode() const {
    return lastResponseStatusCode;
}

const char* HttpGatewayClient::getResponseBody() const {
    return responseBodyLength > 0 ? responseBuffer : nullptr;
}

size_t HttpGatewayClient::getResponseBodyLength() const {
    return responseBodyLength;
}

void HttpGatewayClient::clearResponseBody() {
    memset(responseBuffer, 0, sizeof(responseBuffer));
    responseBodyLength = 0;
}

bool HttpGatewayClient::isConnected() {
    return communicationTransportDriver.isConnected() && httpClientEndpoint.connected();
}

GatewayStatistics HttpGatewayClient::getStatistics() const {
    GatewayStatistics stats;
    stats.sendsSucceeded = sendsSucceededCount.load(std::memory_order_relaxed);
    stats.sendsFailed = sendsFailedCount.load(std::memory_order_relaxed);
    return stats;
}

bool HttpGatewayClient::sendRequest(const HttpMethod method, const char* payload) {
    return executeHttpRequest(method, payload);
}

bool HttpGatewayClient::sendTelemetryRecord(const TelemetryPackage& telemetryPackage) {
    lastTelemetryFailurePermanent = false;
    if (!isServiceEndpointUrlConfigured()) {
        MODEST_LOG_E(LOG_TAG, "Cannot send HTTP request without a valid endpoint URL");
        sendsFailedCount++;
        lastTelemetryFailurePermanent = true;
        return false;
    }

    // Check transport capability before processing
    if (!communicationTransportDriver.canTransmit()) {
        communicationTransportDriver.connect();
        sendsFailedCount++;
        return false;
    }

    // Serialize telemetry payload into bounded buffer
    if (const size_t serializedLength = telemetryPackage.serializeToBuffer(serializationBuffer, SERIALIZATION_BUFFER_SIZE); serializedLength == 0) {
        sendsFailedCount++;
        lastTelemetryFailurePermanent = true;
        return false;
    }

    const bool success = executeHttpRequest(httpMethod, serializationBuffer);
    const int statusCode = lastResponseStatusCode;
    const bool isClientError = statusCode >= HTTP_CLIENT_ERROR_STATUS_MIN &&
                               statusCode <= HTTP_CLIENT_ERROR_STATUS_MAX;
    lastTelemetryFailurePermanent = !success && isClientError &&
                                    statusCode != HTTP_REQUEST_TIMEOUT_STATUS &&
                                    statusCode != HTTP_TOO_EARLY_STATUS &&
                                    statusCode != HTTP_TOO_MANY_REQUESTS_STATUS;
    return success;
}

DeliveryDisposition HttpGatewayClient::sendTelemetryRecordWithDisposition(
    const TelemetryPackage& telemetryPackage) {
    if (sendTelemetryRecord(telemetryPackage)) {
        return DeliveryDisposition::Delivered;
    }
    return lastTelemetryFailurePermanent
               ? DeliveryDisposition::PermanentFailure
               : DeliveryDisposition::RetryableFailure;
}

bool HttpGatewayClient::executeHttpRequest(const HttpMethod method, const char* payload) {
    clearResponseBody();
    lastResponseStatusCode = 0;

    if (!isServiceEndpointUrlConfigured()) {
        MODEST_LOG_E(LOG_TAG, "Cannot send HTTP request without a valid endpoint URL");
        sendsFailedCount++;
        return false;
    }

    // Check transport capability before processing
    if (!communicationTransportDriver.canTransmit()) {
        communicationTransportDriver.connect();
        sendsFailedCount++;
        return false;
    }

    // HTTPS requires the driver's certificate-validating TLS capability; never
    // silently downgrade or accept an explicitly insecure TLS socket.
    const bool usesHttpsEndpoint = strncmp(serviceEndpointUrl, HTTPS_SCHEME, HTTPS_SCHEME_LENGTH) == 0;
#if defined(ARDUINO_ARCH_ESP32)
    const bool hasConfiguredSecureSocket = secureNetworkSocket != nullptr &&
                                           secureNetworkSocket->isConfigured();
    if (usesHttpsEndpoint != hasConfiguredSecureSocket ||
        (usesHttpsEndpoint && !secureNetworkSocket->isCertificateValidationEnabled())) {
#else
    if (usesHttpsEndpoint) {
#endif
        MODEST_LOG_E(LOG_TAG, "HTTPS requires a certificate-validating TLS socket");
        sendsFailedCount++;
        lastResponseStatusCode = 0;
        return false;
    }

    // Authorization headers carry credentials and must never cross an
    // unauthenticated plaintext transport, even when the caller uses a generic
    // HTTP URL rather than the ClimateDataUploader example.
    if (authorizationHeaderConfigured && !usesHttpsEndpoint) {
        MODEST_LOG_E(LOG_TAG, "Authorization headers require HTTPS");
        sendsFailedCount++;
        lastResponseStatusCode = 0;
        return false;
    }

    // Execute HTTP request within the NetworkWorker thread context
    httpClientEndpoint.setConnectTimeout(connectionTimeoutMilliseconds);
    httpClientEndpoint.setTimeout(responseTimeoutMilliseconds);
#if defined(ARDUINO_ARCH_ESP32)
    bool endpointReady = true;
    if (secureNetworkSocket != nullptr) {
        endpointReady = httpClientEndpoint.begin(*secureNetworkSocket->networkSocket, serviceEndpointUrl);
    } else {
        httpClientEndpoint.begin(serviceEndpointUrl);
    }
#else
    httpClientEndpoint.begin(serviceEndpointUrl);
    const bool endpointReady = true;
#endif
    if (!endpointReady) {
        sendsFailedCount++;
        lastResponseStatusCode = 0;
        return false;
    }
    httpClientEndpoint.addHeader(HTTP_HEADER_CONTENT_TYPE, contentTypeHeader);

    // Add authorization header if configured
    if (authorizationHeaderConfigured) {
        httpClientEndpoint.addHeader(HTTP_HEADER_AUTHORIZATION, authorizationHeader);
    }

    // Send request using the specified HTTP method
    // ReSharper disable once CppEntityAssignedButNoRead
    const char* httpMethodString;
    int httpResponseStatusCode;
    switch (method) {
        case HttpMethod::Get:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "GET";
            httpResponseStatusCode = httpClientEndpoint.GET();
            break;
        case HttpMethod::Post:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "POST";
            httpResponseStatusCode = httpClientEndpoint.POST(payload != nullptr ? payload : "");
            break;
        case HttpMethod::Put:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "PUT";
            httpResponseStatusCode = httpClientEndpoint.PUT(payload != nullptr ? payload : "");
            break;
        case HttpMethod::Patch:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "PATCH";
            httpResponseStatusCode = httpClientEndpoint.sendRequest("PATCH", payload != nullptr ? payload : "");
            break;
        case HttpMethod::Delete:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "DELETE";
            httpResponseStatusCode = httpClientEndpoint.sendRequest("DELETE", "");
            break;
        default:
            // ReSharper disable once CppAssignedValueIsNeverUsed
            httpMethodString = "UNKNOWN";
            MODEST_LOG_W(LOG_TAG, "Unsupported HTTP method: %s", httpMethodString);
            sendsFailedCount++;
            lastResponseStatusCode = 0;
            httpClientEndpoint.end();
            return false;
    }

    lastResponseStatusCode = httpResponseStatusCode;

    if (httpResponseStatusCode > 0) {
        BoundedResponseStream responseStream(responseBuffer, sizeof(responseBuffer));
        (void) httpClientEndpoint.writeToStream(&responseStream);
        responseBodyLength = responseStream.getStoredLength();
    }

    httpClientEndpoint.end();

    const bool success = httpResponseStatusCode >= HTTP_SUCCESS_STATUS_MIN &&
                         httpResponseStatusCode <= HTTP_SUCCESS_STATUS_MAX;
    if (success) {
        sendsSucceededCount++;
        MODEST_LOG_D(LOG_TAG, "Sent request via %s (status: %d)", httpMethodString, httpResponseStatusCode);
    } else {
        sendsFailedCount++;
        MODEST_LOG_W(LOG_TAG, "Failed request via %s (status: %d)", httpMethodString, httpResponseStatusCode);
    }

    return success;
}
