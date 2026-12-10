/**
 * @file RemoteLedController.ino
 * @brief MQTT-connected RGB smart lamp that changes color based on cloud commands.
 *
 * This example demonstrates a grounded real-world device: a smart lamp or indicator light
 * that receives color change commands from a home automation server (e.g., Home Assistant)
 * via MQTT. The cloud publishes a command to a subscribe topic, the device receives it
 * via MQTT subscribe callback, marshals it across tasks using enqueueCommand(), and
 * changes the RGB LED color accordingly.
 *
 * This is the primary example for the cloud-to-device command flow, which is the core
 * CQRS (Command Query Responsibility Segregation) pattern in the framework.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `enqueueCommand()` for cross-task command marshaling (network → sampler task)
 * - `MqttGatewayClient` with MQTT subscribe for cloud-to-device commands
 * - `RgbLed` actuator with PWM color control and predefined colors
 * - `setColor()` and `SET_COLOR_COMMAND` for buffered color changes
 * - `ADJUST_BRIGHTNESS_COMMAND` with payload for parameterized brightness adjustment
 * - `Command` value object with optional `int32_t payload` member
 * - `Command` handling via `handle(Command)` override
 * - `getStatistics()` for send success/failure tracking via `GatewayStatistics`
 * - Cross-task communication from network task to sampler task
 * - Loop-less, event-driven asynchronous execution via `initializeAsynchronousEngine()`
 *
 * @par MQTT Payload format:
 * Commands are sent as JSON: `{"commandId": 400, "payload": 128}`
 * The payload field is optional and defaults to 0 when omitted.
 *
 * @par Command identifiers used by this example:
 * - 400: Set LED to RED color
 * - 401: Set LED to GREEN color
 * - 402: Set LED to BLUE color
 * - 403: Set LED to ORANGE color
 * - 404: Set LED to WHITE color
 * - 304: Adjust LED brightness (payload 0-255 scales active color)
 * - 300: Turn LED ON with last applied color
 * - 301: Turn LED OFF
 *
 * @date 2026-11-12
 * @version 1.0
 */

/** @name Cloud-to-Device Command Identifiers */
//@{
static constexpr int SET_COLOR_RED_COMMAND_IDENTIFIER = 400;
static constexpr int SET_COLOR_GREEN_COMMAND_IDENTIFIER = 401;
static constexpr int SET_COLOR_BLUE_COMMAND_IDENTIFIER = 402;
static constexpr int SET_COLOR_ORANGE_COMMAND_IDENTIFIER = 403;
static constexpr int SET_COLOR_WHITE_COMMAND_IDENTIFIER = 404;
//@} // Cloud-to-Device Command Identifiers

/** @brief Sampler event queue length for remote LED control. */
static const int SAMPLER_QUEUE_LENGTH = 10;

#include <Arduino.h>
#include <cstdio>
#include "ModestIoT.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all RemoteLedController serial output. */
static const char* REMOTE_LED_CONTROLLER_LOG_PREFIX = "[RemoteLedController]";
//@} // Serial Output Configuration

/** @name MQTT Test Configuration */
//@{
static constexpr size_t MQTT_TOPIC_BUFFER_SIZE = 128;
static constexpr size_t MQTT_DEVICE_IDENTIFIER_BUFFER_SIZE = 64;
static constexpr char MQTT_TOPIC_PREFIX[] = "modest-iot/remote-led-controller/";

static char MQTT_PUBLISH_TOPIC[MQTT_TOPIC_BUFFER_SIZE]{};
static char MQTT_SUBSCRIBE_TOPIC[MQTT_TOPIC_BUFFER_SIZE]{};
static char MQTT_DEVICE_ID[MQTT_DEVICE_IDENTIFIER_BUFFER_SIZE]{};

static bool isValidMqttTestRunIdentifier(const char* runIdentifier) {
    if (runIdentifier == nullptr || runIdentifier[0] == '\0') {
        return false;
    }

    for (const char* character = runIdentifier; *character != '\0'; ++character) {
        const bool isLowercaseLetter = *character >= 'a' && *character <= 'z';
        const bool isUppercaseLetter = *character >= 'A' && *character <= 'Z';
        const bool isDigit = *character >= '0' && *character <= '9';
        if (!isLowercaseLetter && !isUppercaseLetter && !isDigit && *character != '-' && *character != '_') {
            return false;
        }
    }

    return true;
}

static bool configureMqttTestIdentity() {
    if (!isValidMqttTestRunIdentifier(ExampleSecrets::MQTT_TEST_RUN_IDENTIFIER)) {
        return false;
    }

    const int publishTopicLength = std::snprintf(MQTT_PUBLISH_TOPIC, sizeof(MQTT_PUBLISH_TOPIC),
                                                  "%s%s/telemetry", MQTT_TOPIC_PREFIX,
                                                  ExampleSecrets::MQTT_TEST_RUN_IDENTIFIER);
    const int subscribeTopicLength = std::snprintf(MQTT_SUBSCRIBE_TOPIC, sizeof(MQTT_SUBSCRIBE_TOPIC),
                                                   "%s%s/commands", MQTT_TOPIC_PREFIX,
                                                   ExampleSecrets::MQTT_TEST_RUN_IDENTIFIER);
    const int deviceIdentifierLength = std::snprintf(MQTT_DEVICE_ID, sizeof(MQTT_DEVICE_ID),
                                                      "remote-led-controller-%s",
                                                      ExampleSecrets::MQTT_TEST_RUN_IDENTIFIER);

    return publishTopicLength > 0 && static_cast<size_t>(publishTopicLength) < sizeof(MQTT_PUBLISH_TOPIC) &&
           subscribeTopicLength > 0 && static_cast<size_t>(subscribeTopicLength) < sizeof(MQTT_SUBSCRIBE_TOPIC) &&
           deviceIdentifierLength > 0 && static_cast<size_t>(deviceIdentifierLength) < sizeof(MQTT_DEVICE_ID);
}
//@} // MQTT Test Configuration

/** @name Application Mediator Implementation */
//@{

/**
 * @brief MQTT-connected RGB smart lamp device.
 *
 * This class extends the `Device` base class to manage an RGB LED actuator and an MQTT
 * gateway client. Commands received from the cloud via MQTT subscribe are marshaled
 * across tasks using enqueueCommand() and processed in the sampler task context.
 */
class RemoteLedController : public Device {
private:
    RgbLed smartLamp;
    mutable bool commandSubscriptionReadyReported = false;

    void logRgbOutputState() const {
        const bool ledIsActive = smartLamp.isActive();
        const unsigned int redOutput = ledIsActive ? smartLamp.getRedIntensity() : 0;
        const unsigned int greenOutput = ledIsActive ? smartLamp.getGreenIntensity() : 0;
        const unsigned int blueOutput = ledIsActive ? smartLamp.getBlueIntensity() : 0;

        Serial.printf("%s RGB_OUTPUT active=%s red=%u green=%u blue=%u\n",
                      REMOTE_LED_CONTROLLER_LOG_PREFIX,
                      ledIsActive ? "ON" : "OFF",
                      redOutput,
                      greenOutput,
                      blueOutput);
    }

protected:
    void processQueuedTelemetryData(const TelemetryPackage* rawQueueItemPayload) const override {
        // This device does not send telemetry; it only receives commands.
        (void)rawQueueItemPayload;
    }

    void maintainNetworkServices() const override {
        GatewayClient* gateway = getTelemetryGateway();
        if (gateway != nullptr) {
            gateway->service();
            auto* mqttGateway = static_cast<MqttGatewayClient*>(gateway);
            if (!commandSubscriptionReadyReported && mqttGateway->isCommandSubscriptionReady()) {
                Serial.printf("%s MQTT_COMMAND_SUBSCRIPTION_READY topic=%s\n",
                              REMOTE_LED_CONTROLLER_LOG_PREFIX, MQTT_SUBSCRIBE_TOPIC);
                commandSubscriptionReadyReported = true;
            }
        }
    }

public:
    /**
     * @brief Constructs a new RemoteLedController application instance.
     *
     * @param redPin PWM GPIO pin for the red channel.
     * @param greenPin PWM GPIO pin for the green channel.
     * @param bluePin PWM GPIO pin for the blue channel.
     * @param samplingIntervalInMilliseconds Base sampling interval (ms).
     * @param timerGroupIndex Hardware timer group index (0-3).
     */
    RemoteLedController(int redPin, int greenPin, int bluePin,
                        unsigned long samplingIntervalInMilliseconds,
                        uint8_t timerGroupIndex = 0)
        : Device(samplingIntervalInMilliseconds, timerGroupIndex),
          smartLamp(redPin, greenPin, bluePin, false, this)
    {}

    ~RemoteLedController() override {
        stopAsynchronousEngine();
    }

    /**
     * @brief Handles events dispatched by the framework.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        // This device does not use sensors; events are not expected.
        (void)event;
    }

    /**
     * @brief Handles commands received from the cloud via MQTT subscribe.
     *
     * Commands arrive from the network task via enqueueCommand() and are processed
     * here in the sampler task context. Each command identifier maps to a specific
     * color or action for the RGB LED.
     *
     * @param command The command to execute.
     * @runs_on{sampler}
     */
    void handle(Command command) override {
        switch (command.identifier) {
            case SET_COLOR_RED_COMMAND_IDENTIFIER:
                smartLamp.setColor(RgbLed::RED);
                smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED set to RED").c_str());
                logRgbOutputState();
                break;

            case SET_COLOR_GREEN_COMMAND_IDENTIFIER:
                smartLamp.setColor(RgbLed::GREEN);
                smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED set to GREEN").c_str());
                logRgbOutputState();
                break;

            case SET_COLOR_BLUE_COMMAND_IDENTIFIER:
                smartLamp.setColor(RgbLed::BLUE);
                smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED set to BLUE").c_str());
                logRgbOutputState();
                break;

            case SET_COLOR_ORANGE_COMMAND_IDENTIFIER:
                smartLamp.setColor(RgbLed::ORANGE);
                smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED set to ORANGE").c_str());
                logRgbOutputState();
                break;

            case SET_COLOR_WHITE_COMMAND_IDENTIFIER:
                smartLamp.setColor(RgbLed::WHITE);
                smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED set to WHITE").c_str());
                logRgbOutputState();
                break;

            case RgbLed::TURN_ON_COMMAND_IDENTIFIER:
                smartLamp.handle(RgbLed::TURN_ON_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED turned ON").c_str());
                logRgbOutputState();
                break;

            case RgbLed::TURN_OFF_COMMAND_IDENTIFIER:
                smartLamp.handle(RgbLed::TURN_OFF_COMMAND);
                Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Cloud command -> LED turned OFF").c_str());
                logRgbOutputState();
                break;

            case RgbLed::ADJUST_BRIGHTNESS_COMMAND_IDENTIFIER:
                smartLamp.handle(Command{RgbLed::ADJUST_BRIGHTNESS_COMMAND_IDENTIFIER, command.payload});
                Serial.printf("%s Cloud command -> LED brightness adjusted to %ld\n", REMOTE_LED_CONTROLLER_LOG_PREFIX, command.payload);
                logRgbOutputState();
                break;

            default:
                Serial.printf("%s Unknown cloud command: %d\n", REMOTE_LED_CONTROLLER_LOG_PREFIX, command.identifier);
                break;
        }
    }

    /**
     * @brief Prepares WiFi connection and sets initial LED state.
     *
     * @param transport The WiFi connectivity driver for network access.
     * @param connectionTimeoutMs Maximum time to wait for WiFi connection.
     * @return True if all initialization steps succeeded.
     */
    bool start(WiFiConnectivityDriver& transport,
               unsigned long connectionTimeoutMs)
    {
        Device::setFirmwareVersion("RLC-404 FW 1.0.0");
        // Connect to WiFi with timeout
        Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Connecting to WiFi...").c_str());
        if (!transport.waitForConnection(connectionTimeoutMs)) {
            transport.disconnect();
            Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " WiFi connection timed out").c_str());
            return false;
        }

        Serial.printf("%s Connected! IP: %s, RSSI: %ld dBm\n",
                      REMOTE_LED_CONTROLLER_LOG_PREFIX,
                      transport.getLocalIpAddress().toString().c_str(),
                      transport.getSignalStrengthInDbm());

        // Set initial color to orange
        smartLamp.setColor(RgbLed::ORANGE);
        smartLamp.handle(RgbLed::SET_COLOR_COMMAND);
        logRgbOutputState();

        if (!initializeAsynchronousEngine(SAMPLER_QUEUE_LENGTH)) {
            smartLamp.handle(RgbLed::TURN_OFF_COMMAND);
            transport.disconnect();
            Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Asynchronous engine initialization failed").c_str());
            return false;
        }

        Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Remote LED controller online. Awaiting cloud commands.").c_str());
        return true;
    }
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static const int RGB_LED_RED_PIN = 25;
static const int RGB_LED_GREEN_PIN = 26;
static const int RGB_LED_BLUE_PIN = 27;

static const char* WIRELESS_SSID = ExampleSecrets::WIFI_SSID;
static const char* WIRELESS_PASSWORD = ExampleSecrets::WIFI_PASSWORD;

static const char* MQTT_BROKER_ADDRESS = ExampleSecrets::MQTT_BROKER_ADDRESS;
/** @brief Plaintext demo MQTT port; restrict this example to an isolated trusted network. */
static const uint16_t MQTT_BROKER_PORT = ExampleSecrets::MQTT_BROKER_PORT;

static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 1000;
static const unsigned long CONNECTION_TIMEOUT_IN_MILLISECONDS = 15000;
static const uint8_t HARDWARE_TIMER_CHANNEL_INDEX = 0;

static WiFiConnectivityDriver* transportDriver = nullptr;
static RemoteLedController* remoteLedApplication = nullptr;
static MqttGatewayClient* gatewayClient = nullptr;

/** @brief Releases resources acquired by a failed top-level startup attempt. */
static void releaseStartupResources() {
    delete remoteLedApplication;
    remoteLedApplication = nullptr;
    delete gatewayClient;
    gatewayClient = nullptr;
    delete transportDriver;
    transportDriver = nullptr;
}

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    if (WIRELESS_SSID[0] == '\0') {
        Serial.println("[RemoteLedController] Configure Wi-Fi SSID in local secrets.h; do not commit it.");
        return;
    }

    if (MQTT_BROKER_ADDRESS[0] == '\0' || MQTT_BROKER_PORT == 0 || !configureMqttTestIdentity()) {
        Serial.println("[RemoteLedController] Configure a dedicated test broker and unique MQTT test run identifier in local secrets.h.");
        return;
    }

    transportDriver = new WiFiConnectivityDriver(WIRELESS_SSID, WIRELESS_PASSWORD);

    remoteLedApplication = new RemoteLedController(
        RGB_LED_RED_PIN,
        RGB_LED_GREEN_PIN,
        RGB_LED_BLUE_PIN,
        SAMPLING_INTERVAL_IN_MILLISECONDS,
        HARDWARE_TIMER_CHANNEL_INDEX
    );

    // Construct MqttGatewayClient with subscribe topic and target device for cloud-to-device commands
    gatewayClient = new MqttGatewayClient(*transportDriver, transportDriver->getNetworkSocket(),
                                          MQTT_BROKER_ADDRESS, MQTT_BROKER_PORT,
                                         MQTT_PUBLISH_TOPIC, MQTT_SUBSCRIBE_TOPIC,
                                         remoteLedApplication, MQTT_DEVICE_ID);

    remoteLedApplication->setTelemetryGateway(gatewayClient);

    if (!remoteLedApplication->start(*transportDriver, CONNECTION_TIMEOUT_IN_MILLISECONDS)) {
        Serial.println((String(REMOTE_LED_CONTROLLER_LOG_PREFIX) + " Device startup failed.").c_str());
        releaseStartupResources();
        return;
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, MQTT communication, and command processing.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
//@} // Top-Level Declarative Canvas
