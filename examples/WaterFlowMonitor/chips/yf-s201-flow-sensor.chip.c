/**
 * @file yf-s201-flow-sensor.chip.c
 * @brief Implements a controllable YF-S201 flow-sensor signal source for Wokwi.
 * @details Drives a square-wave output so automation can exercise the water-flow
 *          sensor's physical rising-edge pulse-counting path.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Runtime state for the controllable digital pulse source.
 */
typedef struct {
    pin_t outputPin; ///< Digital signal connected to the ESP32 flow input.
    uint32_t frequencyControl; ///< Interactive frequency in pulses per second.
    timer_t controlTimer; ///< Timer that polls the control and advances the output waveform.
    uint64_t lastTransitionAtNanoseconds; ///< Simulation time of the previous output edge.
    bool outputIsHigh; ///< Current square-wave level.
} PulseGeneratorState;

enum {
    PULSE_GENERATOR_CONTROL_POLL_INTERVAL_IN_MICROSECONDS = 1000,
    PULSE_GENERATOR_HALF_CYCLE_MICROSECONDS_PER_HERTZ = 500000,
    PULSE_GENERATOR_NANOSECONDS_PER_MICROSECOND = 1000,
};

static const float PULSE_GENERATOR_ZERO_FREQUENCY_IN_HERTZ = 0.0f;
static const float PULSE_GENERATOR_HALF_CYCLE_ROUNDING_OFFSET = 0.5f;
static const char PULSE_GENERATOR_OUTPUT_PIN_NAME[] = "OUT";
static const char PULSE_GENERATOR_FREQUENCY_CONTROL_NAME[] = "frequencyHz";

static PulseGeneratorState pulseGenerator;

/**
 * @brief Polls the requested frequency and emits square-wave edges.
 * @param userData Pointer to the pulse-generator runtime state.
 */
static void updatePulseOutput(void* userData) {
    PulseGeneratorState* state = (PulseGeneratorState*)userData;
    const float frequencyInHertz = attr_read_float(state->frequencyControl);
    const uint64_t nowInNanoseconds = get_sim_nanos();

    if (frequencyInHertz <= PULSE_GENERATOR_ZERO_FREQUENCY_IN_HERTZ) {
        state->outputIsHigh = false;
        state->lastTransitionAtNanoseconds = nowInNanoseconds;
        pin_write(state->outputPin, LOW);
        return;
    }

    const uint64_t halfCycleDurationInNanoseconds =
        (uint64_t)((float)PULSE_GENERATOR_HALF_CYCLE_MICROSECONDS_PER_HERTZ /
                   frequencyInHertz * PULSE_GENERATOR_NANOSECONDS_PER_MICROSECOND +
                   PULSE_GENERATOR_HALF_CYCLE_ROUNDING_OFFSET);
    if (nowInNanoseconds - state->lastTransitionAtNanoseconds >= halfCycleDurationInNanoseconds) {
        state->lastTransitionAtNanoseconds = nowInNanoseconds;
        state->outputIsHigh = !state->outputIsHigh;
        pin_write(state->outputPin, state->outputIsHigh ? HIGH : LOW);
    }
}

/**
 * @brief Initializes the output pin, scenario control, and periodic control poll.
 */
void chip_init(void) {
    pulseGenerator.outputPin = pin_init(PULSE_GENERATOR_OUTPUT_PIN_NAME, OUTPUT_LOW);
    pulseGenerator.frequencyControl = attr_init_float(PULSE_GENERATOR_FREQUENCY_CONTROL_NAME,
                                                      PULSE_GENERATOR_ZERO_FREQUENCY_IN_HERTZ);
    pulseGenerator.lastTransitionAtNanoseconds = get_sim_nanos();
    pulseGenerator.outputIsHigh = false;
    pin_write(pulseGenerator.outputPin, LOW);

    const timer_config_t timerConfiguration = {
        .callback = updatePulseOutput,
        .user_data = &pulseGenerator,
    };
    pulseGenerator.controlTimer = timer_init(&timerConfiguration);
    timer_start(pulseGenerator.controlTimer, PULSE_GENERATOR_CONTROL_POLL_INTERVAL_IN_MICROSECONDS, true);
}