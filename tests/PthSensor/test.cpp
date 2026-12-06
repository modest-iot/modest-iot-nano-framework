#include <time.h>
/**
 * @file test.cpp
 * @brief Host tests for PthSensor (BME280-compatible environmental sensor).
 * @ingroup sensors_module
 */

#include "PthSensor.h"
#include "Event.h"
#include "Sensor.h"
#include "FakeI2cBus.h"
#include <cassert>
#include <time.h>
#include <cmath>
#include <iostream>
#include "../fakes/Arduino.h"
#include "../fakes/Wire.h"

class TestablePthSensor : public PthSensor {
public:
    using PthSensor::lastNotifiedTemperatureInCelsius;
    using PthSensor::lastNotifiedHumidityInPercentage;
    using PthSensor::lastNotifiedPressureInHectopascals;
    using PthSensor::cachedTemperatureInCelsius;
    using PthSensor::cachedHumidityInPercentage;
    using PthSensor::cachedPressureInHectopascals;
    using PthSensor::initialized;
    using PthSensor::TEMPERATURE_CHANGE_EPSILON;
    using PthSensor::HUMIDITY_CHANGE_EPSILON;
    using PthSensor::PRESSURE_CHANGE_EPSILON;
    using PthSensor::INITIAL_LAST_NOTIFIED_TEMPERATURE_IN_CELSIUS;
    using PthSensor::INITIAL_LAST_NOTIFIED_HUMIDITY_IN_PERCENTAGE;
    using PthSensor::INITIAL_LAST_NOTIFIED_PRESSURE_IN_HECTOPASCALS;
    using PthSensor::tFine;
    using PthSensor::digT1;
    using PthSensor::digT2;
    using PthSensor::digT3;
    using PthSensor::digP1;
    using PthSensor::digP2;
    using PthSensor::digP3;
    using PthSensor::digP4;
    using PthSensor::digP5;
    using PthSensor::digP6;
    using PthSensor::digP7;
    using PthSensor::digP8;
    using PthSensor::digP9;
    using PthSensor::digH1;
    using PthSensor::digH2;
    using PthSensor::digH3;
    using PthSensor::digH4;
    using PthSensor::digH5;
    using PthSensor::digH6;
    using PthSensor::processEvent;
    using PthSensor::getDefaultSamplingIntervalInMilliseconds;
    using PthSensor::getMinimalSamplingIntervalInMilliseconds;
    using PthSensor::compensateTemperature;
    using PthSensor::compensatePressure;
    using PthSensor::compensateHumidity;

    TestablePthSensor(int signalGpioPin, uint8_t i2cAddress = PthSensor::DEFAULT_I2C_ADDRESS,
                      EventHandler* parentHandler = nullptr)
        : PthSensor(signalGpioPin, i2cAddress, parentHandler) {}
};

class TestableInjectedPthSensor : public PthSensor {
public:
    TestableInjectedPthSensor(I2cBus& bus, const int pin)
        : PthSensor(bus, pin) {}
    using PthSensor::digT1;
    using PthSensor::digT2;
    using PthSensor::digT3;
    using PthSensor::digP1;
    using PthSensor::digP2;
    using PthSensor::digP3;
    using PthSensor::digP4;
    using PthSensor::digP5;
    using PthSensor::digP6;
    using PthSensor::digP7;
    using PthSensor::digP8;
    using PthSensor::digP9;
    using PthSensor::digH1;
    using PthSensor::digH2;
    using PthSensor::digH3;
    using PthSensor::digH4;
    using PthSensor::digH5;
    using PthSensor::digH6;
    using PthSensor::processEvent;
    using PthSensor::compensateTemperature;
    using PthSensor::compensatePressure;
};

void testInjectedBusStartupAndReadFailure() {
    FakeI2cBus bus;
    TestableInjectedPthSensor sensor(bus, 23);
    assert(bus.writeCount == 0);
    assert(bus.writeReadCount == 0);
    assert(!sensor.isInitialized());

    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
    bus.queueRead({0x60});
    bus.queueRead(std::vector<std::uint8_t>(26, 0));
    bus.queueRead(std::vector<std::uint8_t>(7, 0));
    assert(sensor.start());
    assert(sensor.isInitialized());
    assert(bus.writeReadCount == 3);
    assert(bus.writeCount == 1);

    bus.queueRead(std::vector<std::uint8_t>(8, 0));
    Event successfulSample(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(successfulSample);
    assert(successfulSample.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    const float temperature = sensor.getTemperatureInCelsius();
    const float humidity = sensor.getHumidityInPercentage();
    const float pressure = sensor.getPressureInHectopascals();

    bus.queueRead({0}, I2cStatus::ShortRead);
    sensor.setFaultThreshold(1);
    Event failedSample(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(failedSample);
    assert(failedSample.identifier == Sensor::SENSOR_FAULT_EVENT_IDENTIFIER);
    assert(sensor.getTemperatureInCelsius() == temperature);
    assert(sensor.getHumidityInPercentage() == humidity);
    assert(sensor.getPressureInHectopascals() == pressure);
    assert(sensor.getLastI2cResult().status == I2cStatus::ShortRead);
}

void testConstructorInitializesState() {
    std::cout << "Test: Constructor initializes state correctly... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = false;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x60); // chip ID
    Wire.useReadBuffer = true;

    TestablePthSensor sensor(23);

    assert(sensor.cachedTemperatureInCelsius == 0.0f);
    assert(sensor.cachedHumidityInPercentage == 0.0f);
    assert(sensor.cachedPressureInHectopascals == 0.0f);
    assert(sensor.lastNotifiedTemperatureInCelsius == -1.0f);
    assert(sensor.lastNotifiedHumidityInPercentage == -1.0f);
    assert(sensor.lastNotifiedPressureInHectopascals == -1.0f);
    assert(sensor.getPin() == 23);
    std::cout << "PASSED" << std::endl;
}

void testInitializeReadsCalibrationData() {
    std::cout << "Test: initialize() reads calibration data... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }

    TestablePthSensor sensor(23);

    assert(sensor.isInitialized() == true);
    std::cout << "PASSED" << std::endl;
}

void testInitializeParsesBme280CalibrationCoefficients() {
    static const uint8_t calibrationData[] = {
        0x70, 0x6B, 0x43, 0x67, 0x18, 0xFC, 0x7D, 0x8E, 0x43, 0xD6, 0xD0, 0x0B, 0x27,
        0x0B, 0x8C, 0x00, 0xF9, 0xFF, 0x8C, 0x3C, 0xF8, 0xC6, 0x70, 0x17, 0x00, 0x4B,
    };
    static const uint8_t humidityCalibrationData[] = {0x6A, 0x01, 0x00, 0x14, 0x25, 0x03, 0x1E};
    FakeI2cBus bus;
    TestableInjectedPthSensor sensor(bus, 23);
    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
    bus.queueRead({0x60});
    bus.queueRead(std::vector<uint8_t>(calibrationData, calibrationData + sizeof(calibrationData)));
    bus.queueRead(std::vector<uint8_t>(humidityCalibrationData,
                                      humidityCalibrationData + sizeof(humidityCalibrationData)));
    assert(sensor.start());

    assert(sensor.isInitialized());
    assert(sensor.digT1 == 27504);
    assert(sensor.digT2 == 26435);
    assert(sensor.digT3 == -1000);
    assert(sensor.digP1 == 36477);
    assert(sensor.digP2 == -10685);
    assert(sensor.digP3 == 3024);
    assert(sensor.digP4 == 2855);
    assert(sensor.digP5 == 140);
    assert(sensor.digP6 == -7);
    assert(sensor.digP7 == 15500);
    assert(sensor.digP8 == -14600);
    assert(sensor.digP9 == 6000);
    assert(sensor.digH1 == 75);
    assert(sensor.digH2 == 362);
    assert(sensor.digH3 == 0);
    assert(sensor.digH4 == 325);
    assert(sensor.digH5 == 50);
    assert(sensor.digH6 == 30);
    std::cout << "Test: initialize() decodes BME280 calibration coefficients... PASSED" << std::endl;
}

void testBme280BoschReferenceSample() {
    static const std::uint8_t calibrationData[] = {
        0x70, 0x6B, 0x43, 0x67, 0x18, 0xFC, 0x7D, 0x8E, 0x43, 0xD6, 0xD0, 0x0B, 0x27,
        0x0B, 0x8C, 0x00, 0xF9, 0xFF, 0x8C, 0x3C, 0xF8, 0xC6, 0x70, 0x17, 0x00, 0x4B,
    };
    static const std::uint8_t humidityCalibrationData[] = {
        0x6A, 0x01, 0x00, 0x14, 0x25, 0x03, 0x1E,
    };
    FakeI2cBus bus;
    TestableInjectedPthSensor sensor(bus, 23);
    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
    bus.queueRead({0x60});
    bus.queueRead(std::vector<std::uint8_t>(calibrationData,
                                           calibrationData + sizeof(calibrationData)));
    bus.queueRead(std::vector<std::uint8_t>(humidityCalibrationData,
                                           humidityCalibrationData + sizeof(humidityCalibrationData)));
    assert(sensor.start());

    bus.queueRead({0x65, 0x5A, 0xC0, 0x7E, 0xED, 0x00, 0x7E, 0x01});
    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    assert(std::fabs(sensor.getTemperatureInCelsius() - 25.08f) < 0.01f);
    assert(std::fabs(sensor.getPressureInHectopascals() - 1006.53f) < 0.1f);
}

void testInitializeFailsOnBadChipId() {
    std::cout << "Test: initialize() fails on bad chip ID... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID

    TestablePthSensor sensor(23);
    Wire.clearCommands();

    bool result = sensor.initialize();
    assert(result == false);
    assert(sensor.isInitialized() == false);
    std::cout << "PASSED" << std::endl;
}

void testProcessEventSuppressesWhenUninitialized() {
    std::cout << "Test: processEvent() suppresses when uninitialized... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == false);

    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    assert(event.identifier == -1); // propagation suppression
    std::cout << "PASSED" << std::endl;
}

void testFirstReadingEmitsDataReadEvent() {
    std::cout << "Test: First reading emits DATA_READ_EVENT... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    // Raw data: 8 bytes (temp, pressure, humidity)
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    assert(event.sourceId == 23);
    std::cout << "PASSED" << std::endl;
}

void testUnchangedValuesSuppressPropagation() {
    std::cout << "Test: Unchanged values suppress propagation... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Realistic BME280 calibration data
    Wire.pushReadBuffer(0x40); Wire.pushReadBuffer(0x6B);
    Wire.pushReadBuffer(0x2B); Wire.pushReadBuffer(0x67);
    Wire.pushReadBuffer(0xF0); Wire.pushReadBuffer(0xFC);
    Wire.pushReadBuffer(0x11); Wire.pushReadBuffer(0x8E);
    Wire.pushReadBuffer(0x52); Wire.pushReadBuffer(0xD6);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x0B);
    Wire.pushReadBuffer(0x9B); Wire.pushReadBuffer(0xBD);
    Wire.pushReadBuffer(0xD1); Wire.pushReadBuffer(0xFF);
    Wire.pushReadBuffer(0x0B); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x95); Wire.pushReadBuffer(0xC6);
    Wire.pushReadBuffer(0x09); Wire.pushReadBuffer(0x08);
    Wire.pushReadBuffer(0x78); Wire.pushReadBuffer(0xEE);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x2C);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x13);
    Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00);

    // First reading raw data
    Wire.pushReadBuffer(0x57); Wire.pushReadBuffer(0x85); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x6A); Wire.pushReadBuffer(0x46); Wire.pushReadBuffer(0x40);
    Wire.pushReadBuffer(0x5B); Wire.pushReadBuffer(0x30);

    // Second reading raw data (same values, appended for second processEvent)
    Wire.pushReadBuffer(0x57); Wire.pushReadBuffer(0x85); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x6A); Wire.pushReadBuffer(0x46); Wire.pushReadBuffer(0x40);
    Wire.pushReadBuffer(0x5B); Wire.pushReadBuffer(0x30);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event1(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event1);
    assert(event1.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);

    float temp1 = sensor.getTemperatureInCelsius();
    float humidity1 = sensor.getHumidityInPercentage();
    float pressure1 = sensor.getPressureInHectopascals();

    // Second reading - reads from the appended raw data
    Event event2(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event2);

    float temp2 = sensor.getTemperatureInCelsius();
    float humidity2 = sensor.getHumidityInPercentage();
    float pressure2 = sensor.getPressureInHectopascals();

    assert(std::fabs(temp1 - temp2) < 0.001f);
    assert(std::fabs(humidity1 - humidity2) < 0.001f);
    assert(std::fabs(pressure1 - pressure2) < 0.001f);
    assert(event2.identifier == -1);
    std::cout << "PASSED" << std::endl;
}

void testValueChangedEmitsDataReadEvent() {
    std::cout << "Test: Value change > epsilon emits DATA_READ_EVENT... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    // First reading
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event1(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event1);
    assert(event1.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);

    // Second reading with different temperature
    Wire.clearReadBuffer();
    Wire.pushReadBuffer(0x90); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00); // different temp
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00);

    Event event2(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event2);

    assert(event2.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    std::cout << "PASSED" << std::endl;
}

void testGettersReturnCachedValues() {
    std::cout << "Test: Getters return cached values... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    // Raw data
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    // Getters should return the cached values (not zero after a successful read)
    float temp = sensor.getTemperatureInCelsius();
    float humidity = sensor.getHumidityInPercentage();
    float pressure = sensor.getPressureInHectopascals();

    // Values depend on calibration coefficients, but should not be zero
    assert(std::fabs(temp) > 0.0f || std::fabs(humidity) > 0.0f || std::fabs(pressure) > 0.0f);
    std::cout << "PASSED" << std::endl;
}

void testSamplingIntervalDefaults() {
    std::cout << "Test: Sampling interval defaults are correct... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }

    TestablePthSensor sensor(23);

    assert(sensor.getDefaultSamplingIntervalInMilliseconds() == 2000);
    assert(sensor.getMinimalSamplingIntervalInMilliseconds() == 250);
    std::cout << "PASSED" << std::endl;
}

void testAltitudeCalculation() {
    std::cout << "Test: getAltitudeInMeters() computes altitude from pressure... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Realistic BME280 calibration data
    Wire.pushReadBuffer(0x40); Wire.pushReadBuffer(0x6B);
    Wire.pushReadBuffer(0x2B); Wire.pushReadBuffer(0x67);
    Wire.pushReadBuffer(0xF0); Wire.pushReadBuffer(0xFC);
    Wire.pushReadBuffer(0x11); Wire.pushReadBuffer(0x8E);
    Wire.pushReadBuffer(0x52); Wire.pushReadBuffer(0xD6);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x0B);
    Wire.pushReadBuffer(0x9B); Wire.pushReadBuffer(0xBD);
    Wire.pushReadBuffer(0xD1); Wire.pushReadBuffer(0xFF);
    Wire.pushReadBuffer(0x0B); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x95); Wire.pushReadBuffer(0xC6);
    Wire.pushReadBuffer(0x09); Wire.pushReadBuffer(0x08);
    Wire.pushReadBuffer(0x78); Wire.pushReadBuffer(0xEE);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x2C);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x13);
    Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x00);

    // Raw data that produces ~1013.25 hPa (sea level pressure)
    Wire.pushReadBuffer(0x57); Wire.pushReadBuffer(0x85); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x6A); Wire.pushReadBuffer(0x46); Wire.pushReadBuffer(0x40);
    Wire.pushReadBuffer(0x5B); Wire.pushReadBuffer(0x30);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    float pressure = sensor.getPressureInHectopascals();
    float altitude = sensor.getAltitudeInMeters(pressure);

    // When sea level pressure equals measured pressure, altitude should be ~0
    assert(std::fabs(altitude) < 0.01f);
    std::cout << "PASSED" << std::endl;
}

void testAltitudeWithStandardSeaLevelPressure() {
    std::cout << "Test: getAltitudeInMeters() with standard sea level pressure... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    // Raw data
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00); Wire.pushReadBuffer(0x00);
    Wire.pushReadBuffer(0x80); Wire.pushReadBuffer(0x00);

    TestablePthSensor sensor(23);
    assert(sensor.isInitialized() == true);

    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(event);

    float pressure = sensor.getPressureInHectopascals();
    const float standardSeaLevelPressure = 1013.25f;
    float altitude = sensor.getAltitudeInMeters(standardSeaLevelPressure);

    // Altitude should be positive if pressure < sea level, negative if pressure > sea level
    if (pressure < standardSeaLevelPressure) {
        assert(altitude > 0.0f);
    } else if (pressure > standardSeaLevelPressure) {
        assert(altitude < 0.0f);
    }
    std::cout << "PASSED" << std::endl;
}

void testAltitudeWithInvalidSeaLevelPressure() {
    std::cout << "Test: getAltitudeInMeters() returns 0 for invalid sea level pressure... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.clearCommands();

    // Chip ID for constructor's initialize() call
    Wire.pushReadBuffer(0x60);
    // Calibration data: 26 bytes (temp/pressure) + 7 bytes (humidity)
    for (int i = 0; i < 26; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }
    for (int i = 0; i < 7; i++) {
        Wire.pushReadBuffer(static_cast<uint8_t>(i));
    }

    TestablePthSensor sensor(23);

    // Before any reading, cached pressure is 0, so altitude should be 0
    assert(sensor.getAltitudeInMeters(1013.25f) == 0.0f);

    // Invalid sea level pressure should return 0
    assert(sensor.getAltitudeInMeters(0.0f) == 0.0f);
    assert(sensor.getAltitudeInMeters(-100.0f) == 0.0f);
    std::cout << "PASSED" << std::endl;
}

int main() {
    std::cout << "=== PthSensor Test Suite ===" << std::endl;

    testConstructorInitializesState();
    testInitializeReadsCalibrationData();
    testInitializeParsesBme280CalibrationCoefficients();
    testBme280BoschReferenceSample();
    testInitializeFailsOnBadChipId();
    testProcessEventSuppressesWhenUninitialized();
    testFirstReadingEmitsDataReadEvent();
    testUnchangedValuesSuppressPropagation();
    testValueChangedEmitsDataReadEvent();
    testGettersReturnCachedValues();
    testSamplingIntervalDefaults();
    testAltitudeCalculation();
    testAltitudeWithStandardSeaLevelPressure();
    testAltitudeWithInvalidSeaLevelPressure();
    testInjectedBusStartupAndReadFailure();

    std::cout << "=== All 15 PthSensor tests PASSED ===" << std::endl;
    return 0;
}
