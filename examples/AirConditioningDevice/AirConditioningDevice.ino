/**
 * @file AirConditioningDevice.ino
 * @brief Room air conditioning controller with temperature display and vent control.
 *
 * Monitors room temperature and humidity via DHT22, displays readings on a 16x2 LCD,
 * and controls a servo-driven air vent based on user-set target temperature. Two buttons
 * adjust the target temperature up or down. The vent opens when the room exceeds the
 * target and closes when it drops below.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `DhtSensor` for temperature/humidity monitoring
 * - `Button` sensors with interrupt-driven operation via `appendSensorToTriggeringScheduler()`
 * - `CharacterLcdDisplay` actuator with `UPDATE_TEXT_COMMAND` for real-time display
 * - `ServoMotor` actuator with `LOCK_TO_MAXIMUM_LIMIT_COMMAND` and `LOCK_TO_MINIMUM_LIMIT_COMMAND`
 * - Event routing via `on(Event)` with `DATA_READ_EVENT_IDENTIFIER` and `BUTTON_PRESSED_EVENT_IDENTIFIER`
 * - `event.sourceId` disambiguation for multiple buttons
 * - Direct actuator command dispatch via `handle(Command)`
 * @date 2026-06-12
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @brief Sampling interval for the DHT sensor (ms). */
static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 2000;

/** @brief Debounce time for buttons (ms). */
static const unsigned long BUTTON_DEBOUNCE_IN_MILLISECONDS = 150;

/** @brief Sampler event queue length. */
static const int ASYNC_ENGINE_QUEUE_DEPTH = 8;
/** @brief Shared I2C bus configuration: board-default pins, 100 kHz, and 50 ms per transfer. */
static const I2cBusConfiguration AIR_CONDITIONING_I2C_CONFIGURATION{-1, -1, 100000};

/** @brief Default target temperature (°C). */
static const int DEFAULT_TARGET_TEMPERATURE = 22;

/** @name Pin Definitions */
//@{

static const int HUMIDITY_AND_TEMPERATURE_SENSOR_PIN    = 27;
static const int TARGET_TEMPERATURE_UP_BUTTON_PIN       = 25;
static const int TARGET_TEMPERATURE_DOWN_BUTTON_PIN     = 26;
static const int STATUS_DISPLAY_ADDRESS                 = 0x27;
static const int AIR_HANDLER_PIN                        = 13;
//@} // Pin Definitions

/** @name Application Mediator Implementation */
//@{

class AirConditioningDevice : public Device {
public:
    ~AirConditioningDevice() override { stopAsynchronousEngine(); }

    private:
    ArduinoI2cBus i2cBus;
    // Inputs (Sensors)
    DhtSensor humidityAndTemperatureSensor;
    Button targetTemperatureUpButton;
    Button targetTemperatureDownButton;

    // Outputs (Actuators)
    CharacterLcdDisplay statusDisplay;
    ServoMotor airHandler;

    // Internal Application State Context
    float currentTemperature;
    float currentHumidity;
    bool hasCurrentMeasure;
    int targetTemperature;

    void reportLcdLineUpdate(const uint8_t lineNumber, const char* lineContents) const {
        if (statusDisplay.getLastI2cResult().isInvalidOrIncomplete()) {
            Serial.printf("[AC Device] LCD line %u update failed (status %u).\n",
                          static_cast<unsigned int>(lineNumber),
                          static_cast<unsigned int>(statusDisplay.getLastI2cResult().status));
            return;
        }

        Serial.printf("[AC Device] LCD line %u updated: %s\n",
                      static_cast<unsigned int>(lineNumber), lineContents);
    }

    /**
     * @brief Formats and updates the first line of the LCD buffer (Line 0).
     * Focuses strictly on real-time environmental metrics.
     */
    void updateCurrentMeasureDisplay() {
        char currentMeasureBuffer[17];
        if (hasCurrentMeasure) {
            snprintf(currentMeasureBuffer, sizeof(currentMeasureBuffer), "Cur: %.1fC  %.0f%%",
                currentTemperature, currentHumidity);
        } else {
            snprintf(currentMeasureBuffer, sizeof(currentMeasureBuffer), "Waiting DHT22");
        }

        statusDisplay.setLineBuffer(0, currentMeasureBuffer);
        statusDisplay.handle(CharacterLcdDisplay::UPDATE_TEXT_COMMAND);
        reportLcdLineUpdate(1, currentMeasureBuffer);
    }

    /**
     * @brief Formats and updates the second line of the LCD buffer (Line 1).
     * Focuses strictly on user-targeted baseline configurations.
     */
    void updateTargetMeasureDisplay() {
        char targetMeasureBuffer[17];
        snprintf(targetMeasureBuffer, sizeof(targetMeasureBuffer), "Target: %dC", targetTemperature);

        statusDisplay.setLineBuffer(1, targetMeasureBuffer);
        statusDisplay.handle(CharacterLcdDisplay::UPDATE_TEXT_COMMAND);
        reportLcdLineUpdate(2, targetMeasureBuffer);
    }

    /**
     * @brief Adjusts the air vent angle based on current vs target error offsets.
     */
    void evaluateAirHandlerOperationState() {
        if (!hasCurrentMeasure) {
            return;
        }

        // Open the vent fully if room temperature exceeds target; otherwise close it safely
        const bool shouldOpenVent = currentTemperature > targetTemperature;
        const int requestedAngle = shouldOpenVent ? 180 : 0;
        const Command command = shouldOpenVent
            ? ServoMotor::LOCK_TO_MAXIMUM_LIMIT_COMMAND
            : ServoMotor::LOCK_TO_MINIMUM_LIMIT_COMMAND;
        const CommandExecutionResult result = airHandler.handleChecked(command);
        if (result.status == CommandExecutionStatus::Succeeded) {
            Serial.printf("[AC Device] Servo PWM accepted: %d degrees\n", requestedAngle);
        } else {
            Serial.printf("[AC Device] Servo PWM failed: requested %d degrees\n", requestedAngle);
        }
    }

    public:

    /**
     * @param dhtPin GPIO pin connected to the DHT climate module.
     * @param upPin GPIO pin linked to the Increase temperature button.
     * @param downPin GPIO pin linked to the Decrease temperature button.
     * @param lcdAddr I2C device address for the character display.
     * @param servoPin GPIO PWM output pin driving the vent servo.
     */
    AirConditioningDevice(int dhtPin, int upPin, int downPin, uint8_t lcdAddr, int servoPin)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, 0),
        i2cBus(),
        humidityAndTemperatureSensor(dhtPin, DhtSensor::SENSOR_MODEL_DHT22, this),
        targetTemperatureUpButton(upPin, BUTTON_DEBOUNCE_IN_MILLISECONDS, this),
        targetTemperatureDownButton(downPin, BUTTON_DEBOUNCE_IN_MILLISECONDS, this),
        statusDisplay(i2cBus, lcdAddr, 16, 2, true, this),
        airHandler(servoPin, 0, this),
        currentTemperature(0.0f),
        currentHumidity(0.0f),
        hasCurrentMeasure(false),
        targetTemperature(DEFAULT_TARGET_TEMPERATURE)
    {}

    bool start() {
        const I2cStatus busStatus = i2cBus.start(AIR_CONDITIONING_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[AC Device] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!statusDisplay.start()) {
            Serial.printf("[AC Device] LCD startup failed (status %u).\n",
                          static_cast<unsigned int>(statusDisplay.getLastI2cResult().status));
            return false;
        }

        // 1. Register the DHT sensor using the baseline scheduler ticker token
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        humidityAndTemperatureSensor.setFaultThreshold(1);
        if (!appendSensorToScheduler(&humidityAndTemperatureSensor,
                                     Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            rollbackSensorRegistrations();
            Serial.println("[AC Device] DHT22 scheduler registration failed.");
            return false;
        }

        // 2. Register buttons for interrupt-driven operation (FALLING edge)
        if (appendSensorToTriggeringScheduler(&targetTemperatureUpButton,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              FALLING) == 0 ||
            appendSensorToTriggeringScheduler(&targetTemperatureDownButton,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              FALLING) == 0) {
            rollbackSensorRegistrations();
            Serial.println("[AC Device] Button interrupt registration failed.");
            return false;
        }

        // 4. Initial rendering pass to populate both display lines
        updateCurrentMeasureDisplay();
        if (statusDisplay.getLastI2cResult().isInvalidOrIncomplete()) {
            rollbackSensorRegistrations();
            return false;
        }
        updateTargetMeasureDisplay();
        if (statusDisplay.getLastI2cResult().isInvalidOrIncomplete()) {
            rollbackSensorRegistrations();
            return false;
        }

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            rollbackSensorRegistrations();
            return false;
        }
        return true;
    }

    /**
     * @brief Inversion of Control interface contract handler.
     * Intercepts framework events dispatched from background tasks.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {

        // Context A: DHT Sensor successfully finalized data acquisition
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            currentTemperature = humidityAndTemperatureSensor.getTemperatureInCelsius();
            currentHumidity = humidityAndTemperatureSensor.getRelativeHumidityInPercentage();
            hasCurrentMeasure = true;
            Serial.printf("[AC Device] DHT22 read: %.1fC, %.0f%%\n",
                          currentTemperature, currentHumidity);
            updateCurrentMeasureDisplay();
        }
        else if (event.identifier == Sensor::SENSOR_FAULT_EVENT_IDENTIFIER) {
            Serial.printf("[AC Device] DHT22 read failed on GPIO %d.\n", event.sourceId);
        }
        else if (event.identifier == Sensor::SENSOR_RECOVERED_EVENT_IDENTIFIER) {
            Serial.printf("[AC Device] DHT22 recovered on GPIO %d.\n", event.sourceId);
        }

        // Context B & C: User pressed one ot the buttons
        else if (event.identifier == Button::BUTTON_PRESSED_EVENT_IDENTIFIER) {
            char* buttonContext = nullptr;
            if (event.sourceId == TARGET_TEMPERATURE_UP_BUTTON_PIN) {
                targetTemperature++;
                buttonContext = "Increase";
            } else if (event.sourceId == TARGET_TEMPERATURE_DOWN_BUTTON_PIN) {
                targetTemperature--;
                buttonContext = "Decrease";
            }
            updateTargetMeasureDisplay();
            Serial.printf("[AC Device] Target temperature %s button pressed.\n", buttonContext);
        }
        // Optimized Sequence: Evaluate control loops at the very end.
        // Ensures physical updates operate exclusively on fully settled states.
        evaluateAirHandlerOperationState();
    }
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

static AirConditioningDevice* airConditioningController = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("AC-500 FW 1.0.0");

    // Boot complete application context framework dynamically
    airConditioningController = new AirConditioningDevice(
        HUMIDITY_AND_TEMPERATURE_SENSOR_PIN,
        TARGET_TEMPERATURE_UP_BUTTON_PIN,
        TARGET_TEMPERATURE_DOWN_BUTTON_PIN,
        STATUS_DISPLAY_ADDRESS,
        AIR_HANDLER_PIN
    );

    if (airConditioningController->start()) {
        Serial.println("[System Boot] Loop-less Air Conditioning Orchestrator active.");
    } else {
        Serial.println("[AC Device] Startup failed; control engine was not started.");
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and actuator control asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
//@} // Top-Level Declarative Canvas