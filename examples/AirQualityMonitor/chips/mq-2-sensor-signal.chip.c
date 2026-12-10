/**
 * @file mq-2-sensor-signal.chip.c
 * @brief Provides controllable analog and digital MQ-2-style signals for Wokwi.
 * @details The analog voltage drives the ESP32 ADC input used by GasSensor. The
 *          digital output is a separately controllable active-high threshold signal;
 *          neither output models MQ-2 chemistry, warm-up, or calibrated concentration.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Holds the simulator pins, controls, and refresh timer.
 */
typedef struct {
    pin_t analogOutputPin; ///< Controllable analog voltage connected to the ADC input.
    pin_t digitalOutputPin; ///< Active-high threshold signal connected to the digital input.
    uint32_t analogVoltageControl; ///< Attribute containing the analog output voltage in volts.
    uint32_t digitalDetectionControl; ///< Attribute containing the digital detection state.
    timer_t refreshTimer; ///< Timer that applies changed controls to the output pins.
} Mq2SensorSignalSimulatorState;

enum {
    MQ2_SENSOR_SIGNAL_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS = 10000,
};

static const char MQ2_SENSOR_SIGNAL_SIMULATOR_ANALOG_PIN_NAME[] = "AO";
static const char MQ2_SENSOR_SIGNAL_SIMULATOR_DIGITAL_PIN_NAME[] = "DO";
static const char MQ2_SENSOR_SIGNAL_SIMULATOR_ANALOG_CONTROL_NAME[] = "outputVoltage";
static const char MQ2_SENSOR_SIGNAL_SIMULATOR_DIGITAL_CONTROL_NAME[] = "gasDetected";
static const float MQ2_SENSOR_SIGNAL_SIMULATOR_MINIMUM_VOLTAGE = 0.0f;
static const float MQ2_SENSOR_SIGNAL_SIMULATOR_MAXIMUM_VOLTAGE = 3.3f;
static const float MQ2_SENSOR_SIGNAL_SIMULATOR_DEFAULT_VOLTAGE = 1.0f;
static const float MQ2_SENSOR_SIGNAL_SIMULATOR_DETECTION_THRESHOLD = 0.5f;
static const float MQ2_SENSOR_SIGNAL_SIMULATOR_INACTIVE_DETECTION_CONTROL_LEVEL = 0.0f;

static Mq2SensorSignalSimulatorState mq2SensorSignalSimulator;

/**
 * @brief Applies the scenario-controlled voltage and threshold state to the pins.
 * @param userData Pointer to simulator state initialized by @ref chip_init.
 */
static void updateSensorSignals(void* userData) {
    Mq2SensorSignalSimulatorState* const simulator = (Mq2SensorSignalSimulatorState*)userData;
    float analogVoltage = attr_read_float(simulator->analogVoltageControl);
    if (analogVoltage < MQ2_SENSOR_SIGNAL_SIMULATOR_MINIMUM_VOLTAGE) {
        analogVoltage = MQ2_SENSOR_SIGNAL_SIMULATOR_MINIMUM_VOLTAGE;
    } else if (analogVoltage > MQ2_SENSOR_SIGNAL_SIMULATOR_MAXIMUM_VOLTAGE) {
        analogVoltage = MQ2_SENSOR_SIGNAL_SIMULATOR_MAXIMUM_VOLTAGE;
    }

    const bool gasDetected = attr_read_float(simulator->digitalDetectionControl) >=
                             MQ2_SENSOR_SIGNAL_SIMULATOR_DETECTION_THRESHOLD;
    pin_dac_write(simulator->analogOutputPin, analogVoltage);
    pin_write(simulator->digitalOutputPin, gasDetected ? HIGH : LOW);
}

/** @brief Initializes the analog and digital signal outputs and their controls. */
void chip_init(void) {
    mq2SensorSignalSimulator.analogOutputPin =
        pin_init(MQ2_SENSOR_SIGNAL_SIMULATOR_ANALOG_PIN_NAME, ANALOG);
    mq2SensorSignalSimulator.digitalOutputPin =
        pin_init(MQ2_SENSOR_SIGNAL_SIMULATOR_DIGITAL_PIN_NAME, OUTPUT_LOW);
    mq2SensorSignalSimulator.analogVoltageControl = attr_init_float(
        MQ2_SENSOR_SIGNAL_SIMULATOR_ANALOG_CONTROL_NAME,
        MQ2_SENSOR_SIGNAL_SIMULATOR_DEFAULT_VOLTAGE);
    mq2SensorSignalSimulator.digitalDetectionControl = attr_init_float(
        MQ2_SENSOR_SIGNAL_SIMULATOR_DIGITAL_CONTROL_NAME,
        MQ2_SENSOR_SIGNAL_SIMULATOR_INACTIVE_DETECTION_CONTROL_LEVEL);

    const timer_config_t timerConfiguration = {
        .callback = updateSensorSignals,
        .user_data = &mq2SensorSignalSimulator,
    };
    mq2SensorSignalSimulator.refreshTimer = timer_init(&timerConfiguration);

    updateSensorSignals(&mq2SensorSignalSimulator);
    timer_start(mq2SensorSignalSimulator.refreshTimer,
                MQ2_SENSOR_SIGNAL_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS,
                true);
}
