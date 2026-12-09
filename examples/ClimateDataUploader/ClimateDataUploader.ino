/**
 * @file ClimateDataUploader.ino
 * @brief Posts climate readings to a REST API with offline buffering support.
 *
 * This example demonstrates a grounded real-world device: a climate data uploader
 * that reads temperature and humidity from a DHT22 sensor and posts the readings
 * to an HTTPS REST API endpoint. It handles authentication by acquiring a Bearer
 * token before sending telemetry data. When the network is unavailable, failed
 * sends are buffered in LittleFS via TelemetryBuffer and replayed when connectivity
 * is restored.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `TelemetryPackage` subclass for custom data schema
 * - `HttpGatewayClient` for HTTP-based telemetry transmission
 * - `sendRequest()` for arbitrary HTTP requests (GET, POST, etc.)
 * - `getResponseBody()` and `getLastResponseStatusCode()` for response handling
 * - `setAuthorizationHeader()` for Bearer token authentication
 * - `getStatistics()` for send success/failure tracking
 * - `TelemetryBuffer` for offline persistence with FIFO eviction and replay
 * - `Device::setFirmwareVersion()` for fleet management in telemetry
 * - `DhtSensor` for temperature and humidity measurement
 * - `WiFiConnectivityDriver` with `waitForConnection()` timeout
 * - Loop-less, event-driven asynchronous execution via `initializeAsynchronousEngine()`
 *
 * @date 2026-11-15
 * @version 1.1
 */

#include <Arduino.h>
#include <atomic>
#include <cstring>
#include <memory>
#include "ModestIoT.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
namespace ExampleSecrets {
static const char WIFI_SSID[] = "";
static const char WIFI_PASSWORD[] = "";
static const char API_CA_CERTIFICATE[] = "";
static const char AUTHENTICATION_ENDPOINT_URL[] = "";
static const char TELEMETRY_ENDPOINT_URL[] = "";
}
#endif

/** @name Hardware Configuration */
//@{
/** @brief GPIO pin for the DHT22 sensor data line. */
static const int CLIMATE_ONE_WIRE_BUS_PIN = 4;
/** @brief Hardware timer channel for the sampling engine. */
static const uint8_t HARDWARE_TIMER_CHANNEL_INDEX = 0;
//@} // Hardware Configuration

/** @name Network Configuration */
//@{
/** @brief Wi-Fi SSID for the device to connect to. */
static const char* WIRELESS_SSID = ExampleSecrets::WIFI_SSID;
/** @brief Wi-Fi password for authentication. */
static const char* WIRELESS_PASSWORD = ExampleSecrets::WIFI_PASSWORD;
/** @brief Trusted CA certificate for both HTTPS API endpoints. */
static const char* API_CA_CERTIFICATE = ExampleSecrets::API_CA_CERTIFICATE;
/** @brief Maximum time to wait for Wi-Fi connection before timing out. */
static const unsigned long CONNECTION_TIMEOUT_IN_MILLISECONDS = 15000;
//@} // Network Configuration

/** @name API Endpoints */
//@{
/** @brief REST API endpoint for acquiring a Bearer authentication token. */
static const char* AUTHENTICATION_ENDPOINT_URL = ExampleSecrets::AUTHENTICATION_ENDPOINT_URL;
/** @brief REST API endpoint for posting telemetry data. */
static const char* TELEMETRY_ENDPOINT_URL = ExampleSecrets::TELEMETRY_ENDPOINT_URL;
//@} // API Endpoints

/** @name Timing Configuration */
//@{
/** @brief Interval between climate sensor readings. */
static const unsigned long TELEMETRY_POLLING_INTERVAL_IN_MILLISECONDS = 1000;
/** @brief Minimum delay between buffered replay attempts while Wi-Fi is connected. */
static const unsigned long BUFFERED_REPLAY_RETRY_INTERVAL_IN_MILLISECONDS = 30000;
/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;
//@} // Timing Configuration

/** @name Framework Configuration */
//@{
/** @brief Sampler event queue length for HTTP telemetry operation. */
static const int SAMPLER_QUEUE_LENGTH = 10;
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;
//@} // Framework Configuration

/** @name Telemetry JSON Keys */
//@{
/** @brief JSON key for temperature in Celsius. */
#define JSON_KEY_TEMPERATURE_IN_CELSIUS "temperatureInCelsius"
/** @brief JSON key for humidity in percentage. */
#define JSON_KEY_HUMIDITY_IN_PERCENTAGE "humidityInPercentage"
//@} // Telemetry JSON Keys

/** @name Bearer Token Parsing Configuration */
//@{
/** @brief JSON key for the authentication token in the response body. */
static const char* BEARER_TOKEN_JSON_KEY = "token";
/** @brief Prefix string before the token value in the JSON response. */
static const char* BEARER_TOKEN_VALUE_PREFIX = ": \"";
/** @brief Delimiter character that ends the token value in the JSON response. */
static const char BEARER_TOKEN_VALUE_DELIMITER = '"';
/** @brief The "Bearer " prefix including the trailing space. */
static const char* BEARER_AUTHORIZATION_PREFIX = "Bearer ";
/** @brief Length of the "Bearer " prefix plus null terminator. */
static const size_t BEARER_AUTHORIZATION_PREFIX_LENGTH_WITH_NULL = 8;
/** @brief Maximum accepted Bearer token length. */
static const size_t BEARER_TOKEN_MAX_LENGTH = 128;
/** @brief Buffer size for the Authorization header string. */
static const size_t BEARER_AUTHORIZATION_HEADER_MAX_LENGTH = 150;
//@} // Bearer Token Parsing Configuration

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all ClimateDataUploader serial output. */
static const char* CLIMATE_DATA_UPLOADER_LOG_PREFIX = "[ClimateDataUploader]";
//@} // Serial Output Configuration

/**
 * @brief Extracts a Bearer token from a JSON response body and builds
 * the complete authorization header.
 *
 * Parses a JSON response such as `{"token": "abc123"}` and returns a
 * ready-to-use "Bearer abc123" header string. This utility isolates all
 * token parsing and header formatting logic from the application mediator.
 */
class BearerTokenParser {
public:
    /**
     * @brief Extracts the token from a JSON response and builds the
     * complete Bearer authorization header in a single call.
     * @param responseBody The raw JSON response string.
     * @param outAuthorizationHeader Buffer to receive the formatted header
     * (must be at least BEARER_AUTHORIZATION_HEADER_MAX_LENGTH bytes).
     * @param maxHeaderLength Maximum length of the header buffer.
     * @return True if the authorization header was successfully built.
     */
    static bool buildAuthorizationHeader(const char* responseBody,
                                          char* outAuthorizationHeader,
                                          size_t maxHeaderLength) {
        if (responseBody == nullptr || outAuthorizationHeader == nullptr || maxHeaderLength == 0) {
            return false;
        }

        const char* keyPos = strstr(responseBody, BEARER_TOKEN_JSON_KEY);
        if (keyPos == nullptr) {
            return false;
        }

        const char* valuePrefixPos = strstr(keyPos, BEARER_TOKEN_VALUE_PREFIX);
        if (valuePrefixPos == nullptr) {
            return false;
        }

        // Skip past the prefix `": "` to reach the actual token value
        const char* tokenStart = valuePrefixPos + strlen(BEARER_TOKEN_VALUE_PREFIX);
        const char* tokenEnd = strchr(tokenStart, BEARER_TOKEN_VALUE_DELIMITER);
        if (tokenEnd == nullptr) {
            return false;
        }

        const size_t tokenLength = tokenEnd - tokenStart;
        if (tokenLength == 0 || tokenLength > BEARER_TOKEN_MAX_LENGTH ||
            maxHeaderLength < BEARER_AUTHORIZATION_PREFIX_LENGTH_WITH_NULL ||
            tokenLength >= maxHeaderLength - BEARER_AUTHORIZATION_PREFIX_LENGTH_WITH_NULL) {
            return false;
        }

        // RFC 6750's b64token characters exclude whitespace and control bytes,
        // preventing a response value from injecting additional HTTP headers.
        for (size_t index = 0; index < tokenLength; ++index) {
            const char character = tokenStart[index];
            const bool isAlphaNumeric = (character >= 'A' && character <= 'Z') ||
                                        (character >= 'a' && character <= 'z') ||
                                        (character >= '0' && character <= '9');
            const bool isAllowedPunctuation = character == '-' || character == '.' ||
                                              character == '_' || character == '~' ||
                                              character == '+' || character == '/' ||
                                              character == '=';
            if (!isAlphaNumeric && !isAllowedPunctuation) {
                return false;
            }
        }

        // Build the complete "Bearer <token>" authorization header
        snprintf(outAuthorizationHeader, maxHeaderLength, "%s%.*s",
                 BEARER_AUTHORIZATION_PREFIX, static_cast<int>(tokenLength), tokenStart);
        return true;
    }
};

/** @name Concrete Application Data Schema Specification */
//@{

class ClimateTelemetryPackage : public TelemetryPackage {
private:
    float temperatureInCelsius;
    float humidityInPercentage;

public:
    ClimateTelemetryPackage(float temperature, float humidity)
        : temperatureInCelsius(temperature),
          humidityInPercentage(humidity) {}

    ~ClimateTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(JSON_KEY_TEMPERATURE_IN_CELSIUS, temperatureInCelsius);
        writer.field(JSON_KEY_HUMIDITY_IN_PERCENTAGE, humidityInPercentage);
    }
};
//@} // Concrete Application Data Schema Specification

/** @name Application Mediator Implementation */
//@{

class ClimateDataUploader : public Device {
private:
    DhtSensor climateSensor;
    HttpGatewayClient& gatewayClient;
    WiFiConnectivityDriver* wifiTransport = nullptr;
    char authorizationHeaderBuffer[BEARER_AUTHORIZATION_HEADER_MAX_LENGTH]{};
    std::atomic<bool> replayEndpointConfigured{false};
    mutable unsigned long lastReplayAttemptMs = 0;
    mutable bool replayAttempted = false;

    void packageAndQueueTelemetrySnapshot() {
        auto packet = std::make_unique<ClimateTelemetryPackage>(
            climateSensor.getTemperatureInCelsius(),
            climateSensor.getRelativeHumidityInPercentage()
        );
        enqueueTelemetryPayload(std::move(packet));
    }

    /**
     * @brief Replays buffered packets in order using claim/send/acknowledge.
     * One pass makes at most one attempt per packet and stops at the first failure.
     * @note Replay passes are rate-limited to one per 30 seconds while connected;
     *       later passes retry retained records. Delivery is at-least-once when
     *       a remote acknowledgment is ambiguous.
     */
    void replayBufferedPackets() const {
        TelemetryPacketClaim claim;
        while (TelemetryBuffer::claimNext(claim)) {
            Serial.printf("%s Replaying buffered packet %lu.\n", CLIMATE_DATA_UPLOADER_LOG_PREFIX,
                          static_cast<unsigned long>(claim.packetId));
            const bool requestSent = gatewayClient.sendRequest(
                HttpGatewayClient::HttpMethod::Post, claim.payload.c_str());
            const int statusCode = gatewayClient.getLastResponseStatusCode();
            const bool delivered = requestSent && statusCode >= 200 && statusCode < 300;
            const bool retryable = !requestSent &&
                                   (statusCode < 400 || statusCode >= 500 ||
                                    statusCode == 408 || statusCode == 425 || statusCode == 429);
            if (retryable) {
                Serial.printf("%s Replay failed (HTTP %d); packet retained for a later attempt.\n",
                              CLIMATE_DATA_UPLOADER_LOG_PREFIX, statusCode);
                break;
            }
            if (!delivered) {
                if (!TelemetryBuffer::discard(claim)) {
                    Serial.printf("%s Permanent replay failure (HTTP %d), but local discard failed; packet retained.\n",
                                  CLIMATE_DATA_UPLOADER_LOG_PREFIX, statusCode);
                    break;
                }
                Serial.printf("%s Packet %lu permanently rejected (HTTP %d) and explicitly discarded.\n",
                              CLIMATE_DATA_UPLOADER_LOG_PREFIX,
                              static_cast<unsigned long>(claim.packetId), statusCode);
                continue;
            }
            if (!TelemetryBuffer::acknowledge(claim)) {
                Serial.printf("%s Delivery succeeded but local acknowledgment failed; packet retained.\n",
                              CLIMATE_DATA_UPLOADER_LOG_PREFIX);
                break;
            }
            Serial.printf("%s Packet %lu delivered and acknowledged.\n", CLIMATE_DATA_UPLOADER_LOG_PREFIX,
                          static_cast<unsigned long>(claim.packetId));
        }
        if (TelemetryBuffer::hasBufferedPackets()) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) +
                            " Replay pass stopped; buffered packets remain for a later attempt.").c_str());
        } else {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Buffered packet replay complete.").c_str());
        }
    }

    /**
     * @brief Acquires a Bearer token from the authentication endpoint.
     * @return True if the token was successfully retrieved and configured.
     */
    bool acquireBearerToken() {
        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Requesting Bearer token...").c_str());

        bool tokenReceived = gatewayClient.sendRequest(
            HttpGatewayClient::HttpMethod::Get, nullptr);

        if (!tokenReceived) {
            gatewayClient.clearResponseBody();
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Failed to obtain Bearer token").c_str());
            return false;
        }

        int statusCode = gatewayClient.getLastResponseStatusCode();
        Serial.printf("%s Token endpoint responded: %d\n", CLIMATE_DATA_UPLOADER_LOG_PREFIX, statusCode);

        const char* responseBody = gatewayClient.getResponseBody();
        if (responseBody == nullptr) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Empty response from token endpoint").c_str());
            return false;
        }

        if (!BearerTokenParser::buildAuthorizationHeader(responseBody, authorizationHeaderBuffer,
                                                         sizeof(authorizationHeaderBuffer))) {
            memset(authorizationHeaderBuffer, 0, sizeof(authorizationHeaderBuffer));
            gatewayClient.clearResponseBody();
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Could not parse token from response").c_str());
            return false;
        }

        gatewayClient.clearResponseBody();
        if (!gatewayClient.setAuthorizationHeader(authorizationHeaderBuffer)) {
            memset(authorizationHeaderBuffer, 0, sizeof(authorizationHeaderBuffer));
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) +
                            " Authorization header was rejected.").c_str());
            return false;
        }
        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Bearer token configured.").c_str());
        return true;
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(
        const TelemetryPackage* rawQueueItemPayload) const override {
        if (rawQueueItemPayload == nullptr) {
            return DeliveryDisposition::Delivered;
        }

        const bool endpointReady = replayEndpointConfigured.load(std::memory_order_acquire);
        const DeliveryDisposition disposition = endpointReady
            ? gatewayClient.sendTelemetryRecordWithDisposition(*rawQueueItemPayload)
            : DeliveryDisposition::RetryableFailure;
        if (disposition == DeliveryDisposition::Delivered) {
            Serial.printf("%s Telemetry POST acknowledged (HTTP %d).\n",
                          CLIMATE_DATA_UPLOADER_LOG_PREFIX,
                          gatewayClient.getLastResponseStatusCode());
            return disposition;
        }
        if (disposition == DeliveryDisposition::Retained ||
            disposition == DeliveryDisposition::PermanentFailure) {
            return disposition;
        }

        // Persist transient failures before releasing the in-memory queue item.
        const String failedPayload = rawQueueItemPayload->toJsonString();
        if (TelemetryBuffer::store(failedPayload)) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) +
                            " Send failed; payload retained for offline replay.").c_str());
            return DeliveryDisposition::Retained;
        }

        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) +
                        " Send failed and payload could not be persisted; retrying in memory.").c_str());
        return DeliveryDisposition::RetryableFailure;
    }

    void maintainNetworkServices() const override {
        gatewayClient.service();
        if (!replayEndpointConfigured.load(std::memory_order_acquire) ||
            wifiTransport == nullptr || !wifiTransport->isConnected() ||
            !TelemetryBuffer::hasBufferedPackets()) {
            return;
        }

        const unsigned long now = millis();
        if (replayAttempted &&
            now - lastReplayAttemptMs < BUFFERED_REPLAY_RETRY_INTERVAL_IN_MILLISECONDS) {
            return;
        }
        replayAttempted = true;
        lastReplayAttemptMs = now;
        replayBufferedPackets();
    }

public:
    ClimateDataUploader(int climatePin, HttpGatewayClient& client,
                        unsigned long samplingIntervalInMilliseconds,
                        uint8_t timerGroupIndex = 0)
        : Device(samplingIntervalInMilliseconds, timerGroupIndex),
          climateSensor(climatePin, DhtSensor::SENSOR_MODEL_DHT22, this),
          gatewayClient(client)
    {
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendSensorToScheduler(&climateSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            Serial.println("[ClimateDataUploader] Failed to register the DHT22 sensor with the sampler.");
            return;
        }

        if (!initializeAsynchronousEngine(SAMPLER_QUEUE_LENGTH)) {
            return;
        }
    }

    ~ClimateDataUploader() override {
        stopAsynchronousEngine();
    }

    /**
     * @brief Handles sensor data-ready events to package and queue telemetry.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " DHT22 sample read.").c_str());
            packageAndQueueTelemetrySnapshot();
        }
    }

    void handle(Command command) override {}

    /**
     * @brief Prepares network communication, acquires authentication token,
     * and starts telemetry operations.
     * This method encapsulates all setup logic so the sketch's setup()
     * is only responsible for instance creation.
     * Each step cleans up partial state on failure, leaving the device
     * in a predictable state regardless of where initialization fails.
     * @param transport The Wi-Fi connectivity driver for network access.
     * @param authenticationEndpointUrl The authentication endpoint URL for token acquisition.
     * @param telemetryEndpointUrl The telemetry endpoint URL for POST requests.
     * @param connectionTimeoutInMilliseconds Maximum time to wait for Wi-Fi connection.
     * @return True if all initialization steps succeeded.
     */
    bool start(WiFiConnectivityDriver& transport,
                const char* authenticationEndpointUrl,
                const char* telemetryEndpointUrl,
                unsigned long connectionTimeoutInMilliseconds)
    {
        if (!isAsynchronousEngineStarted()) {
            Serial.println("[ClimateDataUploader] Sensor registration or asynchronous engine startup failed.");
            return false;
        }
        if (authenticationEndpointUrl == nullptr || strncmp(authenticationEndpointUrl, "https://", 8) != 0 ||
            telemetryEndpointUrl == nullptr || strncmp(telemetryEndpointUrl, "https://", 8) != 0) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " HTTPS API endpoints are required.").c_str());
            return false;
        }
        replayEndpointConfigured.store(false, std::memory_order_relaxed);
        // Set firmware version for fleet management in telemetry
        Device::setFirmwareVersion("CLD-100 FW 1.1.0");

        // Initialize TelemetryBuffer for offline persistence
        if (!TelemetryBuffer::begin()) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Failed to initialize TelemetryBuffer").c_str());
            return false;
        }
        TelemetryBuffer::onEviction([]() {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " WARNING: Oldest buffered packet evicted due to capacity.").c_str());
        });

        // Replay any packets buffered from a previous session
        if (TelemetryBuffer::hasBufferedPackets()) {
            int bufferedCount = TelemetryBuffer::getBufferedPacketCount();
            Serial.printf("%s Found %d buffered packets from previous session.\n", CLIMATE_DATA_UPLOADER_LOG_PREFIX, bufferedCount);
        }

        // Connect to Wi-Fi with timeout
        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Connecting to Wi-Fi...").c_str());
        if (!transport.waitForConnection(connectionTimeoutInMilliseconds)) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Wi-Fi connection timed out").c_str());
            return false;
        }
        wifiTransport = &transport;

        Serial.printf("%s Connected! IP: %s, RSSI: %ld dBm\n",
                      CLIMATE_DATA_UPLOADER_LOG_PREFIX,
                      transport.getLocalIpAddress().toString().c_str(),
                      transport.getSignalStrengthInDbm());

        // Configure gateway client for authentication
        gatewayClient.setServiceEndpointUrl(authenticationEndpointUrl);
        gatewayClient.setHttpMethod(HttpGatewayClient::HttpMethod::Get);

        // Acquire Bearer token
        if (!acquireBearerToken()) {
            Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Authentication failed, aborting").c_str());
            // Reset gateway client to clean state after failed authentication
            gatewayClient.setServiceEndpointUrl(nullptr);
            gatewayClient.setAuthorizationHeader(nullptr);
            return false;
        }

        // Switch to telemetry endpoint with POST method
        gatewayClient.setServiceEndpointUrl(telemetryEndpointUrl);
        gatewayClient.setHttpMethod(HttpGatewayClient::HttpMethod::Post);
        replayEndpointConfigured.store(true, std::memory_order_release);

        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " HTTPS telemetry online with Bearer token authentication.").c_str());
        return true;
    }
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static WiFiConnectivityDriver* transportDriver = nullptr;
static HttpGatewayClient* gatewayClient = nullptr;
static ClimateDataUploader* climateUploaderApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    if (WIRELESS_SSID[0] == '\0' ||
        strstr(API_CA_CERTIFICATE, "BEGIN CERTIFICATE") == nullptr ||
        strncmp(AUTHENTICATION_ENDPOINT_URL, "https://", 8) != 0 ||
        strncmp(TELEMETRY_ENDPOINT_URL, "https://", 8) != 0) {
        Serial.println("[ClimateDataUploader] Configure Wi-Fi, trusted CA, and HTTPS endpoints in local secrets.h.");
        return;
    }

    transportDriver = new WiFiConnectivityDriver(WIRELESS_SSID, WIRELESS_PASSWORD);
    if (!transportDriver->configureSecureSocket(API_CA_CERTIFICATE)) {
        Serial.println("[ClimateDataUploader] Could not configure the certificate-validating TLS socket.");
        return;
    }
    const SecureNetworkSocket* secureNetworkSocket = transportDriver->getSecureNetworkSocket();
    if (secureNetworkSocket == nullptr) {
        Serial.println("[ClimateDataUploader] TLS socket configuration did not produce a secure transport handle.");
        return;
    }

    gatewayClient = new HttpGatewayClient(*transportDriver, *secureNetworkSocket, AUTHENTICATION_ENDPOINT_URL,
                                           HttpGatewayClient::HttpMethod::Get);

    climateUploaderApplication = new ClimateDataUploader(
        CLIMATE_ONE_WIRE_BUS_PIN,
        *gatewayClient,
        TELEMETRY_POLLING_INTERVAL_IN_MILLISECONDS,
        HARDWARE_TIMER_CHANNEL_INDEX
    );

    if (!climateUploaderApplication->start(*transportDriver, AUTHENTICATION_ENDPOINT_URL,
                                         TELEMETRY_ENDPOINT_URL,
                                         CONNECTION_TIMEOUT_IN_MILLISECONDS)) {
        Serial.println((String(CLIMATE_DATA_UPLOADER_LOG_PREFIX) + " Device startup failed.").c_str());
        return;
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and telemetry publishing.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
