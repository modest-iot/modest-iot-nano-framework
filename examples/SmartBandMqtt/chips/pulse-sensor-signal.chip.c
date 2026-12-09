/**
 * @file pulse-sensor-signal.chip.c
 * @brief Provides a controllable analog pulse waveform for SmartBandMqtt Wokwi tests.
 * @details Holds a low baseline before emitting periodic triangular pulses so the
 *          PulseSensor can establish its adaptive threshold before beat detection.
 */

#include "wokwi-api.h"
#include <stdint.h>

/**
 * @brief Runtime state for the simulated pulse-sensor analog output.
 */
typedef struct {
    pin_t analogOutputPin; ///< Analog waveform output connected to the ESP32 ADC input.
    uint32_t beatIntervalControl; ///< Interactive interval between simulated beats in milliseconds.
    timer_t waveformTimer; ///< Timer that updates the analog output.
    uint64_t startedAtNanoseconds; ///< Simulation timestamp used to calculate waveform phase.
} PulseSensorSignalState;

enum {
    PULSE_SENSOR_SIGNAL_TIMER_INTERVAL_IN_MICROSECONDS = 5000,
    PULSE_SENSOR_SIGNAL_NANOSECONDS_PER_MILLISECOND = 1000000,
    PULSE_SENSOR_SIGNAL_INITIAL_BASELINE_DURATION_IN_MILLISECONDS = 1000,
    PULSE_SENSOR_SIGNAL_PULSE_DURATION_IN_MILLISECONDS = 100,
    PULSE_SENSOR_SIGNAL_RISING_EDGE_DURATION_IN_MILLISECONDS = 40,
};

static const float PULSE_SENSOR_SIGNAL_DEFAULT_BEAT_INTERVAL_IN_MILLISECONDS = 1000.0f;
static const float PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE = 0.25f;
static const float PULSE_SENSOR_SIGNAL_PEAK_VOLTAGE = 2.5f;
static const float PULSE_SENSOR_SIGNAL_ZERO_FRACTION = 0.0f;
static const char PULSE_SENSOR_SIGNAL_OUTPUT_PIN_NAME[] = "OUT";
static const char PULSE_SENSOR_SIGNAL_BEAT_INTERVAL_CONTROL_NAME[] = "beatIntervalMilliseconds";

static PulseSensorSignalState pulseSensorSignal;

/**
 * @brief Writes the baseline or the current point on a triangular analog pulse.
 * @param userData Pointer to the pulse signal runtime state.
 */
static void updatePulseSignal(void* userData) {
    PulseSensorSignalState* state = (PulseSensorSignalState*)userData;
    const uint64_t elapsedMilliseconds =
        (get_sim_nanos() - state->startedAtNanoseconds) /
        PULSE_SENSOR_SIGNAL_NANOSECONDS_PER_MILLISECOND;

    if (elapsedMilliseconds < PULSE_SENSOR_SIGNAL_INITIAL_BASELINE_DURATION_IN_MILLISECONDS) {
        pin_dac_write(state->analogOutputPin, PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE);
        return;
    }

    const uint32_t beatIntervalInMilliseconds = (uint32_t)attr_read_float(state->beatIntervalControl);
    if (beatIntervalInMilliseconds == 0) {
        pin_dac_write(state->analogOutputPin, PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE);
        return;
    }

    const uint64_t waveformElapsedMilliseconds =
        elapsedMilliseconds - PULSE_SENSOR_SIGNAL_INITIAL_BASELINE_DURATION_IN_MILLISECONDS;
    const uint32_t pulsePhaseInMilliseconds =
        (uint32_t)(waveformElapsedMilliseconds % beatIntervalInMilliseconds);
    float pulseFraction = PULSE_SENSOR_SIGNAL_ZERO_FRACTION;

    if (pulsePhaseInMilliseconds < PULSE_SENSOR_SIGNAL_PULSE_DURATION_IN_MILLISECONDS) {
        if (pulsePhaseInMilliseconds < PULSE_SENSOR_SIGNAL_RISING_EDGE_DURATION_IN_MILLISECONDS) {
            pulseFraction = (float)pulsePhaseInMilliseconds /
                PULSE_SENSOR_SIGNAL_RISING_EDGE_DURATION_IN_MILLISECONDS;
        } else {
            pulseFraction = (float)(PULSE_SENSOR_SIGNAL_PULSE_DURATION_IN_MILLISECONDS - pulsePhaseInMilliseconds) /
                (PULSE_SENSOR_SIGNAL_PULSE_DURATION_IN_MILLISECONDS -
                 PULSE_SENSOR_SIGNAL_RISING_EDGE_DURATION_IN_MILLISECONDS);
        }
    }

    const float voltage = PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE +
        (PULSE_SENSOR_SIGNAL_PEAK_VOLTAGE - PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE) * pulseFraction;
    pin_dac_write(state->analogOutputPin, voltage);
}

/**
 * @brief Initializes the analog output, interactive beat interval, and waveform timer.
 */
void chip_init(void) {
    pulseSensorSignal.analogOutputPin = pin_init(PULSE_SENSOR_SIGNAL_OUTPUT_PIN_NAME, ANALOG);
    pulseSensorSignal.beatIntervalControl = attr_init_float(
        PULSE_SENSOR_SIGNAL_BEAT_INTERVAL_CONTROL_NAME,
        PULSE_SENSOR_SIGNAL_DEFAULT_BEAT_INTERVAL_IN_MILLISECONDS);
    pulseSensorSignal.startedAtNanoseconds = get_sim_nanos();
    pin_dac_write(pulseSensorSignal.analogOutputPin, PULSE_SENSOR_SIGNAL_BASELINE_VOLTAGE);

    const timer_config_t timerConfiguration = {
        .callback = updatePulseSignal,
        .user_data = &pulseSensorSignal,
    };
    pulseSensorSignal.waveformTimer = timer_init(&timerConfiguration);
    timer_start(pulseSensorSignal.waveformTimer,
                PULSE_SENSOR_SIGNAL_TIMER_INTERVAL_IN_MICROSECONDS, true);
}
