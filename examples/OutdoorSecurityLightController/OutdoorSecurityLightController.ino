/**
 * @file OutdoorSecurityLightController.ino
 * @brief Outdoor security light that activates only when dark and motion is detected.
 *
 * Combines a BH1750 light sensor and a PIR motion sensor to control an outdoor LED.
 * The light turns on only when both conditions are met: darkness (below 10 lux) AND
 * motion detected. The light turns off when the BH1750 reports read faults. The current
 * PassiveInfraredSensor reports GPIO transitions but does not detect disconnection faults.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `DigitalLightIntensitySensor` (I2C) for ambient light monitoring
 * - `PassiveInfraredSensor` with interrupt-driven operation via `appendSensorToTriggeringScheduler()`
 * - `Led` actuator with `TURN_ON_COMMAND` and `TURN_OFF_COMMAND`
 * - Sensor fault detection via `setFaultThreshold()` and `SENSOR_FAULT_EVENT_IDENTIFIER`
 * - Sensor recovery handling via `SENSOR_RECOVERED_EVENT_IDENTIFIER`
 * - `event.sourceId` disambiguation for fault/recovery events
 * - State machine logic: light on only when dark AND motion present
 * @date 2026-06-12
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

// Pin definitions
static const int     LIGHT_SENSOR_SOURCE_ID     = 21;  // Event source ID for the I2C light sensor (SDA pin)
static const int     MOTION_SENSOR_PIN          = 4;
static const int     SECURITY_LED_PIN           = 5;
static const uint8_t LIGHT_SENSOR_I2C_ADDRESS   = DigitalLightIntensitySensor::DEFAULT_I2C_ADDRESS;

// Behavior
static const float   DARKNESS_THRESHOLD_IN_LUX  = 10.0f;

// Fault detection: emit fault event after this many consecutive read failures
static const uint8_t SENSOR_FAULT_THRESHOLD     = 3;

// Timing
static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS     = 200;
static const unsigned long DEVICE_EVENT_DELAY_IN_MILLISECONDS    = 0;
static const int           ASYNC_ENGINE_QUEUE_DEPTH = 8;
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS       = 1000;
/** @brief Shared I2C bus configuration: board-default pins, 100 kHz, and 50 ms per transfer. */
static const I2cBusConfiguration OUTDOOR_SECURITY_I2C_CONFIGURATION{-1, -1, 100000};

// Initial state: bright, no motion -> light off
static const bool SECURITY_LED_INITIAL_STATE   = false;
static const bool INITIAL_IS_DARK              = false;
static const bool INITIAL_IS_MOTION_PRESENT    = false;

/**
 * @brief Outdoor Security Light Controller Device.
 */
class OutdoorSecurityLightController : public Device {
public:
    ~OutdoorSecurityLightController() override { stopAsynchronousEngine(); }

private:
    ArduinoI2cBus i2cBus;
    DigitalLightIntensitySensor lightSensor;
    PassiveInfraredSensor motionSensor;
    Led securityLight;

    // Until the first sensor events arrive: bright, no motion -> light off.
    bool isDark;
    bool isMotionPresent;

    // Track sensor health for safe-state behavior
    bool lightSensorFaulted = false;
    bool motionSensorFaulted = false;

    void updateSecurityLight() {
        // If either sensor is faulted, turn light off as a safe default
        if (lightSensorFaulted || motionSensorFaulted) {
            securityLight.handle(Led::TURN_OFF_COMMAND);
            return;
        }
        securityLight.handle(isDark && isMotionPresent ? Led::TURN_ON_COMMAND : Led::TURN_OFF_COMMAND);
    }

public:
    OutdoorSecurityLightController()
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, DEVICE_EVENT_DELAY_IN_MILLISECONDS),
          i2cBus(),
          lightSensor(i2cBus, LIGHT_SENSOR_SOURCE_ID, LIGHT_SENSOR_I2C_ADDRESS, DARKNESS_THRESHOLD_IN_LUX, this),
          motionSensor(MOTION_SENSOR_PIN, this),
          securityLight(SECURITY_LED_PIN, SECURITY_LED_INITIAL_STATE, this),
          isDark(INITIAL_IS_DARK),
          isMotionPresent(INITIAL_IS_MOTION_PRESENT)
    {
    }

    bool start() {
        const I2cStatus busStatus = i2cBus.start(OUTDOOR_SECURITY_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[OutdoorSecurityLightController] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!lightSensor.start()) {
            Serial.printf("[OutdoorSecurityLightController] BH1750 startup failed (status %u).\n",
                          static_cast<unsigned int>(lightSensor.getLastI2cResult().status));
            return false;
        }

        // Configure fault thresholds; the current PIR adapter does not report read failures.
        lightSensor.setFaultThreshold(SENSOR_FAULT_THRESHOLD);
        motionSensor.setFaultThreshold(SENSOR_FAULT_THRESHOLD);

        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendSensorToScheduler(&lightSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) ||
            appendSensorToTriggeringScheduler(&motionSensor,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              CHANGE) == 0) {
            rollbackSensorRegistrations();
            Serial.println("[OutdoorSecurityLightController] Required sensor scheduler registration failed.");
            return false;
        }

        const bool engineStarted = initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH);
        if (engineStarted) {
            Serial.println("[OutdoorSecurityLightController] Ready.");
        } else {
            rollbackSensorRegistrations();
        }
        return engineStarted;
    }

    /**
     * @brief Handles light, motion, fault, and recovery events to control the security light.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        switch (event.identifier) {
            case DigitalLightIntensitySensor::LIGHT_ABSENT_EVENT_IDENTIFIER:
                isDark = true;
                Serial.printf("[OutdoorSecurityLightController] Ambient light: %.1f lux (dark).\n",
                              lightSensor.getIlluminanceInLux());
                break;
            case DigitalLightIntensitySensor::LIGHT_DETECTED_EVENT_IDENTIFIER:
                isDark = false;
                Serial.printf("[OutdoorSecurityLightController] Ambient light: %.1f lux (bright).\n",
                              lightSensor.getIlluminanceInLux());
                break;
            case PassiveInfraredSensor::MOTION_DETECTED_EVENT_IDENTIFIER:
                isMotionPresent = true;
                Serial.println("[OutdoorSecurityLightController] Motion detected.");
                break;
            case PassiveInfraredSensor::MOTION_STOPPED_EVENT_IDENTIFIER:
                isMotionPresent = false;
                Serial.println("[OutdoorSecurityLightController] Motion stopped.");
                break;
            case Sensor::SENSOR_FAULT_EVENT_IDENTIFIER:
                // React to sensor fault by tracking which sensor failed
                if (event.sourceId == LIGHT_SENSOR_SOURCE_ID) {
                    lightSensorFaulted = true;
                    Serial.println("[OutdoorSecurityLightController] BH1750 sensor faulted.");
                } else if (event.sourceId == MOTION_SENSOR_PIN) {
                    motionSensorFaulted = true;
                    Serial.println("[OutdoorSecurityLightController] PIR sensor faulted.");
                }
                break;
            case Sensor::SENSOR_RECOVERED_EVENT_IDENTIFIER:
                // React to sensor recovery by clearing fault state
                if (event.sourceId == LIGHT_SENSOR_SOURCE_ID) {
                    lightSensorFaulted = false;
                    Serial.println("[OutdoorSecurityLightController] BH1750 sensor recovered.");
                } else if (event.sourceId == MOTION_SENSOR_PIN) {
                    motionSensorFaulted = false;
                    Serial.println("[OutdoorSecurityLightController] PIR sensor recovered.");
                }
                break;
            default:
                return;
        }
        updateSecurityLight();
    }
};

static OutdoorSecurityLightController* outdoorSecurityApplication = nullptr;

void setup() {
    Serial.begin(115200);
    Device::setFirmwareVersion("OSL-101 FW 1.0.0");
    outdoorSecurityApplication = new OutdoorSecurityLightController();
    if (!outdoorSecurityApplication->start()) {
        Serial.println("[OutdoorSecurityLightController] Startup failed; asynchronous control was not started.");
    }
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and light control asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
