/**
 * @file PerimeterMonitor.ino
 * @brief Property perimeter intrusion monitor with four-zone motion detection.
 *
 * Places PIR motion sensors at four corners (N, E, S, W) of a property perimeter,
 * with an LED indicator at each zone and a 16x2 LCD showing the overall status.
 * All PIR sensors use interrupt-driven operation for zero-latency motion detection.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `PassiveInfraredSensor` (four instances) with interrupt-driven operation
 * - `Led` actuator (four instances) with `TURN_ON_COMMAND` and `TURN_OFF_COMMAND`
 * - `CharacterLcdDisplay` actuator with `UPDATE_TEXT_COMMAND` for status display
 * - `event.sourceId` disambiguation for four sensors of the same type
 * - `appendSensorToTriggeringScheduler()` with `CHANGE` edge for all PIR sensors
 * - Cross-task event routing via `on(Event)` handler
 * @date 2026-06-20
 * @version 1.1
 */

#include <Arduino.h>
#include <ModestIoT.h>

// Pin definitions
static const int NORTH_CORNER_PIR_PIN           = 4;
static const int EAST_CORNER_PIR_PIN            = 18;
static const int SOUTH_CORNER_PIR_PIN           = 26;
static const int WEST_CORNER_PIR_PIN            = 32;

static const int NORTH_CORNER_LED_PIN           = 25;
static const int EAST_CORNER_LED_PIN            = 19;
static const int SOUTH_CORNER_LED_PIN           = 27;
static const int WEST_CORNER_LED_PIN            = 33;

static const unsigned long SERIAL_BAUD_RATE = 115200;
static const int LCD_I2C_ADDRESS                = 0x27;

// LCD dimensions
static const int LCD_COLUMNS                    = 16;
static const int LCD_BUFFER_SIZE                = LCD_COLUMNS + 1;
static const int LCD_ROWS                       = 2;

// Timing
static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 100;
static const int ASYNC_ENGINE_QUEUE_DEPTH = 32;
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 1000;
/** @brief Shared I2C bus configuration: board-default pins, 100 kHz, and 50 ms per transfer. */
static const I2cBusConfiguration PERIMETER_MONITOR_I2C_CONFIGURATION{-1, -1, 100000};

/**
 * @brief Perimeter Monitor Device.
 */
class PerimeterMonitor : public Device {
public:
    ~PerimeterMonitor() override { stopAsynchronousEngine(); }

private:
    ArduinoI2cBus i2cBus;
    PassiveInfraredSensor northCornerPir;
    PassiveInfraredSensor eastCornerPir;
    PassiveInfraredSensor southCornerPir;
    PassiveInfraredSensor westCornerPir;

    Led northCornerLed;
    Led eastCornerLed;
    Led southCornerLed;
    Led westCornerLed;

    CharacterLcdDisplay statusDisplay;

    bool updateStatusDisplay() {
        static const char* STATUS_FORMAT = "N:%c E:%c S:%c W:%c";
        static const char MOTION_CHAR = 'M';
        static const char NO_MOTION_CHAR = '-';
        char buffer[LCD_BUFFER_SIZE];
        snprintf(buffer, sizeof(buffer), STATUS_FORMAT,
                 northCornerLed.isActive()  ? MOTION_CHAR : NO_MOTION_CHAR,
                 eastCornerLed.isActive()   ? MOTION_CHAR : NO_MOTION_CHAR,
                 southCornerLed.isActive()  ? MOTION_CHAR : NO_MOTION_CHAR,
                 westCornerLed.isActive()   ? MOTION_CHAR : NO_MOTION_CHAR);
        statusDisplay.setLineBuffer(1, buffer);
        statusDisplay.handle(CharacterLcdDisplay::UPDATE_TEXT_COMMAND);
        const auto& i2cResult = statusDisplay.getLastI2cResult();
        if (i2cResult.isInvalidOrIncomplete()) {
            Serial.printf("[PerimeterMonitor] LCD update failed (status %u).\n",
                          static_cast<unsigned int>(i2cResult.status));
            return false;
        }

        Serial.printf("[PerimeterMonitor] LCD status: %s\n", buffer);
        return true;
    }

    const char* getZoneName(int sourceId) const {
        if (sourceId == NORTH_CORNER_PIR_PIN) return "North";
        if (sourceId == EAST_CORNER_PIR_PIN) return "East";
        if (sourceId == SOUTH_CORNER_PIR_PIN) return "South";
        if (sourceId == WEST_CORNER_PIR_PIN) return "West";
        return nullptr;
    }

    Led* getZoneLed(int sourceId) {
        if (sourceId == NORTH_CORNER_PIR_PIN) return &northCornerLed;
        if (sourceId == EAST_CORNER_PIR_PIN) return &eastCornerLed;
        if (sourceId == SOUTH_CORNER_PIR_PIN) return &southCornerLed;
        if (sourceId == WEST_CORNER_PIR_PIN) return &westCornerLed;
        return nullptr;
    }

public:
    PerimeterMonitor()
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, 0),
          i2cBus(),
          northCornerPir(NORTH_CORNER_PIR_PIN, this),
          eastCornerPir(EAST_CORNER_PIR_PIN, this),
          southCornerPir(SOUTH_CORNER_PIR_PIN, this),
          westCornerPir(WEST_CORNER_PIR_PIN, this),
          northCornerLed(NORTH_CORNER_LED_PIN, false, this),
          eastCornerLed(EAST_CORNER_LED_PIN, false, this),
          southCornerLed(SOUTH_CORNER_LED_PIN, false, this),
          westCornerLed(WEST_CORNER_LED_PIN, false, this),
          statusDisplay(i2cBus, LCD_I2C_ADDRESS, LCD_COLUMNS, LCD_ROWS, true, this) {}

    bool start() {
        const I2cStatus busStatus = i2cBus.start(PERIMETER_MONITOR_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[PerimeterMonitor] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!statusDisplay.start()) {
            Serial.printf("[PerimeterMonitor] LCD startup failed (status %u).\n",
                          static_cast<unsigned int>(statusDisplay.getLastI2cResult().status));
            return false;
        }

        // Register PIR sensors for interrupt-driven operation (CHANGE edge)
        // Motion detected (RISING) and motion stopped (FALLING) are both captured
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (appendSensorToTriggeringScheduler(&northCornerPir,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              CHANGE) == 0 ||
            appendSensorToTriggeringScheduler(&eastCornerPir,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              CHANGE) == 0 ||
            appendSensorToTriggeringScheduler(&southCornerPir,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              CHANGE) == 0 ||
            appendSensorToTriggeringScheduler(&westCornerPir,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              CHANGE) == 0) {
            rollbackSensorRegistrations();
            Serial.println("[PerimeterMonitor] Required PIR interrupt registration failed.");
            return false;
        }

        static const char* TITLE_MESSAGE = "Perimeter Status";
        statusDisplay.setLineBuffer(0, TITLE_MESSAGE);
        if (!updateStatusDisplay()) {
            rollbackSensorRegistrations();
            Serial.println("[PerimeterMonitor] Startup display update failed.");
            return false;
        }

        const bool engineStarted = initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH);
        if (engineStarted) {
            Serial.println("[PerimeterMonitor] Ready.");
        } else {
            rollbackSensorRegistrations();
        }
        return engineStarted;
    }

    /**
     * @brief Handles motion detected/stopped events from four PIR zones.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        const char* eventDescription = nullptr;
        const Command* actuatorCommand = nullptr;
        if (event.identifier == PassiveInfraredSensor::MOTION_DETECTED_EVENT_IDENTIFIER) {
            eventDescription = "motion detected";
            actuatorCommand = &Led::TURN_ON_COMMAND;
        } else if (event.identifier == PassiveInfraredSensor::MOTION_STOPPED_EVENT_IDENTIFIER) {
            eventDescription = "motion stopped";
            actuatorCommand = &Led::TURN_OFF_COMMAND;
        } else {
            return;
        }

        Led* zoneLed = getZoneLed(event.sourceId);
        const char* zoneName = getZoneName(event.sourceId);
        if (zoneLed == nullptr || zoneName == nullptr) return;

        zoneLed->handle(*actuatorCommand);
        Serial.printf("[PerimeterMonitor] %s zone %s.\n", zoneName, eventDescription);
        updateStatusDisplay();
    }
};

static PerimeterMonitor* perimeterMonitorApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("PMN-202 FW 1.0.0");
    perimeterMonitorApplication = new PerimeterMonitor();
    if (!perimeterMonitorApplication->start()) {
        Serial.println("[PerimeterMonitor] Startup failed; monitoring was not started.");
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and perimeter monitoring asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
