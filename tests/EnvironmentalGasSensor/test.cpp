#include <time.h>
/**
 * @file test.cpp
 * @brief Host tests for EnvironmentalGasSensor (BME680).
 *
 * Tests cover constructor, calibration data, all four compensation formulas,
 * change detection, and event emission.
 */

#include "EnvironmentalGasSensor.h"
#include "Event.h"
#include "Sensor.h"
#include "FakeI2cBus.h"
#include <cassert>
#include <time.h>
#include <cmath>
#include <iostream>
#include <vector>
#include "../fakes/Arduino.h"
#include "../fakes/Wire.h"

class TestableEnvironmentalGasSensor : public EnvironmentalGasSensor {
public:
    using EnvironmentalGasSensor::cachedTemperatureInCelsius;
    using EnvironmentalGasSensor::cachedHumidityInPercentage;
    using EnvironmentalGasSensor::cachedPressureInHectopascals;
    using EnvironmentalGasSensor::cachedGasResistanceInKOhms;
    using EnvironmentalGasSensor::lastNotifiedTemperatureInCelsius;
    using EnvironmentalGasSensor::lastNotifiedHumidityInPercentage;
    using EnvironmentalGasSensor::lastNotifiedPressureInHectopascals;
    using EnvironmentalGasSensor::lastNotifiedGasResistanceInKOhms;
    using EnvironmentalGasSensor::initialized;
    using EnvironmentalGasSensor::tFine;
    using EnvironmentalGasSensor::digT1;
    using EnvironmentalGasSensor::digT2;
    using EnvironmentalGasSensor::digT3;
    using EnvironmentalGasSensor::digP1;
    using EnvironmentalGasSensor::digP2;
    using EnvironmentalGasSensor::digP3;
    using EnvironmentalGasSensor::digP4;
    using EnvironmentalGasSensor::digP5;
    using EnvironmentalGasSensor::digP6;
    using EnvironmentalGasSensor::digP7;
    using EnvironmentalGasSensor::digP8;
    using EnvironmentalGasSensor::digP9;
    using EnvironmentalGasSensor::digP10;
    using EnvironmentalGasSensor::digH1;
    using EnvironmentalGasSensor::digH2;
    using EnvironmentalGasSensor::digH3;
    using EnvironmentalGasSensor::digH4;
    using EnvironmentalGasSensor::digH5;
    using EnvironmentalGasSensor::digH6;
    using EnvironmentalGasSensor::digG1;
    using EnvironmentalGasSensor::digG2;
    using EnvironmentalGasSensor::digG3;
    using EnvironmentalGasSensor::digH7;
    using EnvironmentalGasSensor::resHeatValue;
    using EnvironmentalGasSensor::resHeatRange;
    using EnvironmentalGasSensor::rangeSwitchError;

    using EnvironmentalGasSensor::TEMPERATURE_CHANGE_EPSILON;
    using EnvironmentalGasSensor::HUMIDITY_CHANGE_EPSILON;
    using EnvironmentalGasSensor::PRESSURE_CHANGE_EPSILON;
    using EnvironmentalGasSensor::GAS_RESISTANCE_CHANGE_EPSILON;
    using EnvironmentalGasSensor::INITIAL_CACHED_TEMPERATURE_IN_CELSIUS;
    using EnvironmentalGasSensor::INITIAL_CACHED_HUMIDITY_IN_PERCENTAGE;
    using EnvironmentalGasSensor::INITIAL_CACHED_PRESSURE_IN_HECTOPASCALS;
    using EnvironmentalGasSensor::INITIAL_CACHED_GAS_RESISTANCE_IN_KOHMS;
    using EnvironmentalGasSensor::INITIAL_LAST_NOTIFIED_TEMPERATURE_IN_CELSIUS;
    using EnvironmentalGasSensor::INITIAL_LAST_NOTIFIED_HUMIDITY_IN_PERCENTAGE;
    using EnvironmentalGasSensor::INITIAL_LAST_NOTIFIED_PRESSURE_IN_HECTOPASCALS;
    using EnvironmentalGasSensor::INITIAL_LAST_NOTIFIED_GAS_RESISTANCE_IN_KOHMS;
    using EnvironmentalGasSensor::processEvent;
    using EnvironmentalGasSensor::getDefaultSamplingIntervalInMilliseconds;
    using EnvironmentalGasSensor::getMinimalSamplingIntervalInMilliseconds;
    using EnvironmentalGasSensor::compensateTemperature;
    using EnvironmentalGasSensor::compensatePressure;
    using EnvironmentalGasSensor::compensateHumidity;
    using EnvironmentalGasSensor::compensateGasResistance;
    using EnvironmentalGasSensor::calculateHeaterResistance;

    TestableEnvironmentalGasSensor(int signalGpioPin, uint8_t i2cAddress = 
        EnvironmentalGasSensor::DEFAULT_I2C_ADDRESS, EventHandler* parentHandler = nullptr)
        : EnvironmentalGasSensor(signalGpioPin, i2cAddress, parentHandler) {}
};

class TestableInjectedEnvironmentalGasSensor : public EnvironmentalGasSensor {
public:
    TestableInjectedEnvironmentalGasSensor(I2cBus& bus, const int pin)
        : EnvironmentalGasSensor(bus, pin) {}
    using EnvironmentalGasSensor::digT1;
    using EnvironmentalGasSensor::digG1;
    using EnvironmentalGasSensor::digG2;
    using EnvironmentalGasSensor::digG3;
    using EnvironmentalGasSensor::digP10;
    using EnvironmentalGasSensor::digH1;
    using EnvironmentalGasSensor::digH2;
    using EnvironmentalGasSensor::digH7;
    using EnvironmentalGasSensor::resHeatValue;
    using EnvironmentalGasSensor::resHeatRange;
    using EnvironmentalGasSensor::rangeSwitchError;
    using EnvironmentalGasSensor::processEvent;
};

void queueBme680Startup(FakeI2cBus& bus, const std::uint8_t variantId = 0x00) {
    bus.queueRead({0x61});
    bus.queueRead(std::vector<std::uint8_t>(23, 0));
    bus.queueRead(std::vector<std::uint8_t>(14, 0));
    bus.queueRead(std::vector<std::uint8_t>(5, 0));
    bus.queueRead({variantId});
}

void queueLegacyBme680Initialization() {
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.advanceReadBufferBetweenRequests = true;
    Wire.pushReadBuffer(0x61);
    for (int coefficient = 0; coefficient < 42; ++coefficient) {
        Wire.pushReadBuffer(0);
    }
    Wire.pushReadBuffer(0x00);
}

std::vector<std::uint8_t> makeValidBme680Field() {
    std::vector<std::uint8_t> field(17, 0);
    field[0] = 0x80;
    field[2] = 0x6C;
    field[3] = 0x3C;
    field[5] = 0x6C;
    field[6] = 0x3C;
    field[8] = 0x6C;
    field[13] = 0x80;
    field[14] = 0x30;
    return field;
}

void queueValidBme680FieldOnWire() {
    const std::vector<std::uint8_t> field = makeValidBme680Field();
    for (const std::uint8_t value : field) {
        Wire.pushReadBuffer(value);
    }
}

void testBme680CalibrationUsesChipSpecificRegisterBlocks() {
    FakeI2cBus bus;
    TestableInjectedEnvironmentalGasSensor sensor(bus, 4);
    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);

    std::vector<std::uint8_t> firstCalibrationBlock(23, 0);
    std::vector<std::uint8_t> secondCalibrationBlock(14, 0);
    std::vector<std::uint8_t> thirdCalibrationBlock(5, 0);
    secondCalibrationBlock[8] = 0x54;
    secondCalibrationBlock[9] = 0xC8;
    secondCalibrationBlock[0] = 0x04;
    secondCalibrationBlock[1] = 0x53;
    secondCalibrationBlock[2] = 0x12;
    secondCalibrationBlock[3] = 0xFE;
    secondCalibrationBlock[4] = 0xFD;
    secondCalibrationBlock[5] = 0xFC;
    secondCalibrationBlock[6] = 0x11;
    secondCalibrationBlock[7] = 0xFA;
    secondCalibrationBlock[10] = 0x2E;
    secondCalibrationBlock[11] = 0xFB;
    secondCalibrationBlock[12] = 0xFE;
    secondCalibrationBlock[13] = 0xFB;
    firstCalibrationBlock[22] = 0x91;
    thirdCalibrationBlock[0] = 0xE2;
    thirdCalibrationBlock[2] = 0x20;
    thirdCalibrationBlock[4] = 0xD0;
    bus.queueRead({0x61});
    bus.queueRead(std::move(firstCalibrationBlock));
    bus.queueRead(std::move(secondCalibrationBlock));
    bus.queueRead(std::move(thirdCalibrationBlock));
    bus.queueRead({0x00});

    assert(sensor.start());
    assert(sensor.digT1 == 0xC854);
    assert(sensor.digH1 == 0x123);
    assert(sensor.digH2 == 0x45);
    assert(sensor.digH7 == -6);
    assert(sensor.digG1 == -2);
    assert(sensor.digG2 == -1234);
    assert(sensor.digG3 == -5);
    assert(sensor.digP10 == 0x91);
    assert(sensor.resHeatValue == -30);
    assert(sensor.resHeatRange == 2);
    assert(sensor.rangeSwitchError == -3);
}

void testInjectedBusStartupAndIncompleteFieldRead() {
    FakeI2cBus bus;
    TestableInjectedEnvironmentalGasSensor sensor(bus, 4);
    assert(bus.writeCount == 0);
    assert(bus.writeReadCount == 0);
    assert(!sensor.isInitialized());

    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
    queueBme680Startup(bus);
    assert(sensor.start());
    assert(sensor.isInitialized());
    assert(bus.writeReadCount == 5);
    assert(bus.writeCount == 6);

    bus.queueRead(makeValidBme680Field());
    Event successfulSample(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(successfulSample);
    assert(successfulSample.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    const float temperature = sensor.getTemperatureInCelsius();
    const float humidity = sensor.getHumidityInPercentage();
    const float pressure = sensor.getPressureInHectopascals();
    const float gasResistance = sensor.getGasResistanceInKOhms();

    bus.queueRead({0x80}, I2cStatus::ShortRead);
    sensor.setFaultThreshold(1);
    Event failedSample(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
    sensor.processEvent(failedSample);
    assert(failedSample.identifier == Sensor::SENSOR_FAULT_EVENT_IDENTIFIER);
    assert(sensor.getTemperatureInCelsius() == temperature);
    assert(sensor.getHumidityInPercentage() == humidity);
    assert(sensor.getPressureInHectopascals() == pressure);
    assert(sensor.getGasResistanceInKOhms() == gasResistance);
    assert(sensor.getLastI2cResult().status == I2cStatus::ShortRead);
}

void testUnsupportedBme680VariantDoesNotInitialize() {
    FakeI2cBus bus;
    TestableInjectedEnvironmentalGasSensor sensor(bus, 4);
    assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
    queueBme680Startup(bus, 0x01);

    assert(!sensor.start());
    assert(!sensor.isInitialized());
    assert(bus.writeCount == 0);
}

void testGasFieldRequiresValidAndStableHeaterFlags() {
    const uint8_t invalidGasFlags[] = {0x00, 0x10, 0x20};
    for (const uint8_t flags : invalidGasFlags) {
        FakeI2cBus bus;
        TestableInjectedEnvironmentalGasSensor sensor(bus, 4);
        assert(bus.start({21, 22, 400000}) == I2cStatus::Ok);
        queueBme680Startup(bus);
        assert(sensor.start());
        sensor.setFaultThreshold(1);

        std::vector<std::uint8_t> field = makeValidBme680Field();
        field[14] = flags;
        bus.queueRead(std::move(field));
        Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        sensor.processEvent(event);

        assert(event.identifier == Sensor::SENSOR_FAULT_EVENT_IDENTIFIER);
        assert(sensor.getGasResistanceInKOhms() == 0.0f);
    }
}

void testBme680PressureP7AndP10ReferenceTerms() {
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00);
    TestableEnvironmentalGasSensor sensor(4);
    sensor.tFine = 0;
    sensor.digP1 = 1;
    sensor.digP2 = 0;
    sensor.digP3 = 0;
    sensor.digP4 = 0;
    sensor.digP5 = 0;
    sensor.digP6 = 0;
    sensor.digP7 = 0;
    sensor.digP8 = 0;
    sensor.digP9 = 0;
    sensor.digP10 = 0;

    const float baselinePressure = sensor.compensatePressure(1048575);
    sensor.digP7 = 1;
    const float pressureWithP7 = sensor.compensatePressure(1048575);
    sensor.digP7 = 0;
    sensor.digP10 = 128;
    const float pressureWithP10 = sensor.compensatePressure(1048575);

    assert(std::fabs(baselinePressure - 62.5f) < 0.001f);
    assert(std::fabs(pressureWithP7 - 62.5006f) < 0.001f);
    assert(std::fabs(pressureWithP10 - 62.5089f) < 0.001f);
}

void testBme680HumiditySquareCorrectionAndHeaterOutput() {
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00);
    TestableEnvironmentalGasSensor sensor(4);
    sensor.tFine = 0;
    sensor.digH1 = 0;
    sensor.digH2 = 16384;
    sensor.digH3 = 0;
    sensor.digH4 = 0;
    sensor.digH5 = 0;
    sensor.digH6 = 128;
    sensor.digH7 = 0;
    assert(std::fabs(sensor.compensateHumidity(1) - 0.0625305f) < 0.000001f);

    sensor.digG1 = 0;
    sensor.digG2 = 0;
    sensor.digG3 = 0;
    sensor.resHeatValue = 0;
    sensor.resHeatRange = 0;
    assert(sensor.calculateHeaterResistance(320) == 206);
}

void testBme680GasResistanceReferenceValue() {
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00);
    TestableEnvironmentalGasSensor sensor(4);
    sensor.rangeSwitchError = 0;
    const float gasResistanceInKOhms = sensor.compensateGasResistance(600, 0);
    assert(std::fabs(gasResistanceInKOhms - 7507.5f) < 1.0f);
}

void testConstructorInitializesState() {
    std::cout << "Test: Constructor initializes state correctly... ";
    queueLegacyBme680Initialization();
    
    TestableEnvironmentalGasSensor sensor(4);
    
    assert(sensor.cachedTemperatureInCelsius == sensor.INITIAL_CACHED_TEMPERATURE_IN_CELSIUS);
    assert(sensor.cachedHumidityInPercentage == sensor.INITIAL_CACHED_HUMIDITY_IN_PERCENTAGE);
    assert(sensor.cachedPressureInHectopascals == sensor.INITIAL_CACHED_PRESSURE_IN_HECTOPASCALS);
    assert(sensor.cachedGasResistanceInKOhms == sensor.INITIAL_CACHED_GAS_RESISTANCE_IN_KOHMS);
    assert(sensor.lastNotifiedTemperatureInCelsius == sensor.INITIAL_LAST_NOTIFIED_TEMPERATURE_IN_CELSIUS);
    assert(sensor.lastNotifiedHumidityInPercentage == sensor.INITIAL_LAST_NOTIFIED_HUMIDITY_IN_PERCENTAGE);
    assert(sensor.lastNotifiedPressureInHectopascals == sensor.INITIAL_LAST_NOTIFIED_PRESSURE_IN_HECTOPASCALS);
    assert(sensor.lastNotifiedGasResistanceInKOhms == sensor.INITIAL_LAST_NOTIFIED_GAS_RESISTANCE_IN_KOHMS);
    std::cout << "PASSED" << std::endl;
}

void testInitializeFailsOnBadChipId() {
    std::cout << "Test: initialize() fails on bad chip ID... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    assert(sensor.isInitialized() == false);
    std::cout << "PASSED" << std::endl;
}

void testSamplingIntervals() {
    std::cout << "Test: Sampling intervals are correct... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    assert(sensor.getDefaultSamplingIntervalInMilliseconds() == 2000);
    assert(sensor.getMinimalSamplingIntervalInMilliseconds() == 500);
    std::cout << "PASSED" << std::endl;
}

void testTemperatureCompensation() {
    std::cout << "Test: Temperature compensation produces valid result... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    // Realistic BME680 calibration data from Bosch datasheet
    sensor.digT1 = 51284;
    sensor.digT2 = 6518;
    sensor.digT3 = -4;
    
    // Raw temperature for ~25°C
    float temp = sensor.compensateTemperature(51284);
    
    // Verify tFine was updated and result is finite
    assert(sensor.tFine != 0);
    assert(std::isfinite(temp));
    std::cout << "PASSED" << std::endl;
}

void testPressureCompensation() {
    std::cout << "Test: Pressure compensation produces valid result... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    // Realistic BME680 calibration data
    sensor.digT1 = 51284;
    sensor.digT2 = 6518;
    sensor.digT3 = -4;
    sensor.digP1 = 36401;
    sensor.digP2 = -10686;
    sensor.digP3 = -12;
    sensor.digP4 = 11000;
    sensor.digP5 = -57;
    sensor.digP6 = -19;
    sensor.digP7 = 17000;
    sensor.digP8 = -6;
    sensor.digP9 = 2700;
    
    sensor.compensateTemperature(51284);
    float pressure = sensor.compensatePressure(823142);
    
    assert(std::isfinite(pressure));
    std::cout << "PASSED" << std::endl;
}

void testHumidityCompensation() {
    std::cout << "Test: Humidity compensation produces valid result... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    // Realistic BME680 calibration data
    sensor.digT1 = 51284;
    sensor.digT2 = 6518;
    sensor.digT3 = -4;
    sensor.digH1 = 41;
    sensor.digH2 = 6726;
    sensor.digH3 = 0;
    sensor.digH4 = 2668;
    sensor.digH5 = 256;
    sensor.digH6 = -44;
    
    sensor.compensateTemperature(51284);
    float humidity = sensor.compensateHumidity(25000);
    
    assert(humidity >= 0.0f && humidity <= 100.0f);
    std::cout << "PASSED" << std::endl;
}

void testGasResistanceCompensation() {
    std::cout << "Test: Gas resistance compensation produces valid result... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    sensor.digG1 = -2;
    sensor.digG2 = 200;
    sensor.digG3 = -50;
    
    float gasResistance = sensor.compensateGasResistance(200, 0);
    
    assert(gasResistance >= 0.0f);
    std::cout << "PASSED" << std::endl;
}

void testProcessEventSuppressesWhenUninitialized() {
    std::cout << "Test: processEvent() suppresses when uninitialized... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, 4);
    sensor.processEvent(event);
    
    assert(event.identifier == -1);
    std::cout << "PASSED" << std::endl;
}

void testGettersReturnCachedValues() {
    std::cout << "Test: Getters return cached values correctly... ";
    Wire.clearReadBuffer();
    Wire.useReadBuffer = true;
    Wire.raw = 0;
    Wire.byteCount = 1;
    Wire.pushReadBuffer(0x00); // bad chip ID
    
    TestableEnvironmentalGasSensor sensor(4);
    
    assert(sensor.getTemperatureInCelsius() == 0.0f);
    assert(sensor.getHumidityInPercentage() == 0.0f);
    assert(sensor.getPressureInHectopascals() == 0.0f);
    assert(sensor.getGasResistanceInKOhms() == 0.0f);
    
    sensor.cachedTemperatureInCelsius = 25.5f;
    sensor.cachedHumidityInPercentage = 65.0f;
    sensor.cachedPressureInHectopascals = 1013.25f;
    sensor.cachedGasResistanceInKOhms = 100.0f;
    
    assert(sensor.getTemperatureInCelsius() == 25.5f);
    assert(sensor.getHumidityInPercentage() == 65.0f);
    assert(sensor.getPressureInHectopascals() == 1013.25f);
    assert(sensor.getGasResistanceInKOhms() == 100.0f);
    std::cout << "PASSED" << std::endl;
}

void testFirstReadingEmitsDataReadEvent() {
    std::cout << "Test: First reading emits DATA_READ_EVENT... ";
    queueLegacyBme680Initialization();
    
    TestableEnvironmentalGasSensor sensor(4);
    assert(sensor.isInitialized() == true);
    
    // Set calibration data for deterministic results
    sensor.digT1 = 51284;
    sensor.digT2 = 6518;
    sensor.digT3 = -4;
    sensor.digP1 = 36401;
    sensor.digP2 = -10686;
    sensor.digP3 = -12;
    sensor.digP4 = 11000;
    sensor.digP5 = -57;
    sensor.digP6 = -19;
    sensor.digP7 = 17000;
    sensor.digP8 = -6;
    sensor.digP9 = 2700;
    sensor.digH1 = 41;
    sensor.digH2 = 6726;
    sensor.digH3 = 0;
    sensor.digH4 = 2668;
    sensor.digH5 = 256;
    sensor.digH6 = 212;
    sensor.digG1 = -2;
    sensor.digG2 = 200;
    sensor.digG3 = -50;
    
    // Set up a complete BME680 measurement field with valid gas status.
    Wire.clearReadBuffer();
    queueValidBme680FieldOnWire();
    
    Event event(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, 4);
    sensor.processEvent(event);
    
    assert(event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER);
    std::cout << "PASSED" << std::endl;
}

void testUnchangedValuesSuppressPropagation() {
    std::cout << "Test: Unchanged values suppress propagation... ";
    queueLegacyBme680Initialization();
    
    TestableEnvironmentalGasSensor sensor(4);
    assert(sensor.isInitialized() == true);
    
    // Set calibration data
    sensor.digT1 = 51284;
    sensor.digT2 = 6518;
    sensor.digT3 = -4;
    sensor.digP1 = 36401;
    sensor.digP2 = -10686;
    sensor.digP3 = -12;
    sensor.digP4 = 11000;
    sensor.digP5 = -57;
    sensor.digP6 = -19;
    sensor.digP7 = 17000;
    sensor.digP8 = -6;
    sensor.digP9 = 2700;
    sensor.digH1 = 41;
    sensor.digH2 = 6726;
    sensor.digH3 = 0;
    sensor.digH4 = 2668;
    sensor.digH5 = 256;
    sensor.digH6 = 212;
    sensor.digG1 = -2;
    sensor.digG2 = 200;
    sensor.digG3 = -50;
    
    // First reading
    Wire.clearReadBuffer();
    queueValidBme680FieldOnWire();
    
    Event event1(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, 4);
    sensor.processEvent(event1);
    
    // Second reading with same data
    Wire.clearReadBuffer();
    queueValidBme680FieldOnWire();
    
    Event event2(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, 4);
    sensor.processEvent(event2);
    
    assert(event2.identifier == -1);
    std::cout << "PASSED" << std::endl;
}

int main() {
    std::cout << "Running EnvironmentalGasSensor tests..." << std::endl;
    
    testConstructorInitializesState();
    testInitializeFailsOnBadChipId();
    testSamplingIntervals();
    testTemperatureCompensation();
    testPressureCompensation();
    testHumidityCompensation();
    testGasResistanceCompensation();
    testProcessEventSuppressesWhenUninitialized();
    testGettersReturnCachedValues();
    testFirstReadingEmitsDataReadEvent();
    testUnchangedValuesSuppressPropagation();
    testInjectedBusStartupAndIncompleteFieldRead();
    testBme680CalibrationUsesChipSpecificRegisterBlocks();
    testUnsupportedBme680VariantDoesNotInitialize();
    testGasFieldRequiresValidAndStableHeaterFlags();
    testBme680PressureP7AndP10ReferenceTerms();
    testBme680HumiditySquareCorrectionAndHeaterOutput();
    testBme680GasResistanceReferenceValue();
    
    std::cout << "All EnvironmentalGasSensor tests passed!" << std::endl;
    return 0;
}
