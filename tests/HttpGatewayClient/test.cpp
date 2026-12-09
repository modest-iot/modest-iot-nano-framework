#include <time.h>
/**
 * @file test.cpp
 * @brief Host tests for HttpGatewayClient HTTP telemetry gateway.
 * @ingroup gateway_module
 * @date 2026-11-12
 * @version 1.0
 */

#include "HttpGatewayClient.h"
#include "WiFiConnectivityDriver.h"
#include "TelemetryPackage.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include "JsonTelemetryWriter.h"
#include "ModestLog.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

std::vector<std::string> capturedLogMessages;

void captureLogMessage(const int, const char*, const char* format, va_list arguments) {
    char message[256];
    std::vsnprintf(message, sizeof(message), format, arguments);
    capturedLogMessages.emplace_back(message);
}

/**
 * @brief Minimal telemetry payload for testing serialization.
 */
class TestTelemetryPayload : public TelemetryPackage {
protected:
    void write(TelemetryWriter& writer) const override {
        writer.field("temperature", 24.5f);
        writer.field("humidity", 65.0f);
    }
};

class OversizedTelemetryPayload : public TelemetryPackage {
private:
    char payload[600];

public:
    OversizedTelemetryPayload() {
        std::memset(payload, 'x', sizeof(payload) - 1);
        payload[sizeof(payload) - 1] = '\0';
    }

    void write(TelemetryWriter& writer) const override {
        writer.field("payload", payload);
    }
};

} // namespace

[[nodiscard]] int main() {
    // 1. Constructor initializes statistics to zero
    {
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 0);
        assert(!gatewayClient.isConnected());
        assert(gatewayClient.getLastResponseStatusCode() == 0);
        assert(gatewayClient.getResponseBody() == nullptr);
        assert(gatewayClient.getResponseBodyLength() == 0);
    }

    // 2. Endpoint configuration is copied, bounded, and rejects invalid initial values
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);

        char endpoint[] = "http://example.com/original";
        HttpGatewayClient gatewayClient(driver, endpoint);
        std::strcpy(endpoint, "http://example.com/changed");
        assert(gatewayClient.isServiceEndpointUrlConfigured());
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastUrl == "http://example.com/original");

        char replacementEndpoint[] = "http://example.com/replacement";
        assert(gatewayClient.trySetServiceEndpointUrl(replacementEndpoint));
        std::strcpy(replacementEndpoint, "http://example.com/changed");
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastUrl == "http://example.com/replacement");

        char maximumEndpoint[HttpGatewayClient::MAX_SERVICE_ENDPOINT_URL_LENGTH + 1];
        std::memset(maximumEndpoint, 'u', sizeof(maximumEndpoint) - 1);
        maximumEndpoint[sizeof(maximumEndpoint) - 1] = '\0';
        assert(gatewayClient.trySetServiceEndpointUrl(maximumEndpoint));
        maximumEndpoint[0] = 'x';
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastUrl.size() == HttpGatewayClient::MAX_SERVICE_ENDPOINT_URL_LENGTH);
        const std::string acceptedEndpoint = HTTPClient::lastUrl;

        char oversizedEndpoint[HttpGatewayClient::MAX_SERVICE_ENDPOINT_URL_LENGTH + 2];
        std::memset(oversizedEndpoint, 'o', sizeof(oversizedEndpoint) - 1);
        oversizedEndpoint[sizeof(oversizedEndpoint) - 1] = '\0';
        assert(!gatewayClient.trySetServiceEndpointUrl(oversizedEndpoint));
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastUrl == acceptedEndpoint);

        HttpGatewayClient invalidGateway(driver, oversizedEndpoint);
        assert(!invalidGateway.isServiceEndpointUrlConfigured());
        TestTelemetryPayload payload;
        assert(invalidGateway.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::PermanentFailure);
        assert(!invalidGateway.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::beginCount == 4);
        WiFi.setStatus(WL_DISCONNECTED);
    }

    // 3. sendTelemetryRecord fails when transport cannot transmit
    {
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::RetryableFailure);

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 1);
    }

    // 3. sendTelemetryRecord succeeds when transport is connected
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::simulateSuccessResponse(200, "{\"status\":\"ok\"}");

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecord(payload));

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 1);
        assert(stats.sendsFailed == 0);
        assert(gatewayClient.getLastResponseStatusCode() == 200);
        assert(gatewayClient.getResponseBody() != nullptr);
        assert(std::string(gatewayClient.getResponseBody()) == "{\"status\":\"ok\"}");
    }

    // 4. sendRequest with different HTTP methods
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        // Test GET
        HTTPClient::simulateSuccessResponse(200);
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::getCount == 1);

        // Test POST
        HTTPClient::simulateSuccessResponse(201, "{\"id\":123}");
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Post, "{\"data\":\"test\"}"));
        assert(HTTPClient::postCount == 1);
        assert(gatewayClient.getLastResponseStatusCode() == 201);

        // Test PUT
        HTTPClient::simulateSuccessResponse(200);
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Put, "{\"data\":\"updated\"}"));
        assert(HTTPClient::putCount == 1);

        // Test DELETE
        HTTPClient::simulateSuccessResponse(204);
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Delete));
        assert(HTTPClient::deleteCount == 1);
    }

    // 5. setHttpMethod changes the HTTP method for sendTelemetryRecord
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, "http://example.com/api", HttpGatewayClient::HttpMethod::Get);
        gatewayClient.setHttpMethod(HttpGatewayClient::HttpMethod::Put);

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecord(payload));
        assert(HTTPClient::putCount == 1);
    }

    // 6. setAuthorizationHeader sets the auth header
    {
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        assert(gatewayClient.setAuthorizationHeader("Bearer test_token_123"));
        // Auth header is stored internally; verify it doesn't crash
    }

    // 7. Unauthorized HTTP response is a permanent delivery failure
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::setResponse(401, "{\"error\":\"unauthorized\"}");

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::PermanentFailure);

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 1);
        assert(gatewayClient.getLastResponseStatusCode() == 401);
    }

    // 8. Response body handling
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::simulateSuccessResponse(200, "{\"message\":\"success\",\"count\":5}");

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");

        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Post, "{\"query\":\"data\"}"));
        const char* body = gatewayClient.getResponseBody();
        assert(body != nullptr);
        assert(std::string(body).find("\"message\"") != std::string::npos);
        assert(gatewayClient.getResponseBodyLength() > 0);
    }

    // 9. HTTPS fails closed unless the driver has configured a TLS socket
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);

        HttpGatewayClient gatewayClient(driver, "https://example.com/api");
        assert(!gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::beginCount == 0);
        assert(HTTPClient::beginWithNetworkClientCount == 0);
    }

    // 10. HTTPS uses the driver-owned socket exposed through its TLS capability handle
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        const char caCertificate[] = "-----BEGIN CERTIFICATE-----\ntest\n-----END CERTIFICATE-----";
        assert(driver.configureSecureSocket(caCertificate));
        const auto* secureNetworkSocket = driver.getSecureNetworkSocket();
        assert(secureNetworkSocket != nullptr);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, *secureNetworkSocket, "https://example.com/api");
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::beginWithNetworkClientCount == 1);
        assert(HTTPClient::lastNetworkClient == &driver.getNetworkSocket());
    }

    // 11. HTTPS rejects a TLS socket configured without peer certificate validation
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        assert(driver.configureInsecureSocket());
        const auto* secureNetworkSocket = driver.getSecureNetworkSocket();
        assert(secureNetworkSocket != nullptr);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, *secureNetworkSocket, "https://example.com/api");
        assert(!gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::beginCount == 0);
        assert(HTTPClient::beginWithNetworkClientCount == 0);
    }

    // 12. Authorization headers are never sent over plain HTTP
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        assert(gatewayClient.setAuthorizationHeader("Bearer test_token_123"));
        assert(!gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::beginCount == 0);
        assert(HTTPClient::beginWithNetworkClientCount == 0);
    }

    // 13. Authorization values are copied, bounded, and reject header injection
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        const char caCertificate[] = "-----BEGIN CERTIFICATE-----\ntest\n-----END CERTIFICATE-----";
        assert(driver.configureSecureSocket(caCertificate));
        const auto* secureNetworkSocket = driver.getSecureNetworkSocket();
        assert(secureNetworkSocket != nullptr);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, *secureNetworkSocket, "https://example.com/api");
        char callerAuthorization[] = "Bearer caller-owned-token";
        assert(gatewayClient.setAuthorizationHeader(callerAuthorization));
        std::memset(callerAuthorization, 'x', sizeof(callerAuthorization) - 1);
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastAuthorizationHeader == "Bearer caller-owned-token");

        const char injectedAuthorization[] = "Bearer valid\r\nX-Injected: yes";
        assert(!gatewayClient.setAuthorizationHeader(injectedAuthorization));
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastAuthorizationHeader.empty());

        char oversizedAuthorization[513];
        std::memset(oversizedAuthorization, 'a', sizeof(oversizedAuthorization) - 1);
        oversizedAuthorization[sizeof(oversizedAuthorization) - 1] = '\0';
        assert(!gatewayClient.setAuthorizationHeader(oversizedAuthorization));
    }

    // 14. HTTP timeout settings are applied and zero is rejected
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::simulateSuccessResponse(200);

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        assert(gatewayClient.setOperationTimeouts(1250, 2500));
        assert(!gatewayClient.setOperationTimeouts(0, 2500));
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(HTTPClient::lastConnectTimeoutMilliseconds == 1250);
        assert(HTTPClient::lastResponseTimeoutMilliseconds == 2500);
    }

    // 15. Server errors remain retryable
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::setResponse(503, "temporarily unavailable");

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::RetryableFailure);
        assert(gatewayClient.getLastResponseStatusCode() == 503);
    }

    // 16. Rate limiting is retryable even though it is an HTTP client error
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        HTTPClient::setResponse(429, "too many requests");

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::RetryableFailure);
    }

    // 17. Request logs never expose query-string credentials
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        const char caCertificate[] = "-----BEGIN CERTIFICATE-----\ntest\n-----END CERTIFICATE-----";
        assert(driver.configureSecureSocket(caCertificate));
        const auto* secureNetworkSocket = driver.getSecureNetworkSocket();
        assert(secureNetworkSocket != nullptr);
        HTTPClient::setResponse(500, "server error");
        const char endpoint[] = "https://example.com/api?access_token=private-query-token";
        HttpGatewayClient gatewayClient(driver, *secureNetworkSocket, endpoint);

        capturedLogMessages.clear();
        modest_iot::setLogSink(captureLogMessage);
        assert(!gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Post, "{}"));
        assert(capturedLogMessages.size() == 1);
        assert(capturedLogMessages[0].find("private-query-token") == std::string::npos);
        assert(capturedLogMessages[0].find("Failed request via POST (status: 500)") != std::string::npos);
        modest_iot::setLogSink(nullptr);
    }

    // 18. Serialization overflow emits only the detailed writer diagnostic
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        WiFi.setStatus(WL_CONNECTED);
        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        OversizedTelemetryPayload payload;

        capturedLogMessages.clear();
        modest_iot::setLogSink(captureLogMessage);
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::PermanentFailure);
        assert(gatewayClient.getStatistics().sendsFailed == 1);
        assert(capturedLogMessages.size() == 1);
        assert(capturedLogMessages[0].find("Buffer overflow writing string field: payload") !=
               std::string::npos);
        modest_iot::setLogSink(nullptr);
    }

    // 19. Oversized responses stream through bounded storage without getString()
    {
        HTTPClient::resetMockState();
        WiFiConnectivityDriver driver("test_ssid", "test_password");
        driver.connect();
        WiFi.setStatus(WL_CONNECTED);
        constexpr size_t oversizedBodyLength = 8192;
        constexpr size_t expectedStoredLength = 511;
        const std::string oversizedResponse(oversizedBodyLength, 'r');
        HTTPClient::simulateSuccessResponse(200, oversizedResponse);

        HttpGatewayClient gatewayClient(driver, "http://example.com/api");
        assert(gatewayClient.sendRequest(HttpGatewayClient::HttpMethod::Get));
        assert(gatewayClient.getResponseBodyLength() == expectedStoredLength);
        assert(std::string(gatewayClient.getResponseBody()) ==
               oversizedResponse.substr(0, expectedStoredLength));
        assert(HTTPClient::writeToStreamCallCount == 1);
        assert(HTTPClient::getStringCallCount == 0);
        assert(HTTPClient::responseBytesStreamed == oversizedBodyLength);
    }

    return 0;
}
