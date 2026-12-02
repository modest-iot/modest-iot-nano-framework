/**
 * @file MqttTlsDevice.ino
 * @brief Secure environmental monitor that transmits telemetry over encrypted MQTT (TLS).
 *
 * @details This example demonstrates MQTT over TLS using the secure socket managed by
 *          `WiFiConnectivityDriver`. The device monitors temperature,
 *          humidity, and pressure via a BME280 sensor and publishes encrypted telemetry to an MQTT
 *          broker supporting TLS (e.g., port 8883).
 *
 * Modest IoT Nano Framework aspects illustrated:
 * - `MqttGatewayClient` with the driver's generic network socket for TLS-encrypted MQTT
 * - `WiFiConnectivityDriver::configureSecureSocket()` for certificate-validated TLS
 * - `PthSensor` (BME280) for environmental telemetry
 * - `TelemetryPackage` serialization and queue-based publishing
 * - `Device` mediator pattern with async engine and per-slot scheduler
 * - Empty `loop()` — all execution is event-driven and async
 *
 * @note The example requires a CA certificate so the broker's identity is verified.
 *
 * @date 2026-11-12
 * @version 1.0
 */

#include <Arduino.h>
#include <cstring>
#include <memory>
#include "ModestIoT.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
namespace ExampleSecrets {
static const char WIFI_SSID[] = "";
static const char WIFI_PASSWORD[] = "";
static const char MQTT_BROKER_CA_CERTIFICATE[] = "";
}
#endif

/** @brief Sampler event queue length for MQTT TLS telemetry. */
static const int MQTT_TLS_SAMPLER_QUEUE_LENGTH = 10;
/** @brief Shared I2C bus configuration: board-default pins, 100 kHz, and 50 ms per transfer. */
static const I2cBusConfiguration MQTT_TLS_I2C_CONFIGURATION{-1, -1, 100000};

/** @name Telemetry JSON Keys */
//@{
/** @brief JSON key for temperature in Celsius. */
#define JSON_KEY_TEMPERATURE_CELSIUS "temperatureCelsius"
/** @brief JSON key for humidity in percentage. */
#define JSON_KEY_HUMIDITY_PERCENTAGE "humidityPercentage"
/** @brief JSON key for pressure in hectopascals. */
#define JSON_KEY_PRESSURE_HECTOPASCALS "pressureHectopascals"
//@} // Telemetry JSON Keys

/** @name Concrete Application Data Schema Specification */
//@{

class EnvironmentalTelemetryPackage : public TelemetryPackage {
    private:
    float temperatureInCelsius;
    float humidityInPercentage;
    float pressureInHectopascals;

    public:
    EnvironmentalTelemetryPackage(float temperature, float humidity, float pressure)
        : temperatureInCelsius(temperature),
          humidityInPercentage(humidity),
          pressureInHectopascals(pressure) {}

    ~EnvironmentalTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(JSON_KEY_TEMPERATURE_CELSIUS, this->temperatureInCelsius);
        writer.field(JSON_KEY_HUMIDITY_PERCENTAGE, this->humidityInPercentage);
        writer.field(JSON_KEY_PRESSURE_HECTOPASCALS, this->pressureInHectopascals);
    }
};
//@} // Concrete Application Data Schema Specification

/** @name Application Mediator Implementation */
//@{

class MqttTlsDevice : public Device {
    private:
    ArduinoI2cBus i2cBus;
    PthSensor environmentalSensor;
    MqttGatewayClient& gatewayClient;

    void packageAndQueueTelemetrySnapshot() {
        auto packet = std::make_unique<EnvironmentalTelemetryPackage>(
            environmentalSensor.getTemperatureInCelsius(),
            environmentalSensor.getHumidityInPercentage(),
            environmentalSensor.getPressureInHectopascals()
        );
        enqueueTelemetryPayload(std::move(packet));
    }

    protected:
    void processQueuedTelemetryData(const TelemetryPackage* rawQueueItemPayload) const override {
        if (rawQueueItemPayload != nullptr) {
            gatewayClient.sendTelemetryRecord(*rawQueueItemPayload);
        }
    }

    void maintainNetworkServices() const override {
        gatewayClient.service();
    }

    public:
    MqttTlsDevice(int sensorPin, MqttGatewayClient& client,
                  unsigned long samplingIntervalInMilliseconds, uint8_t timerGroupIndex = 0)
        : Device(samplingIntervalInMilliseconds, timerGroupIndex),
          i2cBus(),
          environmentalSensor(i2cBus, sensorPin, PthSensor::DEFAULT_I2C_ADDRESS, this),
          gatewayClient(client)
    {}

    bool start() {
        const I2cStatus busStatus = i2cBus.start(MQTT_TLS_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[MqttTlsDevice] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!environmentalSensor.start()) {
            Serial.printf("[MqttTlsDevice] BME280 startup failed (status %u).\n",
                          static_cast<unsigned int>(environmentalSensor.getLastI2cResult().status));
            return false;
        }

        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        appendSensorToScheduler(&environmentalSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);

        return initializeAsynchronousEngine(MQTT_TLS_SAMPLER_QUEUE_LENGTH);
    }

    ~MqttTlsDevice() override {
        stopAsynchronousEngine();
    }

    /**
     * @brief Queues a telemetry snapshot after a sensor sample is reported.
     * @param event Event emitted by the sensor adapter.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            packageAndQueueTelemetrySnapshot();
        }
    }

    void handle(Command command) override {}
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static const int ENVIRONMENTAL_SENSOR_I2C_PIN = 21;

static const char* WIRELESS_SSID              = ExampleSecrets::WIFI_SSID;
static const char* WIRELESS_PASSWORD          = ExampleSecrets::WIFI_PASSWORD;

/** @brief MQTT broker address supporting TLS (e.g., test.mosquitto.org). */
static const char* MQTT_BROKER_IP             = "test.mosquitto.org";
static const char* MQTT_BROKER_CA_CERTIFICATE = ExampleSecrets::MQTT_BROKER_CA_CERTIFICATE;

/** @brief Standard MQTT over TLS port. */
static const uint16_t MQTT_TLS_PORT           = 8883;

static const char* MQTT_PUBLISH_TOPIC         = "nodes/environmental/tls-telemetry";

static const unsigned long TELEMETRY_POLLING_INTERVAL_IN_MILLISECONDS = 30000;
static const uint8_t HARDWARE_TIMER_CHANNEL_INDEX = 0;

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all MqttTlsDevice serial output. */
static const char* MQTT_TLS_DEVICE_LOG_PREFIX = "[MqttTlsDevice]";
//@} // Serial Output Configuration

static WiFiConnectivityDriver* transportDriver = nullptr;
static MqttGatewayClient* gatewayClient        = nullptr;
static MqttTlsDevice* tlsApplication           = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("MTL-900 FW 1.0.0");

    if (WIRELESS_SSID[0] == '\0' || WIRELESS_PASSWORD[0] == '\0' ||
        strstr(MQTT_BROKER_CA_CERTIFICATE, "BEGIN CERTIFICATE") == nullptr) {
        Serial.println("[MqttTlsDevice] Configure Wi-Fi credentials and the broker CA in local secrets.h.");
        return;
    }

    transportDriver = new WiFiConnectivityDriver(WIRELESS_SSID, WIRELESS_PASSWORD);
    if (!transportDriver->configureSecureSocket(MQTT_BROKER_CA_CERTIFICATE) ||
        transportDriver->getSecureNetworkSocket() == nullptr) {
        Serial.println("[MqttTlsDevice] Could not configure the certificate-validating TLS socket.");
        return;
    }

    /**
     * @brief Construct MqttGatewayClient with the TLS-encrypted socket.
     *
     * The broker port is 8883 (MQTT over TLS) instead of 1883 (plain MQTT).
     * All other parameters are identical to plain MQTT configuration.
     */
    gatewayClient = new MqttGatewayClient(
        *transportDriver,
        transportDriver->getNetworkSocket(),
        MQTT_BROKER_IP,
        MQTT_TLS_PORT,
        MQTT_PUBLISH_TOPIC,
        "MqttTlsDevice_01"
    );

    tlsApplication = new MqttTlsDevice(
        ENVIRONMENTAL_SENSOR_I2C_PIN,
        *gatewayClient,
        TELEMETRY_POLLING_INTERVAL_IN_MILLISECONDS,
        HARDWARE_TIMER_CHANNEL_INDEX
    );

    if (tlsApplication->start()) {
        Serial.println((String(MQTT_TLS_DEVICE_LOG_PREFIX) + " TLS-encrypted MQTT environmental monitor online.").c_str());
    } else {
        Serial.println("[MqttTlsDevice] Startup failed; telemetry sampling was not started.");
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and MQTT TLS communication asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
