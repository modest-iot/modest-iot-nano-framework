/**
 * @file RfidAccessController.ino
 * @brief RFID room-access demonstration with visual, audible, and servo-lock feedback.
 *
 * Uses an MFRC522 RFID reader to scan ISO/IEC 14443A cards, compares the scanned
 * UID against an authorized tag, and provides feedback via an access LED, buzzer,
 * and servo-driven deadbolt demonstration. The lock remains released while the
 * authorized tag is present and returns to the locked angle when it is removed.
 * Demonstrates SPI sensor integration with the framework's event-driven architecture.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `RfidSensor` with SPI-based MFRC522 for card UID reading
 * - `Led` actuator with `TURN_ON_COMMAND` and `TURN_OFF_COMMAND` for visual feedback
 * - `Buzzer` actuator with `PLAY_TONE_COMMAND` for audible feedback
 * - `ServoMotor` actuator for a simulated door-lock bolt
 * - Event routing via `on(Event)` with `TAG_DETECTED_EVENT_IDENTIFIER`
 * - Tag removal handling via `TAG_REMOVED_EVENT_IDENTIFIER`
 * - Direct actuator command dispatch via `handle(Command)`
 * @date 2026-06-12
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

// Pin definitions
static const int RFID_CS_PIN      = 5;
static const int RFID_RST_PIN     = 22;
static const int ACCESS_LED_PIN   = 2;
static const int BUZZER_PIN       = 4;
static constexpr int DOOR_LOCK_SERVO_PIN = 13;
static constexpr int DOOR_LOCKED_ANGLE_IN_DEGREES = 0;
static constexpr int DOOR_UNLOCKED_ANGLE_IN_DEGREES = 90;

// Authorized RFID Card UID (example UID)
static const char* const AUTHORIZED_UID = "DE:AD:BE:EF";

// Timing constants
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 100;
static const int ASYNC_ENGINE_QUEUE_DEPTH = 8;
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all RfidAccessController serial output. */
static const char* RFID_ACCESS_LOG_PREFIX = "[RFID]";
/** @brief Log prefix for access control messages. */
static const char* RFID_ACCESS_CONTROL_PREFIX = "[Access]";
//@} // Serial Output Configuration

/**
 * @brief Access Control Device managing an RFID reader, feedback actuators, and a servo lock demo.
 */
class RfidAccessController : public Device {
public:
    ~RfidAccessController() override { stopAsynchronousEngine(); }

private:
    RfidSensor rfidReader;
    Led accessLed;
    Buzzer feedbackBuzzer;
    ServoMotor doorLockServo;

public:
    RfidAccessController(int csPin, int rstPin, int ledPin, int buzzerPin, int doorLockServoPin)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS),
          rfidReader(csPin, rstPin, this),
          accessLed(ledPin, false, this),
          feedbackBuzzer(buzzerPin, this),
          doorLockServo(doorLockServoPin, DOOR_LOCKED_ANGLE_IN_DEGREES, this)
    {
        if (!doorLockServo.isInitialized()) {
            Serial.println("[RfidAccessController] Door-lock servo initialization failed; engine not started.");
            return;
        }

        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendSensorToScheduler(&rfidReader, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            Serial.println("[RfidAccessController] RFID scheduler registration failed; engine not started.");
            return;
        }

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            return;
        }

        Serial.printf("%s Door lock initialized: LOCKED (%d degrees).\n",
                      RFID_ACCESS_CONTROL_PREFIX,
                      DOOR_LOCKED_ANGLE_IN_DEGREES);
    }

private:
    /**
     * @brief Requests a lock angle and reports whether the PWM driver accepted it.
     * @param locked True to request the locked angle; false to request the unlocked angle.
     * @return True when the PWM driver accepted the requested angle.
     */
    bool setDoorLockState(const bool locked) {
        const int targetAngleInDegrees = locked
            ? DOOR_LOCKED_ANGLE_IN_DEGREES
            : DOOR_UNLOCKED_ANGLE_IN_DEGREES;
        const CommandExecutionResult result = doorLockServo.handleChecked(
            Command{ServoMotor::DRIVE_TO_ANGLE_COMMAND_IDENTIFIER, targetAngleInDegrees});

        if (result.status == CommandExecutionStatus::Succeeded) {
            Serial.printf("%s Door lock command accepted: %s (%d degrees).\n",
                          RFID_ACCESS_CONTROL_PREFIX,
                          locked ? "LOCKED" : "UNLOCKED",
                          targetAngleInDegrees);
            return true;
        }

        Serial.printf("%s Door lock command failed: %s (%d degrees).\n",
                      RFID_ACCESS_CONTROL_PREFIX,
                      locked ? "LOCKED" : "UNLOCKED",
                      targetAngleInDegrees);
        return false;
    }

public:
    /**
     * @brief Handles RFID tag detected and removed events.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == RfidSensor::TAG_DETECTED_EVENT_IDENTIFIER) {
            const char* scannedUid = rfidReader.getUid();
            Serial.printf("%s Tag detected: %s\n", RFID_ACCESS_LOG_PREFIX, scannedUid);

            if (strcmp(scannedUid, AUTHORIZED_UID) == 0) {
                if (setDoorLockState(false)) {
                    Serial.println((String(RFID_ACCESS_CONTROL_PREFIX) + " ACCESS GRANTED").c_str());
                    accessLed.handle(Led::TURN_ON_COMMAND);
                    feedbackBuzzer.setTone(2000, 200);
                    feedbackBuzzer.handle(Buzzer::PLAY_TONE_COMMAND);
                } else {
                    Serial.println((String(RFID_ACCESS_CONTROL_PREFIX) +
                                    " Authorized tag accepted, but lock actuation failed.").c_str());
                    accessLed.handle(Led::TURN_OFF_COMMAND);
                    feedbackBuzzer.setTone(500, 500);
                    feedbackBuzzer.handle(Buzzer::PLAY_TONE_COMMAND);
                }
            } else {
                const bool lockCommandAccepted = setDoorLockState(true);
                Serial.printf("%s ACCESS DENIED; door remains %s.\n",
                              RFID_ACCESS_CONTROL_PREFIX,
                              lockCommandAccepted ? "LOCKED" : "LOCK STATE UNKNOWN");
                accessLed.handle(Led::TURN_OFF_COMMAND);
                feedbackBuzzer.setTone(500, 500);
                feedbackBuzzer.handle(Buzzer::PLAY_TONE_COMMAND);
            }
        } else if (event.identifier == RfidSensor::TAG_REMOVED_EVENT_IDENTIFIER) {
            setDoorLockState(true);
            Serial.println((String(RFID_ACCESS_LOG_PREFIX) + " Tag removed from reader field.").c_str());
            accessLed.handle(Led::TURN_OFF_COMMAND);
        }
    }
};

static RfidAccessController* rfidAccessApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("RAC-505 FW 1.0.0");
    rfidAccessApplication = new RfidAccessController(
        RFID_CS_PIN, RFID_RST_PIN, ACCESS_LED_PIN, BUZZER_PIN, DOOR_LOCK_SERVO_PIN);
    if (!rfidAccessApplication->isAsynchronousEngineStarted()) {
        Serial.println("[RfidAccessController] Engine startup failed; access control was not started.");
        return;
    }
    Serial.println((String(RFID_ACCESS_LOG_PREFIX) + " Access Controller active.").c_str());
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and access control asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
