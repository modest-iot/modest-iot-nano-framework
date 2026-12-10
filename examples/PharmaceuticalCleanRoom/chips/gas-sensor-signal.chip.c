/**
 * @file gas-sensor-signal.chip.c
 * @brief Implements controllable analog and digital gas-sensor outputs for Wokwi.
 * @details The digital output is active low to match the configured framework GasSensor
 *          polarity for a typical MQ-2 comparator module. This signal-only model does not
 *          emulate gas chemistry or MQ calibration.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>

/** @brief Runtime pins and control for the gas-sensor signal model. */
typedef struct {
    pin_t analogOutputPin; ///< Fixed analog level read by the GasSensor ADC input.
    pin_t digitalOutputPin; ///< Active-low gas-threshold output.
    uint32_t detectionControl; ///< Wokwi control indicating gas-threshold detection.
    timer_t refreshTimer; ///< Timer that applies the current control value.
} GasSensorSignalSimulatorState;

static const char GAS_SENSOR_SIMULATOR_ANALOG_OUTPUT_PIN_NAME[] = "AO";
static const char GAS_SENSOR_SIMULATOR_DIGITAL_OUTPUT_PIN_NAME[] = "DO";
static const char GAS_SENSOR_SIMULATOR_DETECTION_CONTROL_NAME[] = "gasDetected";
static const float GAS_SENSOR_SIMULATOR_ANALOG_OUTPUT_VOLTAGE = 1.0f;
static const float GAS_SENSOR_SIMULATOR_DETECTION_THRESHOLD = 0.5f;
static const uint32_t GAS_SENSOR_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS = 10000;
static const bool GAS_SENSOR_SIMULATOR_CLEAN_AIR_OUTPUT_LEVEL = true;
static const bool GAS_SENSOR_SIMULATOR_GAS_DETECTED_OUTPUT_LEVEL = false;

static GasSensorSignalSimulatorState gasSensorSignalSimulator;

/** @brief Drives analog voltage and an active-low digital detection output. */
static void updateGasSensorOutputs(void* userData) {
    GasSensorSignalSimulatorState* simulator = (GasSensorSignalSimulatorState*)userData;
    const float detectionControl = attr_read_float(simulator->detectionControl);
    const bool gasDetected = detectionControl >= GAS_SENSOR_SIMULATOR_DETECTION_THRESHOLD;
    pin_dac_write(simulator->analogOutputPin, GAS_SENSOR_SIMULATOR_ANALOG_OUTPUT_VOLTAGE);
    pin_write(simulator->digitalOutputPin, gasDetected
        ? GAS_SENSOR_SIMULATOR_GAS_DETECTED_OUTPUT_LEVEL
        : GAS_SENSOR_SIMULATOR_CLEAN_AIR_OUTPUT_LEVEL);
}

/** @brief Initializes the simulator pins, control, and periodic output refresh. */
void chip_init(void) {
    gasSensorSignalSimulator.analogOutputPin =
        pin_init(GAS_SENSOR_SIMULATOR_ANALOG_OUTPUT_PIN_NAME, ANALOG);
    gasSensorSignalSimulator.digitalOutputPin =
        pin_init(GAS_SENSOR_SIMULATOR_DIGITAL_OUTPUT_PIN_NAME, OUTPUT);
    gasSensorSignalSimulator.detectionControl = attr_init_float(
        GAS_SENSOR_SIMULATOR_DETECTION_CONTROL_NAME, 0.0f);
    gasSensorSignalSimulator.refreshTimer = timer_init(&(timer_config_t){
        .callback = updateGasSensorOutputs,
        .user_data = &gasSensorSignalSimulator,
    });
    updateGasSensorOutputs(&gasSensorSignalSimulator);
    timer_start(gasSensorSignalSimulator.refreshTimer,
                GAS_SENSOR_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS, true);
}