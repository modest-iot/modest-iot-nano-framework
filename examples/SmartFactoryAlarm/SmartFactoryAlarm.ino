/**
 * @file SmartFactoryAlarm.ino
 * @brief Factory alarm system with automated rules for water leak and door intrusion detection.
 * @version 1.0
 * @date 2026-11-23
 * @copyright (c) 2025-2026 Angel Velasquez
 * @license Apache-2.0
 *
 * Demonstrates the RulesEngine component (W29) for on-device automation.
 * Sensors dispatch events to EventAggregator, which matches composite patterns
 * and forwards each original sensor event once to this Device before any derived
 * composite event. When water-leak AND door-intrusion events occur within 10 seconds,
 * EventAggregator emits a composite event to this Device, which forwards it to
 * RulesEngine to automatically sound the buzzer and activate the emergency ventilation fan.
 *
 * Event flow: sensors → EventAggregator → Device::on(Event) → RulesEngine → actuators
 *
 * Modest IoT Nano Framework aspects illustrated:
 * - EventAggregator: composite event pattern matching (AND logic)
 * - RulesEngine: automated rule-based action dispatch to multiple actuators
 * - EventAggregator forwards every raw event once, before any matching composite
 * - Device::on(Event) as central event router for composite events
 * - Multiple sensors and actuators with per-slot scheduling
 *
 * @runs_on{sampler} All sensor on() methods
 * @runs_on{network} All gateway client methods
 */

#include <Arduino.h>
#include <ModestIoT.h>

// --- Serial and timing constants ---
static const uint32_t SERIAL_BAUD_RATE = 115200;
static const uint32_t MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

// --- Sampling intervals ---
static const uint32_t SAMPLING_INTERVAL_IN_MILLISECONDS = 1000;

// --- Pin assignments ---
static const int WATER_LEAK_PIN = 25;
static const int DOOR_WINDOW_PIN = 26;
static const int BUZZER_PIN = 18;
static const int EMERGENCY_VENTILATION_PIN = 19;

// --- Rule configuration ---
static const int WATER_AND_DOOR_COMPOSITE_EVENT_ID = 100;
static const uint8_t ALARM_PATTERN_EVENT_COUNT = 2;
static const uint32_t PATTERN_TIME_WINDOW_SECONDS = 10;
static const int ALARM_TONE_FREQUENCY_IN_HERTZ = 2000;
static const uint32_t ALARM_TONE_DURATION_IN_MILLISECONDS = 1000;

// --- Log prefix ---
static const char* LOG_PREFIX = "[SmartFactoryAlarm]";

/**
 * @name SmartFactoryAlarm Application
 * @{
 */
class SmartFactoryAlarm : public Device {
private:
    WaterLeakSensor waterLeakSensor;
    DoorWindowSensor doorWindowSensor;
    Buzzer buzzer;
    RelayActuator emergencyVentilationController;
    EventAggregator eventAggregator;
    RulesEngine rulesEngine;
    bool sensorRegistrationsSucceeded = false;

public:
    explicit SmartFactoryAlarm(int waterLeakPin, int doorWindowPin, int buzzerPin,
                               int emergencyVentilationPin)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS)
        , waterLeakSensor(waterLeakPin, &eventAggregator)
        , doorWindowSensor(doorWindowPin, &eventAggregator)
        , buzzer(buzzerPin)
        , emergencyVentilationController(emergencyVentilationPin)
        , eventAggregator()
        , rulesEngine()
    {
        // Register sensors with the triggering scheduler before starting the engine
        const bool waterLeakRegistered = appendSensorToTriggeringScheduler(
            &waterLeakSensor, WaterLeakSensor::WATER_LEAK_DETECTED_EVENT_IDENTIFIER, CHANGE) != 0;
        const bool doorWindowRegistered = appendSensorToTriggeringScheduler(
            &doorWindowSensor, DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER, CHANGE) != 0;
        sensorRegistrationsSucceeded = waterLeakRegistered && doorWindowRegistered;
        if (!sensorRegistrationsSucceeded) {
            Serial.println((String(LOG_PREFIX) + " required sensor interrupt registration failed.").c_str());
            return;
        }

        // Wire EventAggregator to Device (this) as output handler
        eventAggregator.setOutputHandler(this);
    }

    bool start() {
        if (!sensorRegistrationsSucceeded) {
            Serial.println((String(LOG_PREFIX) + " cannot start without required sensor registrations.").c_str());
            return false;
        }
        if (isAsynchronousEngineStarted()) {
            return true;
        }
        Serial.println((String(LOG_PREFIX) + " starting...").c_str());

        // Configure the alarm output before any rule can dispatch its command.
        buzzer.setTone(ALARM_TONE_FREQUENCY_IN_HERTZ, ALARM_TONE_DURATION_IN_MILLISECONDS);

        // --- EventAggregator: composite event pattern ---
        // When water leak AND door opened within 10 seconds, emit composite event 100
        const int eventIds[] = {
            WaterLeakSensor::WATER_LEAK_DETECTED_EVENT_IDENTIFIER,
            DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER
        };
        if (!eventAggregator.addAllMatchPattern(
                eventIds, ALARM_PATTERN_EVENT_COUNT, PATTERN_TIME_WINDOW_SECONDS,
                WATER_AND_DOOR_COMPOSITE_EVENT_ID)) {
            Serial.println((String(LOG_PREFIX) + " failed to register the alarm event pattern.").c_str());
            return false;
        }

        // --- RulesEngine: automated actions ---
        // When composite event 100 occurs, sound buzzer AND activate emergency
        // ventilation fan. Using RulesEngine instead of a manual on(Event) switch
        // statement: one rule can dispatch multiple Commands to different actuators,
        // keeping the event handler clean and declarative.
        if (!rulesEngine.addRule(WATER_AND_DOOR_COMPOSITE_EVENT_ID, &buzzer,
                                 Buzzer::PLAY_TONE_COMMAND_IDENTIFIER) ||
            !rulesEngine.addActionToRule(WATER_AND_DOOR_COMPOSITE_EVENT_ID,
                                         &emergencyVentilationController,
                                         RelayActuator::RELAY_ON_COMMAND_IDENTIFIER)) {
            rulesEngine.cleanupRules();
            eventAggregator.cleanupPatterns();
            Serial.println((String(LOG_PREFIX) + " failed to register alarm actions.").c_str());
            return false;
        }

        // Start workers only after event patterns and all rule actions are ready.
        if (!initializeAsynchronousEngine()) {
            rulesEngine.cleanupRules();
            eventAggregator.cleanupPatterns();
            Serial.println((String(LOG_PREFIX) + " asynchronous engine startup failed.").c_str());
            return false;
        }

        Serial.println((String(LOG_PREFIX) + " ready. Monitoring for water leak + door intrusion.").c_str());
        return true;
    }

    ~SmartFactoryAlarm() override {
        stopAsynchronousEngine();
        rulesEngine.cleanupRules();
        eventAggregator.cleanupPatterns();
    }

    /**
     * @brief Handles events from EventAggregator — composite and individual.
     *
     * Sensors dispatch to EventAggregator (not this Device). EventAggregator
     * matches patterns and forwards all events to this Device via
     * setOutputHandler(this): both matched composite events and unmatched
     * individual sensor events. Composite events go to RulesEngine; individual
     * sensor events are logged for monitoring.
     *
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        switch (event.identifier) {
            case WATER_AND_DOOR_COMPOSITE_EVENT_ID:
                // Composite event from EventAggregator: forward to RulesEngine
                rulesEngine.on(event);
                if (buzzer.isActive() && emergencyVentilationController.isActive()) {
                    Serial.println((String(LOG_PREFIX) + " RULE=alarm-actions-dispatched").c_str());
                    Serial.println((String(LOG_PREFIX) + " ACTUATOR=buzzer-active").c_str());
                    Serial.println((String(LOG_PREFIX) + " ACTUATOR=ventilation-relay-active").c_str());
                } else {
                    Serial.println((String(LOG_PREFIX) + " RULE=alarm-action-failed").c_str());
                }
                break;

            case WaterLeakSensor::WATER_LEAK_DETECTED_EVENT_IDENTIFIER:
                Serial.println((String(LOG_PREFIX) + " EVENT=water-leak-detected").c_str());
                Serial.println((String(LOG_PREFIX) + " WARNING: Water leak detected!").c_str());
                break;

            case WaterLeakSensor::WATER_LEAK_CLEARED_EVENT_IDENTIFIER:
                Serial.println((String(LOG_PREFIX) + " Water leak cleared.").c_str());
                break;

            case DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER:
                Serial.println((String(LOG_PREFIX) + " EVENT=door-opened").c_str());
                Serial.println((String(LOG_PREFIX) + " NOTICE: Door opened.").c_str());
                break;

            case DoorWindowSensor::DOOR_CLOSED_EVENT_IDENTIFIER:
                Serial.println((String(LOG_PREFIX) + " Door closed.").c_str());
                break;

            default:
                break;
        }
    }

    void handle(const Command command) override {
        // No custom commands needed — RulesEngine handles all automation.
        (void)command;
    }

};

/** @} */

static SmartFactoryAlarm* smartFactoryAlarmApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    smartFactoryAlarmApplication = new SmartFactoryAlarm(
        WATER_LEAK_PIN, DOOR_WINDOW_PIN, BUZZER_PIN, EMERGENCY_VENTILATION_PIN);
    if (!smartFactoryAlarmApplication->start()) {
        Serial.println("[SmartFactoryAlarm] Engine startup failed; monitoring was not started.");
        delete smartFactoryAlarmApplication;
        smartFactoryAlarmApplication = nullptr;
        return;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
