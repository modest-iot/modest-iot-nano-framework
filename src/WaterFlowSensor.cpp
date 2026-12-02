/**
 * @file WaterFlowSensor.cpp
 * @brief Implements ISR pulse counting and periodic water flow rate measurement.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-09
 * @version 1.0
 */

#include "WaterFlowSensor.h"
#include <cmath>

WaterFlowSensor::WaterFlowSensor(const int signalGpioPin, EventHandler* parentHandler)
    : Sensor(signalGpioPin, parentHandler),
      pulseCount(0),
      cachedFlowRateInLitersPerMinute(INITIAL_CACHED_FLOW_RATE_IN_LITERS_PER_MINUTE),
      lastNotifiedFlowRateInLitersPerMinute(INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE),
      lastPulseCount(0) {
    pinMode(pin, INPUT_PULLUP);
    attachInterruptArg(static_cast<uint8_t>(pin), handlePulseInterrupt, this, RISING);
}

WaterFlowSensor::~WaterFlowSensor() {
    detachInterrupt(static_cast<uint8_t>(pin));
}

void IRAM_ATTR WaterFlowSensor::handlePulseInterrupt(void* sensorContext) {
    if (sensorContext == nullptr) {
        return;
    }

    auto* const sensor = static_cast<WaterFlowSensor*>(sensorContext);
    portENTER_CRITICAL_ISR(&sensor->pulseCountMux);
    ++sensor->pulseCount;
    portEXIT_CRITICAL_ISR(&sensor->pulseCountMux);
}

void WaterFlowSensor::processEvent(Event& event) {
    if (event.identifier == MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) {
        uint32_t deltaPulses;
        portENTER_CRITICAL(&pulseCountMux);
        const uint32_t currentPulseCount = pulseCount;
        deltaPulses = currentPulseCount - lastPulseCount;
        lastPulseCount = currentPulseCount;
        portEXIT_CRITICAL(&pulseCountMux);

        // Convert to liters per minute using the nominal YF-S201 calibration.
        const float samplingIntervalSeconds = static_cast<float>(getDefaultSamplingIntervalInMilliseconds()) / MILLISECONDS_PER_SECOND;
        cachedFlowRateInLitersPerMinute = static_cast<float>(deltaPulses) / samplingIntervalSeconds
                                          * SECONDS_PER_MINUTE / YF_S201_PULSES_PER_LITER;

        if (std::fabs(cachedFlowRateInLitersPerMinute - lastNotifiedFlowRateInLitersPerMinute) > FLOW_RATE_CHANGE_EPSILON) {
            lastNotifiedFlowRateInLitersPerMinute = cachedFlowRateInLitersPerMinute;
            reportReadSuccess(event);
            event = Event(DATA_READ_EVENT_IDENTIFIER, pin);
            return;
        }

        reportReadSuccess(event);
        event.identifier = PROPAGATION_SUPPRESSION_IDENTIFIER;
    }
}

uint32_t WaterFlowSensor::getDefaultSamplingIntervalInMilliseconds() const {
    return DEFAULT_SAMPLING_INTERVAL_IN_MILLISECONDS;
}

uint32_t WaterFlowSensor::getMinimalSamplingIntervalInMilliseconds() const {
    return MINIMUM_SAMPLING_INTERVAL_IN_MILLISECONDS;
}

float WaterFlowSensor::getFlowRateInLitersPerMinute() const {
    return cachedFlowRateInLitersPerMinute;
}

void WaterFlowSensor::resetPulseCount() {
    portENTER_CRITICAL(&pulseCountMux);
    pulseCount = 0;
    lastPulseCount = 0;
    portEXIT_CRITICAL(&pulseCountMux);
    cachedFlowRateInLitersPerMinute = INITIAL_CACHED_FLOW_RATE_IN_LITERS_PER_MINUTE;
    lastNotifiedFlowRateInLitersPerMinute = INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE;
}
