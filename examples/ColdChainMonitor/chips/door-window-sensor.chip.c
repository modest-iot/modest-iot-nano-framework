/**
 * @file door-window-sensor.chip.c
 * @brief Implements a Wokwi door/window reed sensor with an interactive state control.
 * @details The chip drives LOW while the door is closed and HIGH while it is open,
 *          matching the logic levels consumed by the ColdChainMonitor sketch.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-29
 * @version 1.0
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Holds the pin, control, and timer handles for the simulated sensor.
 */
typedef struct {
    pin_t outputPin; ///< Digital output connected to the ESP32 door input.
    uint32_t doorOpenControl; ///< Interactive attribute selecting open or closed state.
    timer_t refreshTimer; ///< Timer that applies control changes to the output pin.
} DoorWindowSensorState;

enum {
    DOOR_WINDOW_SENSOR_DOOR_CLOSED = 0,
    DOOR_WINDOW_SENSOR_DOOR_OPEN = 1,
    DOOR_WINDOW_SENSOR_OUTPUT_REFRESH_INTERVAL_IN_MICROSECONDS = 10000,
};

static const char DOOR_WINDOW_SENSOR_OUTPUT_PIN_NAME[] = "OUT";
static const char DOOR_WINDOW_SENSOR_DOOR_OPEN_CONTROL_NAME[] = "doorOpen";

static DoorWindowSensorState doorWindowSensor;

/**
 * @brief Applies the selected door state to the simulated sensor output.
 * @param userData Pointer to the state initialized by `chip_init`.
 */
static void updateDoorWindowSensorOutput(void* userData) {
    DoorWindowSensorState* sensor = (DoorWindowSensorState*)userData;
    const bool doorIsOpen = attr_read(sensor->doorOpenControl) == DOOR_WINDOW_SENSOR_DOOR_OPEN;
    pin_write(sensor->outputPin, doorIsOpen ? HIGH : LOW);
}

/**
 * @brief Initializes the output pin and periodically applies interactive control changes.
 */
void chip_init(void) {
    doorWindowSensor.outputPin = pin_init(DOOR_WINDOW_SENSOR_OUTPUT_PIN_NAME, OUTPUT);
    doorWindowSensor.doorOpenControl = attr_init(
        DOOR_WINDOW_SENSOR_DOOR_OPEN_CONTROL_NAME, DOOR_WINDOW_SENSOR_DOOR_CLOSED);
    doorWindowSensor.refreshTimer = timer_init(&(timer_config_t){
        .callback = updateDoorWindowSensorOutput,
        .user_data = &doorWindowSensor,
    });

    updateDoorWindowSensorOutput(&doorWindowSensor);
    timer_start(
        doorWindowSensor.refreshTimer,
        DOOR_WINDOW_SENSOR_OUTPUT_REFRESH_INTERVAL_IN_MICROSECONDS,
        true);
}
