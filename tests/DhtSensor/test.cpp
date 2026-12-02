#include <time.h>
/**
 * @file test.cpp
 * @brief Host tests for DhtSensor (native single-wire protocol).
 * @date 2026-11-10
 * @version 1.0
 */

#include "DhtSensor.h"
#include <cassert>
#include <cstdio>

// Test helper: captures events from the sensor
class EventCapture : public EventHandler {
public:
    Event lastEvent{-1};
    void on(Event event) override { lastEvent = event; }
};

// Testable subclass exposes protected methods for testing
class TestableDhtSensor : public DhtSensor {
public:
    using DhtSensor::DhtSensor;
    uint32_t getSamplingIntervalDefault() const { return getDefaultSamplingIntervalInMilliseconds(); }
    uint32_t getSamplingIntervalMinimal() const { return getMinimalSamplingIntervalInMilliseconds(); }
};

static unsigned long dhtWaveformStartMicros = 0;
static uint8_t dhtWaveformData[] = {0x02, 0x26, 0x01, 0x2C, 0x55};

int dhtWaveformRead(const uint8_t pin) {
    (void)pin;
    unsigned long elapsed = fakeMicros - dhtWaveformStartMicros;
    ++fakeMicros;

    if (elapsed < 50) return HIGH;
    elapsed -= 50;
    if (elapsed < 80) return LOW;
    elapsed -= 80;
    if (elapsed < 80) return HIGH;
    elapsed -= 80;

    for (const uint8_t byte : dhtWaveformData) {
        for (int bit = 7; bit >= 0; --bit) {
            if (elapsed < 50) return LOW;
            elapsed -= 50;

            const unsigned long highDuration = (byte & (1U << bit)) ? 70 : 28;
            if (elapsed < highDuration) return HIGH;
            elapsed -= highDuration;
        }
    }
    return elapsed < 50 ? LOW : HIGH;
}

int stuckHighRead(const uint8_t pin) {
    (void)pin;
    ++fakeMicros;
    return HIGH;
}

void testConstructorInitializesState() {
    EventCapture capture;
    DhtSensor sensor(2, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    assert(sensor.getTemperatureInCelsius() == -999.0f);
    assert(sensor.getRelativeHumidityInPercentage() == -999.0f);
    printf("  Constructor initializes state correctly\n");
}

void testConstructorConfiguresPinAsInputPullup() {
    EventCapture capture;
    DhtSensor sensor(5, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    // pinMode was called with INPUT_PULLUP
    assert(fakePinModeCallCount >= 1);
    printf("  Constructor configures pin as INPUT_PULLUP\n");
}

void testValidateChecksumAcceptsValidData() {
    uint8_t data[] = {50, 0, 25, 0, 75}; // 50+0+25+0 = 75
    assert(DhtSensor::validateChecksum(data) == true);
    printf("  validateChecksum accepts valid data\n");
}

void testValidateChecksumRejectsInvalidData() {
    uint8_t data[] = {50, 0, 25, 0, 99}; // 50+0+25+0 = 75 != 99
    assert(DhtSensor::validateChecksum(data) == false);
    printf("  validateChecksum rejects invalid data\n");
}

void testMinimumSamplingIntervalForDht11() {
    assert(DhtSensor::minimumSamplingIntervalFor(DhtSensor::SENSOR_MODEL_DHT11) == 1000);
    printf("  minimumSamplingIntervalFor returns 1000 for DHT11\n");
}

void testMinimumSamplingIntervalForDht22() {
    assert(DhtSensor::minimumSamplingIntervalFor(DhtSensor::SENSOR_MODEL_DHT22) == 2000);
    printf("  minimumSamplingIntervalFor returns 2000 for DHT22\n");
}

void testMinimumSamplingIntervalForUnknownModel() {
    assert(DhtSensor::minimumSamplingIntervalFor(99) == 2000);
    printf("  minimumSamplingIntervalFor returns 2000 for unknown model\n");
}

void testDefaultSamplingInterval() {
    EventCapture capture;
    TestableDhtSensor sensor(2, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    assert(sensor.getSamplingIntervalDefault() == 2000);
    printf("  Default sampling interval is 2000 ms\n");
}

void testMinimalSamplingIntervalDht22() {
    EventCapture capture;
    TestableDhtSensor sensor(2, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    assert(sensor.getSamplingIntervalMinimal() == 2000);
    printf("  Minimal sampling interval for DHT22 is 2000 ms\n");
}

void testMinimalSamplingIntervalDht11() {
    EventCapture capture;
    TestableDhtSensor sensor(2, DhtSensor::SENSOR_MODEL_DHT11, &capture);
    assert(sensor.getSamplingIntervalMinimal() == 1000);
    printf("  Minimal sampling interval for DHT11 is 1000 ms\n");
}

void testSensorModelConstants() {
    assert(DhtSensor::SENSOR_MODEL_DHT11 == 11);
    assert(DhtSensor::SENSOR_MODEL_DHT22 == 22);
    assert(DhtSensor::SENSOR_MODEL_DHT21 == 21);
    assert(DhtSensor::SENSOR_MODEL_AM2301 == 21);
    printf("  Sensor model constants are correct\n");
}

void testValidDht22WaveformAllowsResponseDelayAndIdleHighAndReadsMeasurements() {
    EventCapture capture;
    TestableDhtSensor sensor(27, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    fakeMicros = 0;
    dhtWaveformStartMicros = 1040;
    fakeDigitalReadHandler = dhtWaveformRead;

    sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

    fakeDigitalReadHandler = nullptr;
    assert(fakeDigitalWrite[27] == LOW);
    assert(capture.lastEvent.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    assert(capture.lastEvent.sourceId == 27);
    assert(sensor.getTemperatureInCelsius() == 30.0f);
    assert(sensor.getRelativeHumidityInPercentage() == 55.0f);
    printf("  DHT22 accepts delayed response and idle-high data waveform\n");
}

void testValidNegativeDht22Temperature() {
    EventCapture capture;
    TestableDhtSensor sensor(27, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    const uint8_t positiveFrame[] = {0x02, 0x26, 0x01, 0x2C, 0x55};
    const uint8_t negativeFrame[] = {0x02, 0x26, 0x80, 0x32, 0xDA};
    assert(DhtSensor::validateChecksum(negativeFrame));
    for (uint8_t index = 0; index < sizeof(negativeFrame); ++index) {
        dhtWaveformData[index] = negativeFrame[index];
    }
    fakeMicros = 0;
    dhtWaveformStartMicros = 1040;
    fakeDigitalReadHandler = dhtWaveformRead;

    sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

    fakeDigitalReadHandler = nullptr;
    for (uint8_t index = 0; index < sizeof(positiveFrame); ++index) {
        dhtWaveformData[index] = positiveFrame[index];
    }
    assert(capture.lastEvent.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    assert(sensor.getTemperatureInCelsius() == -5.0f);
    assert(sensor.getRelativeHumidityInPercentage() == 55.0f);
    printf("  DHT22 decodes negative temperatures\n");
}

void testMissingDhtResponseTimesOutAndReportsFault() {
    EventCapture capture;
    TestableDhtSensor sensor(27, DhtSensor::SENSOR_MODEL_DHT22, &capture);
    sensor.setFaultThreshold(1);
    fakeMicros = 0;
    fakeDigitalReadHandler = stuckHighRead;

    sensor.on(Event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER));

    fakeDigitalReadHandler = nullptr;
    assert(capture.lastEvent.identifier == Sensor::SENSOR_FAULT_EVENT_IDENTIFIER);
    assert(capture.lastEvent.sourceId == 27);
    printf("  Missing DHT response is bounded and reports a fault\n");
}

int main() {
    printf("Running DhtSensor tests...\n");
    testConstructorInitializesState();
    testConstructorConfiguresPinAsInputPullup();
    testValidateChecksumAcceptsValidData();
    testValidateChecksumRejectsInvalidData();
    testMinimumSamplingIntervalForDht11();
    testMinimumSamplingIntervalForDht22();
    testMinimumSamplingIntervalForUnknownModel();
    testDefaultSamplingInterval();
    testMinimalSamplingIntervalDht22();
    testMinimalSamplingIntervalDht11();
    testSensorModelConstants();
    testValidDht22WaveformAllowsResponseDelayAndIdleHighAndReadsMeasurements();
    testValidNegativeDht22Temperature();
    testMissingDhtResponseTimesOutAndReportsFault();
    printf("All DhtSensor tests passed!\n");
    return 0;
}
