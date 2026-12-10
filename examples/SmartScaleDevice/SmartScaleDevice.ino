/**
 * @file SmartScaleDevice.ino
 * @brief Precision digital weighing scale with four-corner load cell measurement.
 *
 * Uses four HX711 load cell amplifiers (one at each corner) to measure weight up to
 * 200 kg total. Displays real-time weight on a 16x2 LCD. The hybrid scheduling pattern
 * (interrupt-driven data-ready detection + periodic sampling) eliminates the 100ms busy-wait
 * typical of HX711 polling.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `LoadCellAmplifier` (four instances) with HX711 protocol
 * - `appendToBothSchedulers()` for hybrid interrupt + periodic scheduling
 * - `CharacterLcdDisplay` actuator with `UPDATE_TEXT_COMMAND` for weight display
 * - Sensor calibration via `tare()` for zero-weight baseline
 * - Multi-sensor data aggregation in `on(Event)` handler
 * - Direct actuator command dispatch via `handle(Command)`
 * @date 2026-06-17
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

// Pin definitions
static const int            FRONT_LEFT_LOAD_CELL_DATA_PIN   = 4;
static const int            FRONT_LEFT_LOAD_CELL_CLOCK_PIN  = 5;
static const int            FRONT_RIGHT_LOAD_CELL_DATA_PIN  = 18;
static const int            FRONT_RIGHT_LOAD_CELL_CLOCK_PIN = 19;
static const int            REAR_LEFT_LOAD_CELL_DATA_PIN    = 26;
static const int            REAR_LEFT_LOAD_CELL_CLOCK_PIN   = 27;
static const int            REAR_RIGHT_LOAD_CELL_DATA_PIN   = 32;
static const int            REAR_RIGHT_LOAD_CELL_CLOCK_PIN  = 33;
static const int            LCD_I2C_ADDRESS                 = 0x27;

// Configuration constants
static const float          MINIMUM_WEIGHT_IN_GRAMS         = 0.0f;
static const float          MAXIMUM_WEIGHT_IN_GRAMS         = 50000.0f; // 50 Kg per load cell
static const long           MINIMUM_RAW_VALUE               = 0;
/** @brief Wokwi raw count at 50 kg; calibrate this cell's value for physical hardware. */
static const long           FRONT_LEFT_WOKWI_MAXIMUM_RAW_VALUE = 21000;
/** @brief Wokwi raw count at 50 kg; calibrate this cell's value for physical hardware. */
static const long           FRONT_RIGHT_WOKWI_MAXIMUM_RAW_VALUE = 21000;
/** @brief Wokwi raw count at 50 kg; calibrate this cell's value for physical hardware. */
static const long           REAR_LEFT_WOKWI_MAXIMUM_RAW_VALUE = 21000;
/** @brief Wokwi raw count at 50 kg; calibrate this cell's value for physical hardware. */
static const long           REAR_RIGHT_WOKWI_MAXIMUM_RAW_VALUE = 21000;
static const int            LOAD_CELL_FILTER_DEPTH          = 5;

// LCD dimensions
static const int            LCD_COLUMNS                     = 16;
static const int            LCD_ROWS                        = 2;

// Timing constants
static const unsigned long  SERIAL_BAUD_RATE                = 115200;

// Asynchronous engine configuration
static const int            ASYNC_ENGINE_QUEUE_DEPTH        = 16;
static const unsigned long  SAMPLING_INTERVAL_IN_MILLISECONDS            = 500;
static const unsigned long  MAIN_LOOP_DELAY_IN_MILLISECONDS              = 60000;
static const int            TIMER_GROUP_INDEX               = 0;
/** @brief Shared I2C bus configuration: board-default pins, 100 kHz, and 50 ms per transfer. */
static const I2cBusConfiguration SMART_SCALE_I2C_CONFIGURATION{-1, -1, 100000};

static const char*          STATUS_DISPLAY_TITLE            = "Smart Scale";
static const char*          STATUS_DISPLAY_CALIBRATING      = "Calibrating...";
static const char*          WEIGHT_DISPLAY_FORMAT           = "Total: %.2f Kg";
static const char*          SYSTEM_BOOT_MESSAGE             = "[System Boot] Smart Scale active.";

/**
 * @brief Smart Scale Device.
 * Coordinates 4 LoadCellAmplifiers to calculate total weight and display it on an LCD.
 */
class SmartScaleDevice : public Device {
public:
    ~SmartScaleDevice() override { stopAsynchronousEngine(); }

private:
    ArduinoI2cBus i2cBus;
    LoadCellAmplifier frontLeftLoadCell;
    LoadCellAmplifier frontRightLoadCell;
    LoadCellAmplifier rearLeftLoadCell;
    LoadCellAmplifier rearRightLoadCell;
    CharacterLcdDisplay statusDisplay;

    // Internal state
    float totalWeightInGrams;
    bool isCalibrated;

    /**
     * @brief Converts weight from grams to kilograms.
     * @param weightInGrams Weight in grams.
     * @return Weight in kilograms.
     */
    inline float convertGramsToKilograms(float weightInGrams) const {
        return weightInGrams / 1000.0f;
    }

    /**
     * @brief Internal state maintenance and LCD interface update.
     * Updates the status display with the total weight on the scale or calibration status.
     * @return `true` when the display's I2C update succeeded.
     */
    bool updateStatusDisplay() {
        char weightBuffer[17];

        if (!isCalibrated) {
            statusDisplay.setLineBuffer(0, STATUS_DISPLAY_TITLE);
            statusDisplay.setLineBuffer(1, STATUS_DISPLAY_CALIBRATING);
        } else {
            snprintf(weightBuffer, sizeof(weightBuffer), WEIGHT_DISPLAY_FORMAT, convertGramsToKilograms(totalWeightInGrams));
            statusDisplay.setLineBuffer(0, STATUS_DISPLAY_TITLE);
            statusDisplay.setLineBuffer(1, weightBuffer);
        }
        statusDisplay.handle(CharacterLcdDisplay::UPDATE_TEXT_COMMAND);
        if (statusDisplay.getLastI2cResult().isInvalidOrIncomplete()) {
            Serial.printf("[SmartScale] Display update failed (status %u).\n",
                          static_cast<unsigned int>(statusDisplay.getLastI2cResult().status));
            return false;
        }
        if (isCalibrated) {
            Serial.printf("[SmartScale] Total weight: %.2f kg\n", convertGramsToKilograms(totalWeightInGrams));
        }
        return true;
    }

public:
    SmartScaleDevice(   int frontLeftDataPin,   int frontLeftClockPin,
                        int frontRightDataPin,  int frontRightClockPin,
                        int rearLeftDataPin,    int rearLeftClockPin,
                        int rearRightDataPin,   int rearRightClockPin,
                        uint8_t lcdI2cAddress)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, TIMER_GROUP_INDEX),
          i2cBus(),
          frontLeftLoadCell(frontLeftDataPin,   frontLeftClockPin,  MINIMUM_WEIGHT_IN_GRAMS, MAXIMUM_WEIGHT_IN_GRAMS,
                            MINIMUM_RAW_VALUE,  FRONT_LEFT_WOKWI_MAXIMUM_RAW_VALUE, LOAD_CELL_FILTER_DEPTH, this),
          frontRightLoadCell(frontRightDataPin, frontRightClockPin, MINIMUM_WEIGHT_IN_GRAMS, MAXIMUM_WEIGHT_IN_GRAMS,
                            MINIMUM_RAW_VALUE, FRONT_RIGHT_WOKWI_MAXIMUM_RAW_VALUE, LOAD_CELL_FILTER_DEPTH, this),
          rearLeftLoadCell(rearLeftDataPin,     rearLeftClockPin,   MINIMUM_WEIGHT_IN_GRAMS, MAXIMUM_WEIGHT_IN_GRAMS,
                            MINIMUM_RAW_VALUE, REAR_LEFT_WOKWI_MAXIMUM_RAW_VALUE, LOAD_CELL_FILTER_DEPTH, this),
          rearRightLoadCell(rearRightDataPin,   rearRightClockPin,  MINIMUM_WEIGHT_IN_GRAMS, MAXIMUM_WEIGHT_IN_GRAMS,
                            MINIMUM_RAW_VALUE, REAR_RIGHT_WOKWI_MAXIMUM_RAW_VALUE, LOAD_CELL_FILTER_DEPTH, this),
          statusDisplay(i2cBus, lcdI2cAddress, LCD_COLUMNS, LCD_ROWS, true, this),
          totalWeightInGrams(0.0f),
          isCalibrated(false)
    {}

    bool start() {
        const I2cStatus busStatus = i2cBus.start(SMART_SCALE_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[SmartScale] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!statusDisplay.start()) {
            Serial.printf("[SmartScale] LCD startup failed (status %u).\n",
                          static_cast<unsigned int>(statusDisplay.getLastI2cResult().status));
            return false;
        }

        // Hybrid scheduling: interrupt-driven data-ready detection eliminates the 100 ms busy-wait.
        // Periodic sampling performs the 24-bit read (~1.2 ms) and change detection.
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendToBothSchedulers(&frontLeftLoadCell, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, FALLING) ||
            !appendToBothSchedulers(&frontRightLoadCell, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, FALLING) ||
            !appendToBothSchedulers(&rearLeftLoadCell, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, FALLING) ||
            !appendToBothSchedulers(&rearRightLoadCell, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, FALLING)) {
            rollbackSensorRegistrations();
            Serial.println("[SmartScale] Failed to register all four load cells.");
            return false;
        }

        if (!updateStatusDisplay()) {
            rollbackSensorRegistrations();
            return false;
        }
        calibrate();

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            rollbackSensorRegistrations();
            return false;
        }
        return true;
    }

    /**
     * @brief Performs the calibration phase.
     * Tares all load cells to set the initial zero weight baseline.
     */
    void calibrate() {
        frontLeftLoadCell.tare();
        frontRightLoadCell.tare();
        rearLeftLoadCell.tare();
        rearRightLoadCell.tare();
        isCalibrated = true;
    }

    /**
     * @brief Handles sensor data-ready events to calculate and display total weight.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (!isCalibrated) {
            return;
        }

        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            totalWeightInGrams = frontLeftLoadCell.getWeightInGrams() + 
                                 frontRightLoadCell.getWeightInGrams() + 
                                 rearLeftLoadCell.getWeightInGrams() + 
                                 rearRightLoadCell.getWeightInGrams();
            updateStatusDisplay();
        }
    }
};

static SmartScaleDevice* smartScaleApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("SSD-808 FW 1.0.0");
    smartScaleApplication = new SmartScaleDevice(
        FRONT_LEFT_LOAD_CELL_DATA_PIN, FRONT_LEFT_LOAD_CELL_CLOCK_PIN,
        FRONT_RIGHT_LOAD_CELL_DATA_PIN, FRONT_RIGHT_LOAD_CELL_CLOCK_PIN,
        REAR_LEFT_LOAD_CELL_DATA_PIN, REAR_LEFT_LOAD_CELL_CLOCK_PIN,
        REAR_RIGHT_LOAD_CELL_DATA_PIN, REAR_RIGHT_LOAD_CELL_CLOCK_PIN,
        LCD_I2C_ADDRESS
    );
    if (smartScaleApplication->start()) {
        Serial.println(SYSTEM_BOOT_MESSAGE);
    } else {
        Serial.println("[SmartScale] Startup failed; weighing engine was not started.");
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and weight display asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
