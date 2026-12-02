#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for the WaterFlowSensor component.
 *
 * Validates flow rate calculation, pulse counting, and reset behavior.
 */

#include "Arduino.h"
#include "Event.h"
#include "Sensor.h"
#include "WaterFlowSensor.h"
#include <cassert>
#include <cstdio>

namespace {

// Test subclass that exposes protected members for testing
class TestableWaterFlowSensor : public WaterFlowSensor {
public:
    using WaterFlowSensor::WaterFlowSensor;
    using WaterFlowSensor::pulseCount;
    using WaterFlowSensor::cachedFlowRateInLitersPerMinute;
    using WaterFlowSensor::lastNotifiedFlowRateInLitersPerMinute;
    using WaterFlowSensor::processEvent;
    using WaterFlowSensor::PROPAGATION_SUPPRESSION_IDENTIFIER;
    using WaterFlowSensor::INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE;

    /** @brief Test-only reset that clears all internal state. */
    void resetPulseCount() {
        pulseCount = 0;
        cachedFlowRateInLitersPerMinute = 0.0f;
        lastNotifiedFlowRateInLitersPerMinute = INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE;
    }
};

} // namespace

int main() {
    std::printf("Running WaterFlowSensor tests...\n");

    // Test 1: Constructor initializes state correctly
    {
        WaterFlowSensor sensor(4);
        assert(sensor.getFlowRateInLitersPerMinute() == 0.0f);
        assert(sensor.getSamplingIntervalInMilliseconds() == 1000);
        assert(sensor.getEffectiveMinimalSamplingIntervalInMilliseconds() == 200);
        std::printf("  [PASS] Constructor initializes state correctly\n");
    }

    // Test 2: Per-instance rising-edge interrupts count calibrated YF-S201 pulses
    {
        TestableWaterFlowSensor sensor(4);
        TestableWaterFlowSensor secondSensor(5);
        assert(fakeInterruptHandlersArg[4] != nullptr);
        assert(fakeInterruptHandlersArg[5] != nullptr);
        assert(fakeInterruptModes[4] == RISING);
        assert(fakeInterruptModes[5] == RISING);

        for (int pulse = 0; pulse < 75; ++pulse) {
            fakeInterruptHandlersArg[4](fakeInterruptArgs[4]);
        }
        for (int pulse = 0; pulse < 150; ++pulse) {
            fakeInterruptHandlersArg[5](fakeInterruptArgs[5]);
        }

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        Event secondEvent(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        secondSensor.processEvent(secondEvent);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(secondEvent.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        const float actual = sensor.getFlowRateInLitersPerMinute();
        const float secondActual = secondSensor.getFlowRateInLitersPerMinute();
        assert(actual > 9.99f && actual < 10.01f);
        assert(secondActual > 19.99f && secondActual < 20.01f);
        std::printf("  [PASS] Per-instance rising-edge interrupts count calibrated YF-S201 pulses\n");
    }
    assert(fakeInterruptHandlersArg[4] == nullptr);
    assert(fakeInterruptHandlersArg[5] == nullptr);

    // Test 3: Flow rate calculation from pulse count
    {
        TestableWaterFlowSensor sensor(4);

        // Simulate 75 pulses in 1 second (75 pulses/s * 60 / 450 pulses/L = 10 L/min).
        sensor.pulseCount = 75;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(event.sourceId == 4); // sourceId should be the pin number
        // 75 pulses / 1s * 60s/min / 450 pulses/L = 10 L/min.
        const float expected = 10.0f;
        const float actual = sensor.getFlowRateInLitersPerMinute();
        assert(actual > expected - 0.01f && actual < expected + 0.01f);
        std::printf("  [PASS] Flow rate calculation from pulse count\n");
    }

    // Test 4: Zero flow rate when no pulses
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 0;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(sensor.getFlowRateInLitersPerMinute() == 0.0f);
        std::printf("  [PASS] Zero flow rate when no pulses\n");
    }

    // Test 5: Delta pulse calculation
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 150;  // Initial count: 20 L/min

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        // First call: delta = 150 pulses -> non-zero flow rate, emits event
        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(sensor.getFlowRateInLitersPerMinute() > 0.0f);

        // Now add 75 more pulses (225 - 150 = 75 delta).
        sensor.pulseCount = 225;

        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        const float expected = 10.0f;
        const float actual = sensor.getFlowRateInLitersPerMinute();
        assert(actual > expected - 0.01f && actual < expected + 0.01f);
        std::printf("  [PASS] Delta pulse calculation\n");
    }

    // Test 6: Reset pulse count
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 50;

        sensor.resetPulseCount();
        assert(sensor.pulseCount == 0);
        assert(sensor.cachedFlowRateInLitersPerMinute == 0.0f);
        assert(sensor.lastNotifiedFlowRateInLitersPerMinute == sensor.INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE);
        std::printf("  [PASS] Reset pulse count\n");
    }

    // Test 7: Emits standard DATA_READ_EVENT like other data-reading sensors
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 75;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(event.sourceId == 4); // sourceId is the pin, not the measured value
        std::printf("  [PASS] Emits standard DATA_READ_EVENT like other data-reading sensors\n");
    }

    // Test 8: Suppresses propagation when flow rate hasn't changed
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 75;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        // First read: value changes from -1.0 to 10.0 → emits event
        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);

        // Second read with same pulse count → delta is 0, flow rate is 0
        // 0 is different from 0.6 → emits event
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(sensor.getFlowRateInLitersPerMinute() == 0.0f);
        // 0 == 0 (within epsilon) → suppresses propagation
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == sensor.PROPAGATION_SUPPRESSION_IDENTIFIER);
        std::printf("  [PASS] Suppresses propagation when flow rate hasn't changed\n");
    }

    // Test 9: Reset clears lastNotifiedFlowRateInLitersPerMinute
    {
        TestableWaterFlowSensor sensor(4);
        sensor.pulseCount = 75;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);

        sensor.resetPulseCount();
        assert(sensor.cachedFlowRateInLitersPerMinute == 0.0f);
        assert(sensor.lastNotifiedFlowRateInLitersPerMinute == sensor.INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE);

        // After reset, a read of 0 should emit event again (lastNotifiedFlowRateInLitersPerMinute is INITIAL_LAST_NOTIFIED_FLOW_RATE_IN_LITERS_PER_MINUTE)
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        std::printf("  [PASS] Reset clears lastNotifiedFlowRateInLitersPerMinute\n");
    }

    std::printf("All WaterFlowSensor tests passed successfully!\n");
    return 0;
}
