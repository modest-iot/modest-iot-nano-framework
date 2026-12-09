/**
 * @file HomeSecurityDevice.ino
 * @brief Home security monitoring system with high-priority alert telemetry.
 *
 * Combines a water leak sensor, door/window sensor, and PIR motion sensor to monitor
 * a home's perimeter and interior. All sensors use interrupt-driven operation for
 * zero-latency detection, a buzzer provides audible alerts, and critical events are
 * published via MQTT using the high-priority telemetry lane.
 *
 * This example demonstrates the high-priority telemetry lane (W32):
 * - Routine status updates (door closed, motion stopped, leak cleared) use
 *   `enqueueTelemetryPayload()` → standard queue → normal priority
 * - Critical alerts (water leak, door opened) use `enqueueHighPriorityPayload()`
 *   → high-priority queue → `"priority": "high"` envelope field
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `WaterLeakSensor`, `DoorWindowSensor`, `PassiveInfraredSensor` — all interrupt-driven
 * - `Buzzer` actuator with `PLAY_TONE_COMMAND` for audible alerts
 * - `MqttGatewayClient` for cloud telemetry publishing
 * - `TelemetryPackage` subclasses for routine and high-priority telemetry
 * - `enqueueTelemetryPayload()` for routine status updates (standard queue)
 * - `enqueueHighPriorityPayload()` for critical alerts (high-priority queue)
 * - `markAsHighPriority()` adds `"priority": "high"` to the JSON envelope
 * - `appendSensorToTriggeringScheduler()` with `CHANGE` edge for all sensors
 * - Event routing via `on(Event)` with `switch` on multiple event identifiers
 * @date 2026-11-18
 * @version 1.1
 */

#include <Arduino.h>
#include <memory>
#include "ModestIoT.h"
#include "SecurityTelemetryPackages.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.h.example"
#endif

/** @name Top-Level Declarative Canvas */
//@{

/** @name Engine Configuration */
//@{
/** @brief Sampling interval for security sensors (ms). */
static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 200;
/** @brief Sampler event queue length. */
static const int ASYNC_ENGINE_QUEUE_DEPTH = 5;
//@} // Engine Configuration

/** @name GPIO Pin Assignments */
//@{
/** @brief GPIO pin for the water leak sensor. */
static const int WATER_LEAK_SENSOR_PIN = 4;
/** @brief GPIO pin for the door/window sensor. */
static const int DOOR_WINDOW_SENSOR_PIN = 26;
/** @brief GPIO pin for the PIR motion sensor. */
static const int PIR_SENSOR_PIN = 18;
/** @brief GPIO pin for the buzzer actuator. */
static const int BUZZER_PIN = 25;
/** @brief Frequency used for local security alarms. */
static const int ALARM_TONE_FREQUENCY_IN_HERTZ = 2000;
/** @brief Duration of each local security alarm tone. */
static const unsigned long ALARM_TONE_DURATION_IN_MILLISECONDS = 500;
//@} // GPIO Pin Assignments

/** @name Network Configuration */
//@{
/** @brief Wi-Fi SSID configured in the ignored local secrets header. */
static const char* WIRELESS_SSID = ExampleSecrets::WIFI_SSID;
/** @brief Wi-Fi password configured in the ignored local secrets header. */
static const char* WIRELESS_PASSWORD = ExampleSecrets::WIFI_PASSWORD;
/** @brief MQTT broker IP address. */
static const char* MQTT_BROKER_IP = "192.168.1.200";
/** @brief Plaintext demo MQTT port; restrict this example to an isolated trusted network. */
static const uint16_t MQTT_BROKER_PORT = 1883;
/** @brief MQTT topic for publishing security alerts. */
static const char* MQTT_PUBLISH_TOPIC = "security/home/alerts";
//@} // Network Configuration

/** @name Device Configuration */
//@{
/** @brief Firmware version string for this device. */
static const char* HOME_SECURITY_FIRMWARE_VERSION = "HSD-700 FW 1.1.0";
/** @brief MQTT client identifier for this device. */
static const char* MQTT_CLIENT_ID = "HomeSecurity_Node_01";
//@} // Device Configuration

/** @name Serial Output Configuration */
//@{
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;
/** @brief Log prefix for all HomeSecurityDevice serial output. */
static const char* HOME_SECURITY_LOG_PREFIX = "[HomeSecurityDevice]";
/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;
//@} // Serial Output Configuration

//@} // Top-Level Declarative Canvas

/** @name Application Mediator Implementation */
//@{

class HomeSecurityDevice : public Device {
private:
    WaterLeakSensor waterLeakSensor;
    DoorWindowSensor doorWindowSensor;
    PassiveInfraredSensor pirSensor;
    Buzzer buzzer;
    std::unique_ptr<WiFiConnectivityDriver> transportDriver;
    std::unique_ptr<MqttGatewayClient> gatewayClient;
    bool requiredSensorRegistrationsSucceeded = false;

    /// @brief Current door/window state (cached for telemetry).
    bool doorOpenState = false;
    /// @brief Current motion state (cached for telemetry).
    bool motionDetectedState = false;
    /// @brief Current water leak state (cached for telemetry).
    bool waterLeakState = false;

    /**
     * @brief Enqueues a routine status update via the standard telemetry queue.
     */
    void enqueueStatusUpdate() {
        auto packet = std::make_unique<SecurityStatusTelemetryPackage>(
            doorOpenState, motionDetectedState, waterLeakState);
        enqueueTelemetryPayload(std::move(packet));
    }

    /**
     * @brief Enqueues a critical alert via the high-priority telemetry queue.
     * @param alertType The type of alert (e.g., "water_leak", "door_opened").
     * @param alertState The state of the alert (true = active).
     */
    void enqueueAlert(const char* alertType, bool alertState) {
        auto packet = std::make_unique<SecurityAlertTelemetryPackage>(alertType, alertState);
        enqueueHighPriorityPayload(std::move(packet));
    }

    void playAlarmTone() {
        buzzer.handle(Buzzer::PLAY_TONE_COMMAND);
        Serial.println(buzzer.isActive()
            ? "[HomeSecurityDevice] ACTUATOR=buzzer-tone-started"
            : "[HomeSecurityDevice] ACTUATOR=buzzer-tone-failed");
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
    HomeSecurityDevice(int waterLeakPin, int doorPin, int pirPin, int buzzerPin)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, 0)
        , waterLeakSensor(waterLeakPin, this)
        , doorWindowSensor(doorPin, this)
        , pirSensor(pirPin, this)
        , buzzer(buzzerPin, this)
    {
        // Register all sensors with interrupt-driven operation (CHANGE edge)
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        const bool waterLeakRegistered = appendSensorToTriggeringScheduler(
            &waterLeakSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, CHANGE) != 0;
        const bool doorWindowRegistered = appendSensorToTriggeringScheduler(
            &doorWindowSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, CHANGE) != 0;
        const bool motionRegistered = appendSensorToTriggeringScheduler(
            &pirSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, CHANGE) != 0;
        requiredSensorRegistrationsSucceeded =
            waterLeakRegistered && doorWindowRegistered && motionRegistered;

    }

    /**
     * @brief Post-construction startup hook.
     *
     * Configures local actuators and optional MQTT transport before starting
     * asynchronous processing. Empty local credentials leave local monitoring
     * and alarm behavior enabled without a network gateway.
     */
    bool start() {
        if (!requiredSensorRegistrationsSucceeded) {
            Serial.println("[HomeSecurityDevice] Required sensor interrupt registration failed.");
            return false;
        }
        if (isAsynchronousEngineStarted()) {
            return false;
        }
        Device::setFirmwareVersion(HOME_SECURITY_FIRMWARE_VERSION);
        Serial.println((String(HOME_SECURITY_LOG_PREFIX) + " Initializing home security system...").c_str());

        buzzer.setTone(ALARM_TONE_FREQUENCY_IN_HERTZ, ALARM_TONE_DURATION_IN_MILLISECONDS);
        Serial.println("[HomeSecurityDevice] Buzzer tone configured: 2000Hz, 500ms.");

        if (WIRELESS_SSID[0] != '\0' && WIRELESS_PASSWORD[0] != '\0') {
            transportDriver = std::make_unique<WiFiConnectivityDriver>(WIRELESS_SSID, WIRELESS_PASSWORD);
            gatewayClient = std::make_unique<MqttGatewayClient>(
                *transportDriver,
                transportDriver->getNetworkSocket(),
                MQTT_BROKER_IP,
                MQTT_BROKER_PORT,
                MQTT_PUBLISH_TOPIC,
                MQTT_CLIENT_ID
            );
            Serial.println("[HomeSecurityDevice] MQTT telemetry configured; local alarms remain active offline.");
        } else {
            Serial.println("[HomeSecurityDevice] Wi-Fi credentials not configured; local monitoring only.");
        }

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            gatewayClient.reset();
            transportDriver.reset();
            return false;
        }
        return true;
    }

    ~HomeSecurityDevice() override {
        stopAsynchronousEngine();
        gatewayClient.reset();
        transportDriver.reset();
    }

    /**
     * @brief Handles security sensor events and routes to appropriate telemetry queue.
     *
     * Critical alerts (water leak, door opened) use the high-priority lane:
     *   `enqueueHighPriorityPayload()` → high-priority queue → `"priority": "high"`
     *
     * Routine status updates (door closed, motion stopped, leak cleared) use
     * the standard lane:
     *   `enqueueTelemetryPayload()` → standard queue → normal priority
     *
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        switch (event.identifier) {
            case WaterLeakSensor::WATER_LEAK_DETECTED_EVENT_IDENTIFIER:
                waterLeakState = true;
                Serial.println("[HomeSecurityDevice] EVENT=water-leak-detected");
                playAlarmTone();
                // CRITICAL: Water leak bypasses standard queue via high-priority lane
                enqueueAlert(HomeSecurityTelemetry::ALERT_TYPE_WATER_LEAK, true);
                break;
            case WaterLeakSensor::WATER_LEAK_CLEARED_EVENT_IDENTIFIER:
                waterLeakState = false;
                Serial.println("[HomeSecurityDevice] EVENT=water-leak-cleared");
                // ROUTINE: Leak cleared is a status update, not an alert
                enqueueStatusUpdate();
                break;
            case DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER:
                doorOpenState = true;
                Serial.println("[HomeSecurityDevice] EVENT=door-opened");
                playAlarmTone();
                // CRITICAL: Door opened bypasses standard queue via high-priority lane
                enqueueAlert(HomeSecurityTelemetry::ALERT_TYPE_DOOR_OPENED, true);
                break;
            case DoorWindowSensor::DOOR_CLOSED_EVENT_IDENTIFIER:
                doorOpenState = false;
                Serial.println("[HomeSecurityDevice] EVENT=door-closed");
                // ROUTINE: Door closed is a status update, not an alert
                enqueueStatusUpdate();
                break;
            case PassiveInfraredSensor::MOTION_DETECTED_EVENT_IDENTIFIER:
                motionDetectedState = true;
                Serial.println("[HomeSecurityDevice] EVENT=motion-detected");
                playAlarmTone();
                // ROUTINE: Motion detected is a status update (not critical)
                enqueueStatusUpdate();
                break;
            case PassiveInfraredSensor::MOTION_STOPPED_EVENT_IDENTIFIER:
                motionDetectedState = false;
                Serial.println("[HomeSecurityDevice] EVENT=motion-stopped");
                // ROUTINE: Motion stopped is a status update
                enqueueStatusUpdate();
                break;
            default:
                break;
        }
    }
};
//@} // Application Mediator Implementation

static HomeSecurityDevice* homeSecurityApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    homeSecurityApplication = new HomeSecurityDevice(
        WATER_LEAK_SENSOR_PIN,
        DOOR_WINDOW_SENSOR_PIN,
        PIR_SENSOR_PIN,
        BUZZER_PIN
    );
    if (!homeSecurityApplication->start()) {
        Serial.println("[HomeSecurityDevice] Startup failed; monitoring was not started.");
        delete homeSecurityApplication;
        homeSecurityApplication = nullptr;
        return;
    }

    Serial.println((String(HOME_SECURITY_LOG_PREFIX) + " System armed. Monitoring...").c_str());
}

void loop() {
    // All event handling is interrupt-driven; main loop remains idle.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
