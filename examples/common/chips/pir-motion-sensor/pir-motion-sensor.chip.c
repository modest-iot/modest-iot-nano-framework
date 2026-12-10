/**
 * @file pir-motion-sensor.chip.c
 * @brief Implements a controllable digital-output PIR sensor simulator.
 * @details The motion control drives the sensor output HIGH when motion is
 *          present and LOW otherwise; it does not model infrared detection.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

/**
 * @brief Holds the output pin, control, and refresh timer for the simulator.
 */
typedef struct {
    pin_t outputPin; ///< Digital signal connected to the ESP32 motion input.
    uint32_t motionControl; ///< Interactive control selecting the simulated motion state.
    timer_t refreshTimer; ///< Timer that applies control changes to the output pin.
} PirMotionSensorState;

enum {
    PIR_MOTION_SENSOR_NOT_DETECTED = 0,
    PIR_MOTION_SENSOR_DETECTED = 1,
    PIR_MOTION_SENSOR_OUTPUT_REFRESH_INTERVAL_IN_MICROSECONDS = 10000,
};

static const char PIR_MOTION_SENSOR_OUTPUT_PIN_NAME[] = "OUT";
static const char PIR_MOTION_SENSOR_MOTION_CONTROL_NAME[] = "motion";

/**
 * @brief Applies the selected motion state to the simulated output pin.
 * @param userData Pointer to the state initialized by `chip_init`.
 */
static void updatePirMotionSensorOutput(void* userData) {
    PirMotionSensorState* sensor = (PirMotionSensorState*)userData;
    const bool motionDetected = attr_read(sensor->motionControl) == PIR_MOTION_SENSOR_DETECTED;
    pin_write(sensor->outputPin, motionDetected ? HIGH : LOW);
}

/**
 * @brief Initializes the output pin and interactive motion control.
 */
void chip_init(void) {
    PirMotionSensorState* pirMotionSensor = (PirMotionSensorState*)calloc(1, sizeof(PirMotionSensorState));
    if (pirMotionSensor == NULL) {
        return;
    }

    pirMotionSensor->outputPin = pin_init(PIR_MOTION_SENSOR_OUTPUT_PIN_NAME, OUTPUT);
    pirMotionSensor->motionControl = attr_init(
        PIR_MOTION_SENSOR_MOTION_CONTROL_NAME, PIR_MOTION_SENSOR_NOT_DETECTED);
    pirMotionSensor->refreshTimer = timer_init(&(timer_config_t){
        .callback = updatePirMotionSensorOutput,
        .user_data = pirMotionSensor,
    });

    updatePirMotionSensorOutput(pirMotionSensor);
    timer_start(
        pirMotionSensor->refreshTimer,
        PIR_MOTION_SENSOR_OUTPUT_REFRESH_INTERVAL_IN_MICROSECONDS,
        true);
}
