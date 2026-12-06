/**
 * @file EnvironmentalGasSensor.cpp
 * @brief Implements the BME680-compatible environmental gas sensor adapter.
 * @ingroup sensors_module
 * @copyright (c) 2025-2026 Angel Velasquez
 *
 * @author Angel Velasquez
 * @date 2026-11-10
 * @version 1.0
 */

#include "EnvironmentalGasSensor.h"
#include <cmath>
#include <cstring>

namespace {
static constexpr float BME680_GAS_RANGE_LOOKUP_K1[16] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, -0.8f,
    0.0f, 0.0f, -0.2f, -0.5f, 0.0f, -1.0f, 0.0f, 0.0f,
};
static constexpr float BME680_GAS_RANGE_LOOKUP_K2[16] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.7f, 0.0f, -0.8f,
    -0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
};
}

EnvironmentalGasSensor::EnvironmentalGasSensor(const int signalGpioPin, const uint8_t i2cAddress,
                                               EventHandler* parentHandler)
    : BmeEnvironmentalSensor(signalGpioPin, i2cAddress, parentHandler)
    , digG1(0), digG2(0), digG3(0)
    , resHeatValue(0), resHeatRange(0), rangeSwitchError(0)
    , rawGasResistance(0), gasRange(0), gasMeasurementValid(false), measurementPending(false)
    , cachedGasResistanceInKOhms(INITIAL_CACHED_GAS_RESISTANCE_IN_KOHMS)
    , lastNotifiedGasResistanceInKOhms(INITIAL_LAST_NOTIFIED_GAS_RESISTANCE_IN_KOHMS)
{
    initialize();
}

EnvironmentalGasSensor::EnvironmentalGasSensor(I2cBus& bus, const int signalGpioPin,
                                               const uint8_t i2cAddress,
                                               EventHandler* parentHandler)
    : BmeEnvironmentalSensor(bus, signalGpioPin, i2cAddress, parentHandler)
    , digG1(0), digG2(0), digG3(0)
    , resHeatValue(0), resHeatRange(0), rangeSwitchError(0)
    , rawGasResistance(0), gasRange(0), gasMeasurementValid(false), measurementPending(false)
    , cachedGasResistanceInKOhms(INITIAL_CACHED_GAS_RESISTANCE_IN_KOHMS)
    , lastNotifiedGasResistanceInKOhms(INITIAL_LAST_NOTIFIED_GAS_RESISTANCE_IN_KOHMS) {}

bool EnvironmentalGasSensor::initialize() {
    initialized = false;
    measurementPending = false;
    uint8_t chipId = 0;
    if (!readRegister8(BME_REGISTER_CHIP_ID, chipId) || chipId != BME680_CHIP_ID_VALUE) {
        return false;
    }

    uint8_t variantId = 0;
    if (!readCalibrationData() || !readRegister8(BME680_VARIANT_ID_REGISTER, variantId) ||
        variantId != BME680_LOW_GAS_VARIANT_ID) {
        return false;
    }

    if (!configureGasMeasurement()) {
        return false;
    }

    initialized = true;
    measurementPending = triggerMeasurement();
    if (!measurementPending) {
        initialized = false;
        return false;
    }
    return initialized;
}

bool EnvironmentalGasSensor::start() {
    return initialize();
}

bool EnvironmentalGasSensor::configureGasMeasurement() {
    return writeRegister(BME680_REGISTER_CTRL_MEAS, BME680_SLEEP_MODE) &&
           writeRegister(BME680_REGISTER_CTRL_HUM, BME680_CONTROL_HUMIDITY_OSRS_16) &&
           writeRegister(BME680_REGISTER_RES_HEAT_0,
                         calculateHeaterResistance(BME680_HEATER_TARGET_IN_CELSIUS)) &&
           writeRegister(BME680_REGISTER_GAS_WAIT_0,
                         encodeGasWaitDuration(BME680_HEATER_DURATION_IN_MILLISECONDS)) &&
           writeRegister(BME680_REGISTER_CTRL_GAS_1, BME680_GAS_RUN_ENABLED);
}

bool EnvironmentalGasSensor::triggerMeasurement() {
    const uint8_t controlMeasurement = static_cast<uint8_t>(
        (BME_TEMPERATURE_OVERSAMPLING_X16 << 5) |
        (BME_PRESSURE_OVERSAMPLING_X16 << 2) | BME680_MODE_FORCED);
    return writeRegister(BME680_REGISTER_CTRL_MEAS, controlMeasurement);
}

bool EnvironmentalGasSensor::writeRegister(const uint8_t registerAddress, const uint8_t value) {
    const uint8_t registerData[BME680_REGISTER_VALUE_COUNT] = {registerAddress, value};
    return !writeBytes(registerData, sizeof(registerData)).isInvalidOrIncomplete();
}

uint8_t EnvironmentalGasSensor::calculateHeaterResistance(uint16_t heaterTemperature) const {
    if (heaterTemperature > BME680_HEATER_MAXIMUM_TEMPERATURE_IN_CELSIUS) {
        heaterTemperature = BME680_HEATER_MAXIMUM_TEMPERATURE_IN_CELSIUS;
    }

    const float var1 = (static_cast<float>(digG1) / BME680_HEATER_GH1_DIVISOR) +
                       BME680_HEATER_GH1_OFFSET;
    const float var2 = ((static_cast<float>(digG2) / BME680_HEATER_GH2_DIVISOR) *
                        BME680_HEATER_GH2_SCALE) + BME680_HEATER_GH2_OFFSET;
    const float var3 = static_cast<float>(digG3) / BME680_HEATER_GH3_DIVISOR;
    const float var4 = var1 * (BME680_HEATER_FLOAT_ONE + (var2 * heaterTemperature));
    const float var5 = var4 + (var3 * BME680_AMBIENT_TEMPERATURE_IN_CELSIUS);
    const float heaterResistance = BME680_HEATER_RESISTANCE_SCALE *
        ((var5 * (BME680_HEATER_FLOAT_RESISTANCE_MULTIPLIER /
                  (BME680_HEATER_RANGE_BASE + resHeatRange)) *
          (BME680_HEATER_VALUE_BASE /
           (BME680_HEATER_VALUE_BASE + (static_cast<float>(resHeatValue) *
                                        BME680_HEATER_VALUE_SCALE)))) -
         BME680_HEATER_RESISTANCE_OFFSET);

    if (heaterResistance <= 0.0f) {
        return 0;
    }
    if (heaterResistance >= 255.0f) {
        return UINT8_MAX;
    }
    return static_cast<uint8_t>(heaterResistance);
}

uint8_t EnvironmentalGasSensor::encodeGasWaitDuration(uint16_t durationInMilliseconds) const {
    uint8_t factor = 0;
    while (durationInMilliseconds > BME680_GAS_WAIT_DURATION_MAXIMUM &&
           factor < BME680_GAS_WAIT_FACTOR_MAXIMUM) {
        durationInMilliseconds = static_cast<uint16_t>(durationInMilliseconds /
                                                       BME680_GAS_WAIT_FACTOR_MULTIPLIER);
        ++factor;
    }
    return static_cast<uint8_t>(durationInMilliseconds |
                                (factor << BME680_GAS_WAIT_FACTOR_SHIFT));
}

bool EnvironmentalGasSensor::readCalibrationData() {
    uint8_t calibration[BME680_COEFFICIENT_TOTAL_BYTE_COUNT]{};
    uint8_t firstBlock[BME680_CALIBRATION_BLOCK_1_BYTE_COUNT]{};
    uint8_t secondBlock[BME680_CALIBRATION_BLOCK_2_BYTE_COUNT]{};
    uint8_t thirdBlock[BME680_CALIBRATION_BLOCK_3_BYTE_COUNT]{};

    if (readBytes(BME680_CALIBRATION_BLOCK_1_REGISTER, firstBlock, sizeof(firstBlock)).isInvalidOrIncomplete() ||
        readBytes(BME680_CALIBRATION_BLOCK_2_REGISTER, secondBlock, sizeof(secondBlock)).isInvalidOrIncomplete() ||
        readBytes(BME680_CALIBRATION_BLOCK_3_REGISTER, thirdBlock, sizeof(thirdBlock)).isInvalidOrIncomplete()) {
        return false;
    }

    std::memcpy(calibration, firstBlock, sizeof(firstBlock));
    std::memcpy(calibration + BME680_COEFFICIENT_BLOCK_1_OFFSET, secondBlock, sizeof(secondBlock));
    std::memcpy(calibration + BME680_COEFFICIENT_BLOCK_2_OFFSET, thirdBlock, sizeof(thirdBlock));

    const auto readUnsigned16 = [&calibration](const uint8_t index) {
        return static_cast<uint16_t>(calibration[index] |
                                     (static_cast<uint16_t>(calibration[index + 1]) << 8));
    };

    digT1 = readUnsigned16(BME680_COEFFICIENT_T1_LSB_INDEX);
    digT2 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_T2_LSB_INDEX));
    digT3 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_T3_INDEX]);
    digP1 = readUnsigned16(BME680_COEFFICIENT_P1_LSB_INDEX);
    digP2 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_P2_LSB_INDEX));
    digP3 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_P3_INDEX]);
    digP4 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_P4_LSB_INDEX));
    digP5 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_P5_LSB_INDEX));
    digP7 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_P7_INDEX]);
    digP6 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_P6_INDEX]);
    digP8 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_P8_LSB_INDEX));
    digP9 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_P9_LSB_INDEX));
    digP10 = calibration[BME680_COEFFICIENT_P10_INDEX];

    digH1 = static_cast<uint16_t>((static_cast<uint16_t>(calibration[BME680_COEFFICIENT_H1_MSB_INDEX]) << 4) |
                                  (calibration[BME680_COEFFICIENT_H1_LSB_INDEX] & 0x0F));
    digH2 = static_cast<int16_t>((static_cast<uint16_t>(calibration[BME680_COEFFICIENT_H2_MSB_INDEX]) << 4) |
                                 (calibration[BME680_COEFFICIENT_H2_LSB_INDEX] >> 4));
    digH3 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_H3_INDEX]);
    digH4 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_H4_INDEX]);
    digH5 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_H5_INDEX]);
    digH6 = calibration[BME680_COEFFICIENT_H6_INDEX];
    digH7 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_H7_INDEX]);

    digG1 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_G1_INDEX]);
    digG2 = static_cast<int16_t>(readUnsigned16(BME680_COEFFICIENT_G2_LSB_INDEX));
    digG3 = static_cast<int8_t>(calibration[BME680_COEFFICIENT_G3_INDEX]);
    resHeatValue = static_cast<int8_t>(calibration[BME680_COEFFICIENT_RES_HEAT_VALUE_INDEX]);
    resHeatRange = static_cast<uint8_t>((calibration[BME680_COEFFICIENT_RES_HEAT_RANGE_INDEX] &
                                         BME680_HEATER_RANGE_MASK) >> BME680_HEATER_RANGE_SHIFT);
    rangeSwitchError = static_cast<int8_t>(calibration[BME680_COEFFICIENT_RANGE_SWITCH_ERROR_INDEX] &
                                           BME680_RANGE_SWITCH_ERROR_MASK) /
                       BME680_RANGE_SWITCH_ERROR_DIVISOR;
    return true;
}

bool EnvironmentalGasSensor::readRawData(int32_t& rawTemperature, int32_t& rawPressure,
                                          uint16_t& rawHumidity) {
    uint8_t field[BME680_FIELD_BYTE_COUNT]{};
    gasMeasurementValid = false;
    if (readBytes(BME680_REGISTER_FIELD_0, field, sizeof(field)).isInvalidOrIncomplete() ||
        (field[BME680_FIELD_STATUS_INDEX] & BME680_NEW_DATA_MASK) == 0) {
        return false;
    }

    const auto readRaw20BitValue = [&field](const uint8_t index) {
        return (static_cast<int32_t>(field[index]) << 12) |
               (static_cast<int32_t>(field[index + 1]) << 4) |
               (field[index + 2] >> BME_RAW_DATA_SHIFT_LSB);
    };
    rawPressure = readRaw20BitValue(BME680_PRESSURE_MSB_INDEX);
    rawTemperature = readRaw20BitValue(BME680_TEMPERATURE_MSB_INDEX);
    rawHumidity = static_cast<uint16_t>((static_cast<uint16_t>(field[BME680_HUMIDITY_MSB_INDEX]) << 8) |
                                        field[BME680_HUMIDITY_MSB_INDEX + 1]);
    rawGasResistance = static_cast<uint16_t>((static_cast<uint16_t>(field[BME680_GAS_VALUE_MSB_INDEX]) <<
                                              BME680_GAS_VALUE_SHIFT) |
                                             (field[BME680_GAS_VALUE_LSB_INDEX] >> 6));
    gasRange = field[BME680_GAS_VALUE_LSB_INDEX] & BME680_GAS_RANGE_MASK;
    gasMeasurementValid = (field[BME680_GAS_VALUE_LSB_INDEX] &
                           (BME680_GAS_VALID_MASK | BME680_HEATER_STABLE_MASK)) ==
                          (BME680_GAS_VALID_MASK | BME680_HEATER_STABLE_MASK);
    return true;
}

float EnvironmentalGasSensor::getGasResistanceInKOhms() const {
    return cachedGasResistanceInKOhms;
}

float EnvironmentalGasSensor::compensateHumidity(const uint16_t rawHumidity) const {
    const float compensatedTemperature = static_cast<float>(tFine) / BME680_HUMIDITY_TEMPERATURE_SCALE;
    const float var1 = static_cast<float>(rawHumidity) -
        ((static_cast<float>(digH1) * BME680_HUMIDITY_H1_SCALE) +
         ((static_cast<float>(digH3) / BME680_HUMIDITY_H3_SCALE) * compensatedTemperature));
    const float var2 = var1 *
        ((static_cast<float>(digH2) / BME680_HUMIDITY_H2_SCALE) *
         (BME680_HEATER_FLOAT_ONE +
          ((static_cast<float>(digH4) / BME680_HUMIDITY_H4_SCALE) * compensatedTemperature) +
          ((static_cast<float>(digH5) / BME680_HUMIDITY_H5_SCALE) *
           compensatedTemperature * compensatedTemperature)));
    const float var3 = static_cast<float>(digH6) / BME680_HUMIDITY_H6_SCALE;
    const float var4 = static_cast<float>(digH7) / BME680_HUMIDITY_H7_SCALE;
    const float humidity = var2 + ((var3 + (var4 * compensatedTemperature)) * var2 * var2);
    if (humidity > BME680_HUMIDITY_MAX_PERCENTAGE) {
        return BME680_HUMIDITY_MAX_PERCENTAGE;
    }
    if (humidity < BME680_HUMIDITY_MIN_PERCENTAGE) {
        return BME680_HUMIDITY_MIN_PERCENTAGE;
    }
    return humidity;
}

float EnvironmentalGasSensor::compensateGasResistance(const uint16_t rawGasResistance,
                                                       const uint8_t gasRange) const {
    const uint8_t clampedRange = gasRange > BME680_GAS_ADC_MAXIMUM_RANGE
                                     ? BME680_GAS_ADC_MAXIMUM_RANGE
                                     : gasRange;
    const float gasRangeScale = static_cast<float>(1U << clampedRange);
    const float var1 = BME680_GAS_RESISTANCE_BASE_SCALE +
                       (BME680_GAS_RESISTANCE_RANGE_ERROR_SCALE * rangeSwitchError);
    const float var2 = var1 *
        (BME680_GAS_RESISTANCE_BASE_FACTOR +
         BME680_GAS_RANGE_LOOKUP_K1[clampedRange] / BME680_GAS_RESISTANCE_LOOKUP_DIVISOR);
    const float var3 = BME680_GAS_RESISTANCE_BASE_FACTOR +
        BME680_GAS_RANGE_LOOKUP_K2[clampedRange] / BME680_GAS_RESISTANCE_LOOKUP_DIVISOR;
    const float denominator = var3 * BME680_GAS_RESISTANCE_SCALE * gasRangeScale *
        (((static_cast<float>(rawGasResistance) - BME680_GAS_RESISTANCE_ADC_OFFSET) / var2) +
         BME680_GAS_RESISTANCE_BASE_FACTOR);
    if (denominator <= BME680_GAS_RESISTANCE_ZERO || !std::isfinite(denominator)) {
        return BME680_GAS_RESISTANCE_ZERO;
    }

    const float gasResistanceInKiloOhms =
        (BME680_GAS_RESISTANCE_BASE_FACTOR / denominator) / BME680_OHMS_TO_KOHMS;
    return std::isfinite(gasResistanceInKiloOhms)
               ? gasResistanceInKiloOhms
               : BME680_GAS_RESISTANCE_ZERO;
}

void EnvironmentalGasSensor::processEvent(Event& event) {
    if (event.identifier == MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) {
        if (!initialized) {
            event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
            return;
        }

        if (!measurementPending) {
            if (!triggerMeasurement()) {
                reportReadFailure(event);
                if (event.identifier != SENSOR_FAULT_EVENT_IDENTIFIER) {
                    event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
                }
                return;
            }
            measurementPending = true;
            event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
            return;
        }

        int32_t rawTemperature = 0;
        int32_t rawPressure = 0;
        uint16_t rawHumidity = 0;
        const bool rawDataRead = readRawData(rawTemperature, rawPressure, rawHumidity);
        measurementPending = false;
        if (!rawDataRead) {
            reportReadFailure(event);
            if (event.identifier != SENSOR_FAULT_EVENT_IDENTIFIER) {
                event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
            }
            return;
        }

        if (!gasMeasurementValid) {
            reportReadFailure(event);
            if (event.identifier != SENSOR_FAULT_EVENT_IDENTIFIER) {
                event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
            }
            return;
        }

        if (!triggerMeasurement()) {
            reportReadFailure(event);
            if (event.identifier != SENSOR_FAULT_EVENT_IDENTIFIER) {
                event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
            }
            return;
        }
        measurementPending = true;

        const float newTemperature = compensateTemperature(rawTemperature);
        const float newPressure = compensatePressure(rawPressure);
        const float newHumidity = compensateHumidity(rawHumidity);
        const float newGasResistance = compensateGasResistance(rawGasResistance, gasRange);

        cachedTemperatureInCelsius = newTemperature;
        cachedPressureInHectopascals = newPressure;
        cachedHumidityInPercentage = newHumidity;
        cachedGasResistanceInKOhms = newGasResistance;

        const bool temperatureChanged = std::fabs(newTemperature - lastNotifiedTemperatureInCelsius) >
                                        TEMPERATURE_CHANGE_EPSILON;
        const bool pressureChanged = std::fabs(newPressure - lastNotifiedPressureInHectopascals) >
                                     PRESSURE_CHANGE_EPSILON;
        const bool humidityChanged = std::fabs(newHumidity - lastNotifiedHumidityInPercentage) >
                                     HUMIDITY_CHANGE_EPSILON;
        const bool gasResistanceChanged = std::fabs(newGasResistance - lastNotifiedGasResistanceInKOhms) >
                                          GAS_RESISTANCE_CHANGE_EPSILON;

        if (temperatureChanged || pressureChanged || humidityChanged || gasResistanceChanged) {
            reportReadSuccess(event);
            if (temperatureChanged) {
                lastNotifiedTemperatureInCelsius = newTemperature;
            }
            if (pressureChanged) {
                lastNotifiedPressureInHectopascals = newPressure;
            }
            if (humidityChanged) {
                lastNotifiedHumidityInPercentage = newHumidity;
            }
            if (gasResistanceChanged) {
                lastNotifiedGasResistanceInKOhms = newGasResistance;
            }
            event.identifier = DATA_READ_EVENT_IDENTIFIER;
            event.sourceId = pin;
        } else {
            reportReadSuccess(event);
            event.identifier = PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER;
        }
        return;
    }
    // Non-measurement events pass through unchanged
}

uint32_t EnvironmentalGasSensor::getDefaultSamplingIntervalInMilliseconds() const {
    return DEFAULT_SAMPLING_INTERVAL_IN_MILLISECONDS;
}

uint32_t EnvironmentalGasSensor::getMinimalSamplingIntervalInMilliseconds() const {
    return MINIMUM_SAMPLING_INTERVAL_IN_MILLISECONDS;
}
