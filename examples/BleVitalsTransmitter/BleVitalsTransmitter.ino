/**
 * @file BleVitalsTransmitter.ino
 * @brief Wearable fitness band that sends heart rate and temperature via BLE to a phone app.
 *
 * This example demonstrates a grounded real-world device: a wrist-worn fitness tracker
 * that measures heart rate using a pulse sensor and skin temperature using a DHT22 sensor,
 * then transmits the readings via BLE NUS (Nordic UART Service) to a paired smartphone.
 * The phone receives JSON telemetry lines and displays vitals in real-time.
 * No WiFi is required — the device works anywhere a BLE connection is available.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `BleGatewayClient` for BLE NUS telemetry transmission
 * - `BleConnectivityDriver` for BLE peripheral mode advertising and connection management
 * - `TelemetryPackage` subclass for custom data schema (heart rate, temperature)
 * - `PulseSensor` for heart rate measurement
 * - `DhtSensor` for skin temperature measurement
 * - `getStatistics()` for local BLE send-attempt status via `GatewayStatistics`
 * - Loop-less, event-driven asynchronous execution via `initializeAsynchronousEngine()`
 *
 * @date 2026-11-12
 * @version 1.0
 */

#define JSON_KEY_HEART_BEATS_PER_MINUTE "heartBeatsPerMinute"
#define JSON_KEY_SKIN_TEMPERATURE_IN_CELSIUS "skinTemperatureInCelsius"

/** @brief Sampler event queue length for BLE vitals transmission. */
static const int SAMPLER_QUEUE_LENGTH = 10;

#include <Arduino.h>
#include <memory>
#include "TelemetrySnapshotCadence.h"
#include "ModestIoT.h"

/** @name Concrete Application Data Schema Specification */
//@{

class VitalsTelemetryPackage : public TelemetryPackage {
private:
    int32_t heartBeatsPerMinute;
    float skinTemperatureInCelsius;

public:
    VitalsTelemetryPackage(int bpm, float temp)
        : heartBeatsPerMinute(bpm),
          skinTemperatureInCelsius(temp) {}

    ~VitalsTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(JSON_KEY_HEART_BEATS_PER_MINUTE, heartBeatsPerMinute);
        writer.field(JSON_KEY_SKIN_TEMPERATURE_IN_CELSIUS, skinTemperatureInCelsius);
    }
};
//@} // Concrete Application Data Schema Specification

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @brief Minimum interval between queued telemetry snapshots. */
static constexpr uint32_t TELEMETRY_SNAPSHOT_INTERVAL_IN_MILLISECONDS = 5000;

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all BleVitalsTransmitter serial output. */
static const char* BLE_VITALS_TRANSMITTER_LOG_PREFIX = "[BleVitalsTransmitter]";
//@} // Serial Output Configuration

/** @name Application Mediator Implementation */
//@{

/**
 * @brief Wearable fitness band device that transmits vitals via BLE NUS.
 *
 * This class extends the `Device` base class to manage a pulse sensor for heart rate,
 * a DHT22 sensor for skin temperature, and a BLE gateway client for wireless transmission.
 * All sensor sampling and telemetry processing is handled asynchronously by the framework.
 */
class BleVitalsTransmitter : public Device {
private:
    PulseSensor heartRateSensor;
    DhtSensor skinTempSensor;
    BleGatewayClient& gatewayClient;
    TelemetrySnapshotCadence telemetrySnapshotCadence{
        TELEMETRY_SNAPSHOT_INTERVAL_IN_MILLISECONDS};

    /**
     * @brief Packages the latest sensor readings into a telemetry packet and queues it.
     */
    void packageAndQueueTelemetrySnapshot() {
        const uint32_t currentTimeInMilliseconds = millis();
        if (!telemetrySnapshotCadence.isDue(currentTimeInMilliseconds)) {
            return;
        }

        auto packet = std::make_unique<VitalsTelemetryPackage>(
            heartRateSensor.getBeatsPerMinute(),
            skinTempSensor.getTemperatureInCelsius()
        );
        if (enqueueTelemetryPayload(std::move(packet))) {
            telemetrySnapshotCadence.recordQueuedAt(currentTimeInMilliseconds);
        }
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(
        const TelemetryPackage* rawQueueItemPayload) const override {
        if (rawQueueItemPayload == nullptr) {
            return DeliveryDisposition::PermanentFailure;
        }
        return gatewayClient.sendTelemetryRecordWithDisposition(*rawQueueItemPayload);
    }

    void maintainNetworkServices() const override {
        gatewayClient.service();
    }

public:
    /**
     * @brief Constructs a new BleVitalsTransmitter application instance.
     *
     * @param pulsePin GPIO pin connected to the pulse sensor output.
     * @param tempPin GPIO pin connected to the DHT22 data line.
     * @param client Reference to the BLE gateway client.
     * @param samplingIntervalInMilliseconds Scheduler tick used to sample sensors (ms).
     * @param timerGroupIndex Hardware timer group index (0-3).
     */
    BleVitalsTransmitter(int pulsePin, int tempPin, BleGatewayClient& client,
                         unsigned long samplingIntervalInMilliseconds,
                         uint8_t timerGroupIndex = 0)
        : Device(samplingIntervalInMilliseconds, timerGroupIndex),
          heartRateSensor(pulsePin, this),
          skinTempSensor(tempPin, DhtSensor::SENSOR_MODEL_DHT22, this),
          gatewayClient(client)
    {
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendSensorToScheduler(&heartRateSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) ||
            !appendSensorToScheduler(&skinTempSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            rollbackSensorRegistrations();
            Serial.println("[BleVitalsTransmitter] Failed to register a sensor with the sampler.");
            return;
        }

        if (!initializeAsynchronousEngine(SAMPLER_QUEUE_LENGTH)) {
            return;
        }
    }

    ~BleVitalsTransmitter() override {
        stopAsynchronousEngine();
    }

    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            packageAndQueueTelemetrySnapshot();
        }
    }

    void handle(Command command) override {}

    /**
     * @brief Starts BLE advertising and begins telemetry operations.
     * @return True if BLE initialization succeeded.
     */
    bool start() {
        if (!isAsynchronousEngineStarted()) {
            Serial.println("[BleVitalsTransmitter] Required sensor setup or asynchronous engine startup failed.");
            return false;
        }
        Device::setFirmwareVersion("BVT-100 FW 1.0.0");
        Serial.println((String(BLE_VITALS_TRANSMITTER_LOG_PREFIX) + " Starting BLE advertising...").c_str());
        gatewayClient.service();
        Serial.println((String(BLE_VITALS_TRANSMITTER_LOG_PREFIX) + " BLE vitals transmitter online. Pair with your phone.").c_str());
        return true;
    }

    /**
     * @brief Reports cumulative BLE transmission statistics to Serial.
     */
    void reportStatistics() const {
        const GatewayStatistics stats = gatewayClient.getStatistics();
        Serial.printf("%s BLE stats -> accepted locally (unconfirmed): %lu, failed: %lu\n",
                      BLE_VITALS_TRANSMITTER_LOG_PREFIX,
                      static_cast<unsigned long>(stats.sendsSucceeded),
                      static_cast<unsigned long>(stats.sendsFailed));
    }
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static const int PULSE_SENSOR_PIN = 15;
static const int SKIN_TEMPERATURE_PIN = 4;

static const char* BLE_DEVICE_NAME = "VitalsBand";

/** @brief Pulse waveform sampling tick, matching the documented PulseSensor default. */
static constexpr unsigned long SAMPLER_TICK_INTERVAL_IN_MILLISECONDS = 20;
static const uint8_t HARDWARE_TIMER_CHANNEL_INDEX = 0;

static BleConnectivityDriver* transportDriver = nullptr;
static BleGatewayClient* gatewayClient = nullptr;
static BleVitalsTransmitter* vitalsApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    transportDriver = new BleConnectivityDriver(BLE_DEVICE_NAME);
    gatewayClient = new BleGatewayClient(*transportDriver, BLE_DEVICE_NAME);

    vitalsApplication = new BleVitalsTransmitter(
        PULSE_SENSOR_PIN,
        SKIN_TEMPERATURE_PIN,
        *gatewayClient,
        SAMPLER_TICK_INTERVAL_IN_MILLISECONDS,
        HARDWARE_TIMER_CHANNEL_INDEX
    );

    if (!vitalsApplication->start()) {
        Serial.println((String(BLE_VITALS_TRANSMITTER_LOG_PREFIX) + " Device startup failed.").c_str());
        return;
    }
}

void loop() {
    // Framework workers handle timing, sensor sampling, and BLE telemetry transmission.
    // This loop yields and reports cumulative send statistics once per minute.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
    if (vitalsApplication != nullptr && vitalsApplication->isAsynchronousEngineStarted()) {
        vitalsApplication->reportStatistics();
    }
}
//@} // Top-Level Declarative Canvas
