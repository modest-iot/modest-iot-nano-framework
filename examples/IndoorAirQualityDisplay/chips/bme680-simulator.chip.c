/**
 * @file bme680-simulator.chip.c
 * @brief Implements a register-level BME680-compatible Wokwi sensor model.
 * @details Provides Bosch-layout calibration blocks and controllable raw
 *          temperature, pressure, humidity, and low-range gas measurement data.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/**
 * @brief I2C register and scenario-control state for the simulated BME680.
 */
typedef struct {
    uint8_t registers[UINT8_MAX + 1U]; ///< Register map read and written over I2C.
    uint8_t registerPointer; ///< Current register address for sequential transactions.
    uint8_t measurementIndex; ///< Monotonic index recorded in measurement fields.
    uint8_t fieldBytesRead; ///< Bytes consumed from the current measurement field.
    bool expectingRegisterAddress; ///< Whether the next I2C write selects a register.
    bool readingMeasurementField; ///< Whether the current read is consuming FIELD0.
    uint32_t rawTemperatureControl; ///< Interactive raw 20-bit temperature ADC value.
    uint32_t rawPressureControl; ///< Interactive raw 20-bit pressure ADC value.
    uint32_t rawHumidityControl; ///< Interactive raw 16-bit humidity ADC value.
    uint32_t rawGasAdcControl; ///< Interactive raw 10-bit low-range gas ADC value.
    uint32_t gasRangeControl; ///< Interactive low-range gas ADC range.
} Bme680SimulatorState;

enum {
    BME680_SIMULATOR_I2C_ADDRESS = 0x76,
    BME680_SIMULATOR_CHIP_ID_REGISTER = 0xD0,
    BME680_SIMULATOR_CHIP_ID = 0x61,
    BME680_SIMULATOR_VARIANT_ID_REGISTER = 0xF0,
    BME680_SIMULATOR_VARIANT_ID = 0x00,
    BME680_SIMULATOR_CALIBRATION_BLOCK_1_REGISTER = 0x8A,
    BME680_SIMULATOR_CALIBRATION_BLOCK_1_BYTE_COUNT = 23,
    BME680_SIMULATOR_CALIBRATION_BLOCK_2_REGISTER = 0xE1,
    BME680_SIMULATOR_CALIBRATION_BLOCK_2_BYTE_COUNT = 14,
    BME680_SIMULATOR_CALIBRATION_BLOCK_3_REGISTER = 0x00,
    BME680_SIMULATOR_CALIBRATION_BLOCK_3_BYTE_COUNT = 5,
    BME680_SIMULATOR_FIELD_0_REGISTER = 0x1D,
    BME680_SIMULATOR_FIELD_BYTE_COUNT = 17,
    BME680_SIMULATOR_CTRL_MEAS_REGISTER = 0x74,
    BME680_SIMULATOR_CTRL_GAS_1_REGISTER = 0x71,
    BME680_SIMULATOR_GAS_RUN_ENABLED = 0x10,
    BME680_SIMULATOR_MODE_MASK = 0x03,
    BME680_SIMULATOR_FORCED_MODE = 0x01,
    BME680_SIMULATOR_NEW_DATA_MASK = 0x80,
    BME680_SIMULATOR_GAS_VALID_MASK = 0x20,
    BME680_SIMULATOR_HEATER_STABLE_MASK = 0x10,
    BME680_SIMULATOR_GAS_RANGE_MASK = 0x0F,
    BME680_SIMULATOR_RAW_GAS_VALUE_MASK = 0x03,
    BME680_SIMULATOR_RAW_20_BIT_XLSB_MASK = 0x0F,
    BME680_SIMULATOR_RAW_GAS_VALUE_SHIFT = 2,
    BME680_SIMULATOR_RAW_GAS_RANGE_SHIFT = 6,
    BME680_SIMULATOR_RAW_FIELD_LSB_OFFSET = 1,
    BME680_SIMULATOR_RAW_FIELD_XLSB_OFFSET = 2,
    BME680_SIMULATOR_PRESSURE_FIELD_OFFSET = 2,
    BME680_SIMULATOR_TEMPERATURE_FIELD_OFFSET = 5,
    BME680_SIMULATOR_HUMIDITY_FIELD_OFFSET = 8,
    BME680_SIMULATOR_GAS_MSB_FIELD_OFFSET = 13,
    BME680_SIMULATOR_GAS_LSB_FIELD_OFFSET = 14,
    BME680_SIMULATOR_FIELD_STATUS_OFFSET = 0,
    BME680_SIMULATOR_RAW_20_BIT_MAXIMUM = 0xFFFFF,
    BME680_SIMULATOR_RAW_HUMIDITY_MAXIMUM = 0xFFFF,
    BME680_SIMULATOR_RAW_GAS_MAXIMUM = 0x03FF,
    BME680_SIMULATOR_GAS_RANGE_MAXIMUM = 0x0F,
    BME680_SIMULATOR_FIELD_INDEX_OFFSET = 1,
    BME680_SIMULATOR_HUMIDITY_LSB_OFFSET = 1,
};

static const char BME680_SIMULATOR_SDA_PIN_NAME[] = "SDA";
static const char BME680_SIMULATOR_SCL_PIN_NAME[] = "SCL";
static const char BME680_SIMULATOR_RAW_TEMPERATURE_CONTROL_NAME[] = "rawTemperature";
static const char BME680_SIMULATOR_RAW_PRESSURE_CONTROL_NAME[] = "rawPressure";
static const char BME680_SIMULATOR_RAW_HUMIDITY_CONTROL_NAME[] = "rawHumidity";
static const char BME680_SIMULATOR_RAW_GAS_ADC_CONTROL_NAME[] = "rawGasAdc";
static const char BME680_SIMULATOR_GAS_RANGE_CONTROL_NAME[] = "gasRange";
static const float BME680_SIMULATOR_DEFAULT_RAW_TEMPERATURE = 519888.0f;
static const float BME680_SIMULATOR_DEFAULT_RAW_PRESSURE = 415148.0f;
static const float BME680_SIMULATOR_DEFAULT_RAW_HUMIDITY = 32257.0f;
static const float BME680_SIMULATOR_DEFAULT_RAW_GAS_ADC = 600.0f;
static const float BME680_SIMULATOR_DEFAULT_GAS_RANGE = 7.0f;
static const float BME680_SIMULATOR_CONTROL_MINIMUM_VALUE = 0.0f;
static const float BME680_SIMULATOR_CONTROL_ROUNDING_OFFSET = 0.5f;
static const uint8_t BME680_SIMULATOR_FIELD_GAS_ENABLED_FLAGS =
    BME680_SIMULATOR_GAS_VALID_MASK | BME680_SIMULATOR_HEATER_STABLE_MASK;

/** @brief Factory calibration block one (T2/T3, pressure, and P10 coefficients). */
static const uint8_t BME680_SIMULATOR_CALIBRATION_BLOCK_1[BME680_SIMULATOR_CALIBRATION_BLOCK_1_BYTE_COUNT] = {
    0x43, 0x67, 0xFC, 0x00, 0x7D, 0x8E, 0x43, 0xD6,
    0xF4, 0x00, 0xF8, 0x2A, 0xC7, 0xFF, 0x2A, 0xED,
    0x00, 0x00, 0xFA, 0xFF, 0x8C, 0x0A, 0x91,
};

/** @brief Factory calibration block two (humidity, T1, and gas-heater coefficients). */
static const uint8_t BME680_SIMULATOR_CALIBRATION_BLOCK_2[BME680_SIMULATOR_CALIBRATION_BLOCK_2_BYTE_COUNT] = {
    0x16, 0xAB, 0x04, 0x00, 0x14, 0x25, 0x1E, 0x00,
    0x70, 0x6B, 0x00, 0x00, 0x00, 0x00,
};

/** @brief Factory heater range/value and range-switch calibration block. */
static const uint8_t BME680_SIMULATOR_CALIBRATION_BLOCK_3[BME680_SIMULATOR_CALIBRATION_BLOCK_3_BYTE_COUNT] = {
    0x00, 0x00, 0x20, 0x00, 0x00,
};

static Bme680SimulatorState bme680Simulator;

/**
 * @brief Reads an interactive numeric control and clamps it to its ADC range.
 * @param control Wokwi control identifier.
 * @param maximumValue Inclusive maximum value accepted by the ADC field.
 * @return Rounded, bounded control value.
 */
static uint32_t readBoundedControl(const uint32_t control, const uint32_t maximumValue) {
    const float rawControlValue = attr_read_float(control);
    if (rawControlValue <= BME680_SIMULATOR_CONTROL_MINIMUM_VALUE) {
        return 0;
    }
    if (rawControlValue >= (float)maximumValue) {
        return maximumValue;
    }
    return (uint32_t)(rawControlValue + BME680_SIMULATOR_CONTROL_ROUNDING_OFFSET);
}

/**
 * @brief Packs a 20-bit pressure or temperature ADC reading into the field map.
 * @param field Field buffer to update.
 * @param startIndex Offset of the MSB byte.
 * @param value Raw 20-bit ADC reading.
 */
static void writeRaw20BitField(uint8_t* field, const uint8_t startIndex, const uint32_t value) {
    field[startIndex] = (uint8_t)(value >> 12);
    field[startIndex + BME680_SIMULATOR_RAW_FIELD_LSB_OFFSET] = (uint8_t)(value >> 4);
    field[startIndex + BME680_SIMULATOR_RAW_FIELD_XLSB_OFFSET] =
        (uint8_t)((value & BME680_SIMULATOR_RAW_20_BIT_XLSB_MASK) << 4);
}

/** @brief Generates one ready field using the current scenario controls. */
static void updateMeasurementField(Bme680SimulatorState* simulator) {
    const uint32_t rawTemperature = readBoundedControl(simulator->rawTemperatureControl,
                                                       BME680_SIMULATOR_RAW_20_BIT_MAXIMUM);
    const uint32_t rawPressure = readBoundedControl(simulator->rawPressureControl,
                                                    BME680_SIMULATOR_RAW_20_BIT_MAXIMUM);
    const uint32_t rawHumidity = readBoundedControl(simulator->rawHumidityControl,
                                                    BME680_SIMULATOR_RAW_HUMIDITY_MAXIMUM);
    const uint32_t rawGasAdc = readBoundedControl(simulator->rawGasAdcControl,
                                                  BME680_SIMULATOR_RAW_GAS_MAXIMUM);
    const uint32_t gasRange = readBoundedControl(simulator->gasRangeControl,
                                                 BME680_SIMULATOR_GAS_RANGE_MAXIMUM);
    uint8_t* const field = &simulator->registers[BME680_SIMULATOR_FIELD_0_REGISTER];
    memset(field, 0, BME680_SIMULATOR_FIELD_BYTE_COUNT);

    field[BME680_SIMULATOR_FIELD_STATUS_OFFSET] = BME680_SIMULATOR_NEW_DATA_MASK;
    field[BME680_SIMULATOR_FIELD_INDEX_OFFSET] = simulator->measurementIndex++;
    writeRaw20BitField(field, BME680_SIMULATOR_PRESSURE_FIELD_OFFSET, rawPressure);
    writeRaw20BitField(field, BME680_SIMULATOR_TEMPERATURE_FIELD_OFFSET, rawTemperature);
    field[BME680_SIMULATOR_HUMIDITY_FIELD_OFFSET] = (uint8_t)(rawHumidity >> 8);
    field[BME680_SIMULATOR_HUMIDITY_FIELD_OFFSET + BME680_SIMULATOR_HUMIDITY_LSB_OFFSET] =
        (uint8_t)rawHumidity;
    field[BME680_SIMULATOR_GAS_MSB_FIELD_OFFSET] = (uint8_t)(rawGasAdc >> BME680_SIMULATOR_RAW_GAS_VALUE_SHIFT);
    field[BME680_SIMULATOR_GAS_LSB_FIELD_OFFSET] = (uint8_t)(
        ((rawGasAdc & BME680_SIMULATOR_RAW_GAS_VALUE_MASK) << BME680_SIMULATOR_RAW_GAS_RANGE_SHIFT) |
        (gasRange & BME680_SIMULATOR_GAS_RANGE_MASK) | BME680_SIMULATOR_FIELD_GAS_ENABLED_FLAGS);
}

/** @brief Accepts transactions addressed to the simulated BME680. */
static bool connectI2c(void* userData, const uint32_t address, const bool read) {
    Bme680SimulatorState* simulator = (Bme680SimulatorState*)userData;
    if (address != BME680_SIMULATOR_I2C_ADDRESS) {
        return false;
    }
    if (read) {
        simulator->readingMeasurementField =
            simulator->registerPointer == BME680_SIMULATOR_FIELD_0_REGISTER;
        simulator->fieldBytesRead = 0;
    } else {
        simulator->expectingRegisterAddress = true;
    }
    return true;
}

/** @brief Returns a register byte and advances the sequential pointer. */
static uint8_t readI2c(void* userData) {
    Bme680SimulatorState* simulator = (Bme680SimulatorState*)userData;
    const uint8_t value = simulator->registers[simulator->registerPointer];
    ++simulator->registerPointer;
    if (simulator->readingMeasurementField) {
        ++simulator->fieldBytesRead;
        if (simulator->fieldBytesRead >= BME680_SIMULATOR_FIELD_BYTE_COUNT) {
            simulator->registers[BME680_SIMULATOR_FIELD_0_REGISTER] &=
                (uint8_t)~BME680_SIMULATOR_NEW_DATA_MASK;
            simulator->readingMeasurementField = false;
        }
    }
    return value;
}

/** @brief Selects a register or stores a byte written by the MCU. */
static bool writeI2c(void* userData, const uint8_t value) {
    Bme680SimulatorState* simulator = (Bme680SimulatorState*)userData;
    if (simulator->expectingRegisterAddress) {
        simulator->registerPointer = value;
        simulator->expectingRegisterAddress = false;
        return true;
    }

    const uint8_t registerAddress = simulator->registerPointer;
    simulator->registers[registerAddress] = value;
    ++simulator->registerPointer;
    if (registerAddress == BME680_SIMULATOR_CTRL_MEAS_REGISTER &&
        (value & BME680_SIMULATOR_MODE_MASK) == BME680_SIMULATOR_FORCED_MODE &&
        (simulator->registers[BME680_SIMULATOR_CTRL_GAS_1_REGISTER] &
         BME680_SIMULATOR_GAS_RUN_ENABLED) != 0) {
        updateMeasurementField(simulator);
    }
    return true;
}

/** @brief Ends a transaction while retaining the register pointer. */
static void disconnectI2c(void* userData) {
    Bme680SimulatorState* simulator = (Bme680SimulatorState*)userData;
    simulator->expectingRegisterAddress = false;
}

/**
 * @brief Initializes the BME680 register map, controls, and I2C interface.
 */
void chip_init(void) {
    memset(&bme680Simulator, 0, sizeof(bme680Simulator));
    bme680Simulator.registers[BME680_SIMULATOR_CHIP_ID_REGISTER] = BME680_SIMULATOR_CHIP_ID;
    bme680Simulator.registers[BME680_SIMULATOR_VARIANT_ID_REGISTER] = BME680_SIMULATOR_VARIANT_ID;
    memcpy(&bme680Simulator.registers[BME680_SIMULATOR_CALIBRATION_BLOCK_1_REGISTER],
           BME680_SIMULATOR_CALIBRATION_BLOCK_1, sizeof(BME680_SIMULATOR_CALIBRATION_BLOCK_1));
    memcpy(&bme680Simulator.registers[BME680_SIMULATOR_CALIBRATION_BLOCK_2_REGISTER],
           BME680_SIMULATOR_CALIBRATION_BLOCK_2, sizeof(BME680_SIMULATOR_CALIBRATION_BLOCK_2));
    memcpy(&bme680Simulator.registers[BME680_SIMULATOR_CALIBRATION_BLOCK_3_REGISTER],
           BME680_SIMULATOR_CALIBRATION_BLOCK_3, sizeof(BME680_SIMULATOR_CALIBRATION_BLOCK_3));
    bme680Simulator.rawTemperatureControl = attr_init_float(
        BME680_SIMULATOR_RAW_TEMPERATURE_CONTROL_NAME, BME680_SIMULATOR_DEFAULT_RAW_TEMPERATURE);
    bme680Simulator.rawPressureControl = attr_init_float(
        BME680_SIMULATOR_RAW_PRESSURE_CONTROL_NAME, BME680_SIMULATOR_DEFAULT_RAW_PRESSURE);
    bme680Simulator.rawHumidityControl = attr_init_float(
        BME680_SIMULATOR_RAW_HUMIDITY_CONTROL_NAME, BME680_SIMULATOR_DEFAULT_RAW_HUMIDITY);
    bme680Simulator.rawGasAdcControl = attr_init_float(
        BME680_SIMULATOR_RAW_GAS_ADC_CONTROL_NAME, BME680_SIMULATOR_DEFAULT_RAW_GAS_ADC);
    bme680Simulator.gasRangeControl = attr_init_float(
        BME680_SIMULATOR_GAS_RANGE_CONTROL_NAME, BME680_SIMULATOR_DEFAULT_GAS_RANGE);

    const i2c_config_t i2cConfiguration = {
        .address = BME680_SIMULATOR_I2C_ADDRESS,
        .scl = pin_init(BME680_SIMULATOR_SCL_PIN_NAME, INPUT_PULLUP),
        .sda = pin_init(BME680_SIMULATOR_SDA_PIN_NAME, INPUT_PULLUP),
        .connect = connectI2c,
        .read = readI2c,
        .write = writeI2c,
        .disconnect = disconnectI2c,
        .user_data = &bme680Simulator,
    };
    (void)i2c_init(&i2cConfiguration);
}