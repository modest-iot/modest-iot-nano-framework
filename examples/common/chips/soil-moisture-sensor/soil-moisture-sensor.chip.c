/**
 * @file soil-moisture-sensor.chip.c
 * @brief Implements a Wokwi analog soil-moisture signal model with a voltage control.
 * @details The interactive control sets the sensor's analog output voltage from
 *          0 V to 3.3 V, which is connected to the ESP32's ADC input. Each chip
 *          instance owns its pins, control, and refresh timer.
 */

#include "wokwi-api.h"
#include <stdint.h>
#include <stdlib.h>

/**
 * @brief Holds the analog output pin, control, and refresh timer.
 */
typedef struct {
    pin_t analogOutputPin; ///< Analog voltage output connected to the ESP32 ADC.
    uint32_t outputVoltageControl; ///< Interactive sensor output voltage in volts.
    timer_t refreshTimer; ///< Timer that applies control changes during simulation.
} SoilMoistureSensorSimulatorState;

enum {
    SOIL_MOISTURE_SENSOR_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS = 10000,
};

static const char SOIL_MOISTURE_SENSOR_SIMULATOR_OUTPUT_PIN_NAME[] = "AO";
static const char SOIL_MOISTURE_SENSOR_SIMULATOR_VOLTAGE_CONTROL_NAME[] = "outputVoltage";
static const float SOIL_MOISTURE_SENSOR_SIMULATOR_MINIMUM_OUTPUT_VOLTAGE = 0.0f;
static const float SOIL_MOISTURE_SENSOR_SIMULATOR_MAXIMUM_OUTPUT_VOLTAGE = 3.3f;
static const float SOIL_MOISTURE_SENSOR_SIMULATOR_DEFAULT_OUTPUT_VOLTAGE = 2.5f;

/**
 * @brief Drives the configured sensor voltage onto the analog output pin.
 * @param userData Pointer to the simulator state initialized by `chip_init`.
 */
static void updateAnalogOutput(void* userData) {
    SoilMoistureSensorSimulatorState* simulator = (SoilMoistureSensorSimulatorState*)userData;
    float outputVoltage = attr_read_float(simulator->outputVoltageControl);
    if (outputVoltage < SOIL_MOISTURE_SENSOR_SIMULATOR_MINIMUM_OUTPUT_VOLTAGE) {
        outputVoltage = SOIL_MOISTURE_SENSOR_SIMULATOR_MINIMUM_OUTPUT_VOLTAGE;
    } else if (outputVoltage > SOIL_MOISTURE_SENSOR_SIMULATOR_MAXIMUM_OUTPUT_VOLTAGE) {
        outputVoltage = SOIL_MOISTURE_SENSOR_SIMULATOR_MAXIMUM_OUTPUT_VOLTAGE;
    }
    pin_dac_write(simulator->analogOutputPin, outputVoltage);
}

/**
 * @brief Allocates and initializes this instance's analog output and voltage control.
 */
void chip_init(void) {
    SoilMoistureSensorSimulatorState* simulator =
        (SoilMoistureSensorSimulatorState*)calloc(1, sizeof(SoilMoistureSensorSimulatorState));
    if (simulator == NULL) {
        return;
    }

    simulator->analogOutputPin =
        pin_init(SOIL_MOISTURE_SENSOR_SIMULATOR_OUTPUT_PIN_NAME, ANALOG);
    simulator->outputVoltageControl = attr_init_float(
        SOIL_MOISTURE_SENSOR_SIMULATOR_VOLTAGE_CONTROL_NAME,
        SOIL_MOISTURE_SENSOR_SIMULATOR_DEFAULT_OUTPUT_VOLTAGE);
    simulator->refreshTimer = timer_init(&(timer_config_t){
        .callback = updateAnalogOutput,
        .user_data = simulator,
    });

    updateAnalogOutput(simulator);
    timer_start(
        simulator->refreshTimer,
        SOIL_MOISTURE_SENSOR_SIMULATOR_REFRESH_INTERVAL_IN_MICROSECONDS,
        true);
}
