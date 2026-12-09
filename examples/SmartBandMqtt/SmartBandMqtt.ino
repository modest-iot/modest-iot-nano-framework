/**
 * @file SmartBandMqtt.ino
 * @brief Wearable fitness band that monitors heart rate and ambient climate, publishing via MQTT.
 *
 * Combines a PulseSensor for heart rate, a DHT22 for temperature/humidity, and a Button
 * for user interaction. Valid readings can be packaged into a TelemetryPackage and published
 * over MQTT when Wi-Fi credentials and a broker configuration are provided.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine and MQTT gateway integration
 * - `PulseSensor` (analog), `DhtSensor` (digital), `Button` (interrupt-driven) sensors
 * - `TelemetryPackage` subclass with custom `serialize()` for JSON schema
 * - `MqttGatewayClient` for cloud telemetry publishing
 * - `WiFiConnectivityDriver` for WiFi link management
 * - Cross-task event routing via `on(Event)` handler
 * - `@runs_on{sampler}` threading context documentation
 * @date 2026-06-12
 * @version 1.0
 */

#include <Arduino.h>
#include <memory>
#include "ModestIoT.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif

/** @name Telemetry JSON Keys */
//@{
/** @brief JSON key for heart rate in beats per minute. */
#define JSON_KEY_HEART_BEATS_PER_MINUTE "heartBeatsPerMinute"
/** @brief JSON key for skin temperature in Celsius. */
#define JSON_KEY_SKIN_TEMPERATURE_IN_CELSIUS "skinTemperatureInCelsius"
/** @brief JSON key for relative humidity in percentage. */
#define JSON_KEY_RELATIVE_HUMIDITY_PERCENTAGE "relativeHumidityPercentage"
//@} // Telemetry JSON Keys

/** @name Concrete Application Data Schema Specification */
//@{

class SmartBandTelemetryPackage : public TelemetryPackage {
public:
    /** @brief Schema version for this telemetry format. */
    static constexpr const char* SCHEMA_VERSION = "1.0";

    private:
    int32_t heartBeatsPerMinute;
    float skinTemperatureInCelsius;
    float relativeHumidityInPercentage;

    public:
    SmartBandTelemetryPackage(int heartRate, float temperature, float humidity)
        : heartBeatsPerMinute(heartRate),
        skinTemperatureInCelsius(temperature),
        relativeHumidityInPercentage(humidity)
    {
        schemaVersionValue = SCHEMA_VERSION;
    }

    ~SmartBandTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(JSON_KEY_HEART_BEATS_PER_MINUTE, this->heartBeatsPerMinute);
        writer.field(JSON_KEY_SKIN_TEMPERATURE_IN_CELSIUS, this->skinTemperatureInCelsius);
        writer.field(JSON_KEY_RELATIVE_HUMIDITY_PERCENTAGE, this->relativeHumidityInPercentage);
    }
};
//@} // Concrete Application Data Schema Specification

/** @name Application Mediator Implementation */
//@{

static constexpr uint8_t ASYNC_ENGINE_QUEUE_DEPTH = 10;

class SmartBandDevice : public Device {
    private:
    PulseSensor heartRateSensor;
    DhtSensor ambientClimateSensor;
    Button userActionButton;
    MqttGatewayClient* gatewayClient;

    void packageAndQueueTelemetrySnapshot() {
        if (gatewayClient == nullptr || heartRateSensor.getBeatsPerMinute() <= 0 ||
            !ambientClimateSensor.hasValidReading()) {
            return;
        }

        auto packet = std::make_unique<SmartBandTelemetryPackage>(
            heartRateSensor.getBeatsPerMinute(),
            ambientClimateSensor.getTemperatureInCelsius(),
            ambientClimateSensor.getRelativeHumidityInPercentage()
        );
        enqueueTelemetryPayload(std::move(packet));
    }

    void logHeartRateReading() const {
        Serial.printf("[SmartBand Sensor] Heart rate updated: %d BPM (ADC %d).\n",
                      heartRateSensor.getBeatsPerMinute(), heartRateSensor.getRawSignalValue());
    }

    void logClimateReading() const {
        Serial.printf("[SmartBand Sensor] Climate updated: %.1f C, %.1f%% humidity.\n",
                      ambientClimateSensor.getTemperatureInCelsius(),
                      ambientClimateSensor.getRelativeHumidityInPercentage());
    }

    void handleSensorDataEvent(const Event& event) {
        if (event.sourceId == heartRateSensor.getPin()) {
            logHeartRateReading();
        } else if (event.sourceId == ambientClimateSensor.getPin()) {
            logClimateReading();
        }

        packageAndQueueTelemetrySnapshot();
    }

    void handleButtonPressedEvent() const {
        Serial.println("[SmartBand UI] Action button click registered safely out of ISR!");
    }

    protected:
    void processQueuedTelemetryData(const TelemetryPackage* rawQueueItemPayload) const override {
        if (rawQueueItemPayload != nullptr && gatewayClient != nullptr) {
            gatewayClient->sendTelemetryRecord(*rawQueueItemPayload);
        }
    }

    void maintainNetworkServices() const override {
        if (gatewayClient != nullptr) {
            gatewayClient->service();
        }
    }

    public:
    SmartBandDevice(int pulsePin, int climatePin, int buttonPin, MqttGatewayClient* client,
    unsigned long samplingIntervalInMilliseconds, uint8_t timerGroupIndex = 0)
    : Device(samplingIntervalInMilliseconds, timerGroupIndex),
    heartRateSensor(pulsePin, nullptr),
    ambientClimateSensor(climatePin, DhtSensor::SENSOR_MODEL_DHT22, nullptr),
    userActionButton(buttonPin, 50, nullptr),
    gatewayClient(client)
    {
        heartRateSensor.setHandler(this);
        ambientClimateSensor.setHandler(this);
        userActionButton.setHandler(this);
    }

    bool start() {
        // Register each input before engine startup so failures cannot leave a partial device.
        const bool pulseSensorRegistered = appendSensorToScheduler(
            &heartRateSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        const bool climateSensorRegistered = appendSensorToScheduler(
            &ambientClimateSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        const bool buttonRegistered = appendSensorToTriggeringScheduler(
            &userActionButton, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, FALLING);

        if (!pulseSensorRegistered || !climateSensorRegistered || !buttonRegistered) {
            rollbackSensorRegistrations();
            Serial.println("[SmartBand] Sensor scheduler registration failed.");
            return false;
        }

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            rollbackSensorRegistrations();
            Serial.println("[SmartBand] Asynchronous engine startup failed.");
            return false;
        }

        return true;
    }

    ~SmartBandDevice() override {
        stopAsynchronousEngine();
    }

    /**
     * @brief Handles sensor data-ready and button press events.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            handleSensorDataEvent(event);
        } else if (event.identifier == Button::BUTTON_PRESSED_EVENT_IDENTIFIER) {
            handleButtonPressedEvent();
        }
    }

    /**
     * @brief Handles commands (unused in this example).
     * @param command The incoming command.
     * @runs_on{sampler}
     */
    void handle(Command command) override {}
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static const int BIOLOGICAL_PULSE_ANALOG_PIN = 34;
static const int CLIMATE_ONE_WIRE_BUS_PIN    = 4;
static const int USER_INTERFACE_BUTTON_PIN   = 14;

static const char* WIRELESS_SSID             = ExampleSecrets::WIFI_SSID;
static const char* WIRELESS_PASSWORD         = ExampleSecrets::WIFI_PASSWORD;
static const char* MQTT_BROKER_IP            = "192.168.1.200";
/** @brief Plaintext demo MQTT port; restrict this example to an isolated trusted network. */
static const uint16_t MQTT_BROKER_PORT       = 1883;
static const char* MQTT_PUBLISH_TOPIC        = "nodes/smartband/vitals";

static const unsigned long PULSE_SENSOR_SAMPLING_INTERVAL_IN_MILLISECONDS = 20;
static const uint8_t HARDWARE_TIMER_CHANNEL_INDEX = 0;

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

static WiFiConnectivityDriver* transportDriver = nullptr;
static MqttGatewayClient* gatewayClient        = nullptr;
static SmartBandDevice* smartBandApplication   = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("SBM-606 FW 1.0.0");

    const bool mqttCredentialsConfigured = WIRELESS_SSID[0] != '\0' && WIRELESS_PASSWORD[0] != '\0';
    if (mqttCredentialsConfigured) {
        transportDriver = new WiFiConnectivityDriver(WIRELESS_SSID, WIRELESS_PASSWORD);
        gatewayClient = new MqttGatewayClient(
            *transportDriver,
            transportDriver->getNetworkSocket(),
            MQTT_BROKER_IP,
            MQTT_BROKER_PORT,
            MQTT_PUBLISH_TOPIC,
            "SmartBand_Wrist_01"
        );
    } else {
        Serial.println("[SmartBand] Wi-Fi credentials are empty; running local sensors without MQTT.");
    }

    smartBandApplication = new SmartBandDevice(
        BIOLOGICAL_PULSE_ANALOG_PIN,
        CLIMATE_ONE_WIRE_BUS_PIN,
        USER_INTERFACE_BUTTON_PIN,
        gatewayClient,
        PULSE_SENSOR_SAMPLING_INTERVAL_IN_MILLISECONDS,
        HARDWARE_TIMER_CHANNEL_INDEX
    );

    if (!smartBandApplication->start()) {
        Serial.println("[SmartBand] Startup failed; local sensor processing is inactive.");
        delete smartBandApplication;
        smartBandApplication = nullptr;
        delete gatewayClient;
        gatewayClient = nullptr;
        delete transportDriver;
        transportDriver = nullptr;
        return;
    }

    Serial.println(gatewayClient == nullptr
        ? "[SmartBand] Sensor application ready; MQTT disabled."
        : "[SmartBand] Sensor application ready; MQTT enabled.");
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and MQTT telemetry asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
