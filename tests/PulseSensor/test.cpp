#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for the PulseSensor component.
 *
 * Validates BPM detection, signal sampling, and propagation suppression.
 */

#include "Arduino.h"
#include "Event.h"
#include "Sensor.h"
#include "PulseSensor.h"
#include "../../examples/BleVitalsTransmitter/TelemetrySnapshotCadence.h"
#include <cassert>
#include <cstdio>

namespace {
class EventCapture : public EventHandler {
public:
    Event lastEvent{-1};

    void on(Event event) override {
        lastEvent = event;
    }
};

class TestablePulseSensor : public PulseSensor {
public:
    using PulseSensor::PulseSensor;
    using PulseSensor::processEvent;
};
} // namespace

int main() {
    std::printf("Running PulseSensor tests...\n");

    // Test 1: Constructor initializes state correctly
    {
        TestablePulseSensor sensor(4);
        assert(sensor.getBeatsPerMinute() == 0);
        assert(sensor.getRawSignalValue() == 0);
        assert(sensor.getSamplingIntervalInMilliseconds() == 20);
        assert(sensor.getEffectiveMinimalSamplingIntervalInMilliseconds() == 10);
        std::printf("  [PASS] Constructor initializes state correctly\n");
    }

    // Test 2: No heartbeat detected with flat signal
    {
        TestablePulseSensor sensor(5);
        fakeAnalogRead[5] = 512; // Flat baseline

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == -1); // Suppressed
        assert(sensor.getBeatsPerMinute() == 0);
        assert(sensor.getRawSignalValue() == 512);
        std::printf("  [PASS] No heartbeat detected with flat signal\n");
    }

    // Test 3: The first heartbeat establishes the interval without emitting a BPM
    {
        TestablePulseSensor sensor(6);
        fakeMillis = 1000;

        // First sample: below threshold (512), establishes trough at 200
        fakeAnalogRead[6] = 200;
        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == -1); // Suppressed, establishes trough

        // The first detected beat has no previous beat to measure an interval from.
        fakeMillis = 1900;
        fakeAnalogRead[6] = 700; // Above threshold 512
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == -1); // Suppressed until the next beat
        assert(sensor.getBeatsPerMinute() == 0);
        std::printf("  [PASS] First heartbeat establishes the measurement interval\n");
    }

    // Test 4: BPM calculation on second beat
    {
        TestablePulseSensor sensor(7);
        fakeMillis = 1000;

        // Establish trough below threshold
        fakeAnalogRead[7] = 200;
        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        // First beat establishes a timestamp but does not produce a BPM.
        fakeMillis = 1900;
        fakeAnalogRead[7] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == -1);
        assert(sensor.getBeatsPerMinute() == 0);

        // Signal goes below threshold to reset searchForHeartbeat
        fakeMillis = 2000;
        fakeAnalogRead[7] = 200;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        // Second beat is measured from the first detected beat: 60000/900 = 66 BPM.
        fakeMillis = 2800;
        fakeAnalogRead[7] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(sensor.getBeatsPerMinute() == 66);
        std::printf("  [PASS] BPM calculation on second beat\n");
    }

    // Test 5: BPM outside physiological range is rejected (too fast)
    {
        TestablePulseSensor sensor(8);
        fakeMillis = 1000;

        // Establish trough below threshold
        fakeAnalogRead[8] = 200;
        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        // The first beat only initializes the beat interval.
        fakeMillis = 1200;
        fakeAnalogRead[8] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == -1);

        // A 400 ms interval produces 150 BPM, within the accepted range.
        fakeMillis = 1300;
        fakeAnalogRead[8] = 200;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        fakeMillis = 1600;
        fakeAnalogRead[8] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(sensor.getBeatsPerMinute() == 150);
        std::printf("  [PASS] BPM within physiological range is accepted\n");
    }

    // Test 6: Debounce prevents rapid re-triggering
    {
        TestablePulseSensor sensor(9);
        fakeMillis = 1000;

        // Establish trough below threshold
        fakeAnalogRead[9] = 200;
        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        // First spike initializes the beat interval and does not publish a BPM.
        fakeMillis = 1900;
        fakeAnalogRead[9] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        assert(event.identifier == -1);

        // Return below threshold, then spike again within the debounce window.
        fakeMillis = 2000;
        fakeAnalogRead[9] = 200;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        fakeMillis = 2100;
        fakeAnalogRead[9] = 700;
        event = Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);
        // Should be suppressed due to debounce
        assert(event.identifier == -1);
        std::printf("  [PASS] Debounce prevents rapid re-triggering\n");
    }

    // Test 7: Raw signal value is updated
    {
        TestablePulseSensor sensor(10);
        fakeAnalogRead[10] = 600;

        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(sensor.getRawSignalValue() == 600);
        std::printf("  [PASS] Raw signal value is updated\n");
    }

    // Test 8: Successful heartbeat events identify their source GPIO
    {
        EventCapture capture;
        PulseSensor sensor(11, &capture);
        fakeMillis = 1000;
        fakeAnalogRead[11] = 200;
        sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

        fakeMillis = 1900;
        fakeAnalogRead[11] = 700;
        sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

        fakeMillis = 2000;
        fakeAnalogRead[11] = 200;
        sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

        fakeMillis = 2800;
        fakeAnalogRead[11] = 700;
        sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

        assert(capture.lastEvent.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
        assert(capture.lastEvent.sourceId == 11);
        std::printf("  [PASS] Successful heartbeat events identify their source GPIO\n");
    }

    // Test 9: Fast sensor events are throttled to the telemetry snapshot cadence
    {
        constexpr uint32_t TELEMETRY_INTERVAL_IN_MILLISECONDS = 5000;
        TelemetrySnapshotCadence cadence(TELEMETRY_INTERVAL_IN_MILLISECONDS);
        assert(cadence.isDue(100));

        cadence.recordQueuedAt(100);
        assert(!cadence.isDue(5099));
        assert(cadence.isDue(5100));

        cadence.recordQueuedAt(UINT32_MAX - 2499);
        assert(!cadence.isDue(2499));
        assert(cadence.isDue(2500));
        std::printf("  [PASS] Fast sensor events are throttled to telemetry cadence\n");
    }

    std::printf("All PulseSensor tests passed successfully!\n");
    return 0;
}
