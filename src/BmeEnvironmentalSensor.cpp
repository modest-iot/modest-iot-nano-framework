/**
 * @file BmeEnvironmentalSensor.cpp
 * @brief Implements the abstract base class for Bosch BME280/BME680 environmental sensors.
 * @ingroup sensors_module
 * @copyright (c) 2025-2026 Angel Velasquez
 *
 * @author Angel Velasquez
 * @date 2026-11-10
 * @version 1.0
 */

#include "BmeEnvironmentalSensor.h"
#include <cmath>

namespace {
I2cStatus mapWireStatus(const uint8_t status) {
    switch (status) {
        case 0: return I2cStatus::Ok;
        case 1: return I2cStatus::InvalidArgument;
        case 2: return I2cStatus::AddressNack;
        case 3: return I2cStatus::DataNack;
        case 5: return I2cStatus::Timeout;
        default: return I2cStatus::BusError;
    }
}

int16_t signExtend12BitValue(const uint16_t value) {
    return (value & 0x0800U) != 0
               ? static_cast<int16_t>(static_cast<int32_t>(value) - 0x1000)
               : static_cast<int16_t>(value);
}
}

BmeEnvironmentalSensor::~BmeEnvironmentalSensor() = default;

BmeEnvironmentalSensor::BmeEnvironmentalSensor(const int signalGpioPin, const uint8_t i2cAddress,
                                               EventHandler* parentHandler)
    : BmeEnvironmentalSensor(nullptr, signalGpioPin, i2cAddress, parentHandler)
{
    Wire.begin();
}

BmeEnvironmentalSensor::BmeEnvironmentalSensor(I2cBus& bus, const int signalGpioPin,
                                               const uint8_t i2cAddress,
                                               EventHandler* parentHandler)
    : BmeEnvironmentalSensor(&bus, signalGpioPin, i2cAddress, parentHandler) {}

BmeEnvironmentalSensor::BmeEnvironmentalSensor(I2cBus* bus, const int signalGpioPin,
                                               const uint8_t i2cAddress,
                                               EventHandler* parentHandler)
    : Sensor(signalGpioPin, parentHandler)
    , bus(bus)
    , lastI2cResult{I2cStatus::Ok, 0, 0}
    , i2cAddress(i2cAddress)
    , digT1(0), digT2(0), digT3(0)
    , digP1(0), digP2(0), digP3(0), digP4(0)
    , digP5(0), digP6(0), digP7(0), digP8(0), digP9(0), digP10(0)
    , digH1(0), digH2(0), digH3(0), digH4(0), digH5(0), digH6(0), digH7(0)
    , tFine(0)
    , cachedTemperatureInCelsius(INITIAL_CACHED_TEMPERATURE_IN_CELSIUS)
    , cachedHumidityInPercentage(INITIAL_CACHED_HUMIDITY_IN_PERCENTAGE)
    , cachedPressureInHectopascals(INITIAL_CACHED_PRESSURE_IN_HECTOPASCALS)
    , lastNotifiedTemperatureInCelsius(INITIAL_LAST_NOTIFIED_TEMPERATURE_IN_CELSIUS)
    , lastNotifiedHumidityInPercentage(INITIAL_LAST_NOTIFIED_HUMIDITY_IN_PERCENTAGE)
    , lastNotifiedPressureInHectopascals(INITIAL_LAST_NOTIFIED_PRESSURE_IN_HECTOPASCALS)
    , initialized(false)
{}

bool BmeEnvironmentalSensor::isInitialized() const {
    return initialized;
}

I2cResult BmeEnvironmentalSensor::getLastI2cResult() const {
    return lastI2cResult;
}

float BmeEnvironmentalSensor::getTemperatureInCelsius() const {
    return cachedTemperatureInCelsius;
}

float BmeEnvironmentalSensor::getHumidityInPercentage() const {
    return cachedHumidityInPercentage;
}

float BmeEnvironmentalSensor::getPressureInHectopascals() const {
    return cachedPressureInHectopascals;
}

float BmeEnvironmentalSensor::getAltitudeInMeters(const float seaLevelPressureInHectopascals) const {
    if (seaLevelPressureInHectopascals <= 0.0f) {
        return 0.0f;
    }
    if (cachedPressureInHectopascals <= 0.0f) {
        return 0.0f;
    }
    const float pressureRatio = cachedPressureInHectopascals / seaLevelPressureInHectopascals;
    return ALTITUDE_SCALE_HEIGHT_IN_METERS * (1.0f - std::powf(pressureRatio, ALTITUDE_BAROMETRIC_EXPONENT));
}

int16_t BmeEnvironmentalSensor::readRegister16(const uint8_t registerAddress) const {
    uint8_t bytes[2]{};
    if (readBytes(registerAddress, bytes, sizeof(bytes)).isInvalidOrIncomplete()) {
        return 0;
    }
    return static_cast<int16_t>((static_cast<uint16_t>(bytes[1]) << 8) | bytes[0]);
}

bool BmeEnvironmentalSensor::readRegister8(const uint8_t registerAddress, uint8_t& value) const {
    uint8_t byte = 0;
    if (readBytes(registerAddress, &byte, 1).isInvalidOrIncomplete()) {
        return false;
    }
    value = byte;
    return true;
}

I2cResult BmeEnvironmentalSensor::readBytes(const uint8_t registerAddress, uint8_t* bytes,
                                            const std::size_t length) const {
    if (bus != nullptr) {
        lastI2cResult = bus->writeRead(i2cAddress, &registerAddress, 1, bytes, length);
        return lastI2cResult;
    }

    if (bytes == nullptr || length == 0) {
        lastI2cResult = {I2cStatus::InvalidArgument, 0, length};
        return lastI2cResult;
    }

    Wire.beginTransmission(i2cAddress);
    const std::size_t written = Wire.write(&registerAddress, 1);
    const I2cStatus txStatus = written == 1 ? mapWireStatus(Wire.endTransmission(false))
                                             : I2cStatus::InvalidArgument;
    if (txStatus != I2cStatus::Ok) {
        lastI2cResult = {txStatus, 0, length};
        return lastI2cResult;
    }

    const std::size_t reported = Wire.requestFrom(i2cAddress, length);
    const std::size_t available = reported < length ? reported : length;
    std::size_t received = 0;
    while (received < available && Wire.available() > 0) {
        const int value = Wire.read();
        if (value < 0) {
            break;
        }
        bytes[received++] = static_cast<uint8_t>(value);
    }
    lastI2cResult = {reported == length && received == length ? I2cStatus::Ok : I2cStatus::ShortRead,
                     received, length};
    return lastI2cResult;
}

I2cResult BmeEnvironmentalSensor::writeBytes(const uint8_t* bytes, const std::size_t length) const {
    if (bus != nullptr) {
        lastI2cResult = bus->write(i2cAddress, bytes, length);
        return lastI2cResult;
    }
    if (bytes == nullptr || length == 0) {
        lastI2cResult = {I2cStatus::InvalidArgument, 0, length};
        return lastI2cResult;
    }

    Wire.beginTransmission(i2cAddress);
    const std::size_t written = Wire.write(bytes, length);
    const I2cStatus status = written == length ? mapWireStatus(Wire.endTransmission())
                                                : I2cStatus::InvalidArgument;
    lastI2cResult = {status, status == I2cStatus::Ok ? length : 0, length};
    return lastI2cResult;
}

bool BmeEnvironmentalSensor::readCalibrationData() {
    uint8_t calibration[BME_CALIBRATION_TEMP_PRESSURE_BYTE_COUNT]{};
    if (readBytes(BME_REGISTER_CALIBRATION_START, calibration, sizeof(calibration)).isInvalidOrIncomplete()) {
        return false;
    }
    uint8_t humidity[BME_CALIBRATION_HUMIDITY_BYTE_COUNT]{};
    if (readBytes(BME_REGISTER_CALIBRATION_HUMIDITY, humidity, sizeof(humidity)).isInvalidOrIncomplete()) {
        return false;
    }

    digT1 = static_cast<uint16_t>(calibration[0] | (static_cast<uint16_t>(calibration[1]) << 8));
    digT2 = static_cast<int16_t>(calibration[2] | (static_cast<uint16_t>(calibration[3]) << 8));
    digT3 = static_cast<int16_t>(calibration[4] | (static_cast<uint16_t>(calibration[5]) << 8));
    digP1 = static_cast<uint16_t>(calibration[6] | (static_cast<uint16_t>(calibration[7]) << 8));
    digP2 = static_cast<int16_t>(calibration[8] | (static_cast<uint16_t>(calibration[9]) << 8));
    digP3 = static_cast<int16_t>(calibration[10] | (static_cast<uint16_t>(calibration[11]) << 8));
    digP4 = static_cast<int16_t>(calibration[12] | (static_cast<uint16_t>(calibration[13]) << 8));
    digP5 = static_cast<int16_t>(calibration[14] | (static_cast<uint16_t>(calibration[15]) << 8));
    digP6 = static_cast<int16_t>(calibration[16] | (static_cast<uint16_t>(calibration[17]) << 8));
    digP7 = static_cast<int16_t>(calibration[18] | (static_cast<uint16_t>(calibration[19]) << 8));
    digP8 = static_cast<int16_t>(calibration[20] | (static_cast<uint16_t>(calibration[21]) << 8));
    digP9 = static_cast<int16_t>(calibration[22] | (static_cast<uint16_t>(calibration[23]) << 8));
    digP10 = 0;

    digH1 = calibration[25];
    digH2 = static_cast<int16_t>(humidity[0] | (static_cast<uint16_t>(humidity[1]) << 8));
    digH3 = humidity[2];
    digH4 = signExtend12BitValue((static_cast<uint16_t>(humidity[3]) << 4) |
                                (humidity[4] & 0x0F));
    digH5 = signExtend12BitValue((static_cast<uint16_t>(humidity[5]) << 4) |
                                (humidity[4] >> 4));
    const uint8_t rawHumidityCoefficientH6 = humidity[6];
    digH6 = rawHumidityCoefficientH6 <= 0x7F
                ? static_cast<int8_t>(rawHumidityCoefficientH6)
                : static_cast<int8_t>(static_cast<int16_t>(rawHumidityCoefficientH6) - 0x100);
    digH7 = 0;

    return true;
}

bool BmeEnvironmentalSensor::readRawData(int32_t& rawTemperature, int32_t& rawPressure,
                                         uint16_t& rawHumidity) {
    uint8_t data[BME_RAW_DATA_BYTE_COUNT]{};
    if (readBytes(BME_REGISTER_DATA, data, sizeof(data)).isInvalidOrIncomplete()) {
        return false;
    }

    uint8_t msb = data[0];
    uint8_t lsb = data[1];
    uint8_t xlsb = data[2];
    rawPressure = (static_cast<int32_t>(msb) << BME_RAW_DATA_SHIFT_MSB) |
                  (static_cast<int32_t>(lsb) << BME_RAW_DATA_SHIFT_LSB) |
                  (xlsb >> BME_RAW_DATA_SHIFT_LSB);

    msb = data[3];
    lsb = data[4];
    xlsb = data[5];
    rawTemperature = (static_cast<int32_t>(msb) << BME_RAW_DATA_SHIFT_MSB) |
                     (static_cast<int32_t>(lsb) << BME_RAW_DATA_SHIFT_LSB) |
                     (xlsb >> BME_RAW_DATA_SHIFT_LSB);

    msb = data[6];
    lsb = data[7];
    rawHumidity = static_cast<uint16_t>((msb << 8) | lsb);

    return true;
}

float BmeEnvironmentalSensor::compensateTemperature(const int32_t rawTemperature) {
    const float temperatureDifference =
        static_cast<float>(rawTemperature) / BME_TEMPERATURE_LINEAR_RAW_DATA_DIVISOR -
        static_cast<float>(digT1) / BME_TEMPERATURE_LINEAR_REFERENCE_DIVISOR;
    const float linearTemperatureCompensation = temperatureDifference * static_cast<float>(digT2);
    const float scaledTemperatureDifference =
        static_cast<float>(rawTemperature) / BME_TEMPERATURE_QUADRATIC_RAW_DATA_DIVISOR -
        static_cast<float>(digT1) / BME_TEMPERATURE_QUADRATIC_REFERENCE_DIVISOR;
    const float quadraticTemperatureCompensation =
        scaledTemperatureDifference * scaledTemperatureDifference * static_cast<float>(digT3);
    const float fineTemperature = linearTemperatureCompensation + quadraticTemperatureCompensation;

    tFine = static_cast<int32_t>(fineTemperature);
    return fineTemperature / BME_TEMPERATURE_CELSIUS_CONVERSION_DIVISOR;
}

float BmeEnvironmentalSensor::compensatePressure(const int32_t rawPressure) const {
    const float temperatureOffset = static_cast<float>(tFine) / BME_PRESS_COMPENSATION_DIVISOR_2 -
                                    BME_PRESS_COMPENSATION_OFFSET;
    float pressureOffsetCorrection =
        temperatureOffset * temperatureOffset * static_cast<float>(digP6) /
        BME_PRESSURE_COMPENSATION_NORMALIZATION_DIVISOR;
    pressureOffsetCorrection += temperatureOffset * static_cast<float>(digP5) *
                                BME_PRESS_COMPENSATION_DIVISOR_2;
    pressureOffsetCorrection = pressureOffsetCorrection / BME_PRESS_COMPENSATION_DIVISOR_4 +
                               static_cast<float>(digP4) * BME_PRESSURE_P4_COEFFICIENT_SCALE;

    float pressureScaleCorrection =
        (static_cast<float>(digP3) * temperatureOffset * temperatureOffset /
         BME_PRESSURE_P2_P3_COEFFICIENT_DIVISOR + static_cast<float>(digP2) * temperatureOffset) /
        BME_PRESSURE_P2_P3_COEFFICIENT_DIVISOR;
    pressureScaleCorrection =
        (1.0f + pressureScaleCorrection / BME_PRESSURE_COMPENSATION_NORMALIZATION_DIVISOR) *
        static_cast<float>(digP1);

    if (pressureScaleCorrection == 0.0f) {
        return 0.0f;
    }

    float pressure = BME_PRESS_RAW_OFFSET - static_cast<float>(rawPressure);
    pressure = (pressure - pressureOffsetCorrection / BME_PRESSURE_OFFSET_CORRECTION_FIXED_POINT_DIVISOR) *
               BME_PRESS_SCALING_FACTOR / pressureScaleCorrection;

    const float pressureQuadraticCorrection =
        static_cast<float>(digP9) * pressure * pressure / BME_PRESS_OVERFLOW_PROTECTION;
    const float pressureLinearCorrection =
        pressure * static_cast<float>(digP8) / BME_PRESSURE_COMPENSATION_NORMALIZATION_DIVISOR;
    const float pressureCubicCorrection =
        (pressure / BME_PRESS_P10_DIVISOR) * (pressure / BME_PRESS_P10_DIVISOR) *
        (pressure / BME_PRESS_P10_DIVISOR) * static_cast<float>(digP10) / BME_PRESS_P10_SCALE;
    pressure = pressure + (pressureQuadraticCorrection + pressureLinearCorrection +
                           pressureCubicCorrection + static_cast<float>(digP7)) /
                          BME_PRESS_DIVISOR_16;

    return pressure / BME_PRESS_TO_HECTOPASCALS;
}

float BmeEnvironmentalSensor::compensateHumidity(const uint16_t rawHumidity) const {
    float humidity = static_cast<float>(tFine) - BME_HUMID_COMPENSATION_OFFSET;
    humidity = humidity + (static_cast<float>(rawHumidity) -
                          (static_cast<float>(digH4) / BME_HUMIDITY_H4_COEFFICIENT_DIVISOR +
                           static_cast<float>(digH5) * humidity / BME_HUMIDITY_H5_COEFFICIENT_DIVISOR));
    humidity = humidity * (static_cast<float>(digH2) / BME_HUMIDITY_H2_COEFFICIENT_DIVISOR *
                          (1.0f + static_cast<float>(digH6) * humidity / BME_HUMIDITY_H3_H6_COEFFICIENT_DIVISOR *
                           (1.0f + static_cast<float>(digH3) * humidity / BME_HUMIDITY_H3_H6_COEFFICIENT_DIVISOR)));
    humidity = humidity * (1.0f - static_cast<float>(digH1) * humidity / BME_HUMIDITY_H1_COEFFICIENT_DIVISOR);

    if (humidity > BME_HUMIDITY_MAX_PERCENTAGE) {
        humidity = BME_HUMIDITY_MAX_PERCENTAGE;
    } else if (humidity < BME_HUMIDITY_MIN_PERCENTAGE) {
        humidity = BME_HUMIDITY_MIN_PERCENTAGE;
    }

    return humidity;
}
