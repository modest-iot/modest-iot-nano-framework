/**
 * @file bme280.chip.c
 * @brief Implements a controllable Wokwi BME280 I2C register simulator.
 * @details Exposes Bosch reference calibration and measurement data, with a
 *          scenario-controlled raw-pressure register value for pressure tests.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/** @brief State for the BME280 register map and pressure control. */
typedef struct {
    uint8_t registers[UINT8_MAX + 1U]; ///< Register map read and written over I2C.
    uint8_t registerPointer; ///< Current register address for sequential transactions.
    bool expectingRegisterAddress; ///< Whether the next I2C write selects a register.
    uint32_t pressureRawAttribute; ///< Wokwi handle for the pressure measurement control.
    uint32_t pressureRawValue; ///< Current controlled 20-bit raw pressure measurement.
} Bme280SimulatorState;

enum {
    BME280_SIMULATOR_I2C_ADDRESS = 0x76,
    BME280_SIMULATOR_CHIP_ID_REGISTER = 0xD0,
    BME280_SIMULATOR_CHIP_ID = 0x60,
    BME280_SIMULATOR_CALIBRATION_REGISTER = 0x88,
    BME280_SIMULATOR_HUMIDITY_CALIBRATION_REGISTER = 0xE1,
    BME280_SIMULATOR_DATA_REGISTER = 0xF7,
    BME280_SIMULATOR_PRESSURE_REGISTER_BYTE_COUNT = 3,
    BME280_SIMULATOR_CALIBRATION_BYTE_COUNT = 26,
    BME280_SIMULATOR_HUMIDITY_CALIBRATION_BYTE_COUNT = 7,
    BME280_SIMULATOR_DATA_BYTE_COUNT = 8,
    BME280_SIMULATOR_PRESSURE_MSB_SHIFT = 12,
    BME280_SIMULATOR_PRESSURE_LSB_SHIFT = 4,
    BME280_SIMULATOR_PRESSURE_XLSB_MASK = 0x0F,
    BME280_SIMULATOR_PRESSURE_XLSB_SHIFT = 4,
    BME280_SIMULATOR_PRESSURE_MINIMUM_RAW = 250000,
    BME280_SIMULATOR_PRESSURE_MAXIMUM_RAW = 550000,
    BME280_SIMULATOR_PRESSURE_DEFAULT_RAW = 415148,
};

static const char BME280_SIMULATOR_SDA_PIN_NAME[] = "SDA";
static const char BME280_SIMULATOR_SCL_PIN_NAME[] = "SCL";
static const char BME280_SIMULATOR_PRESSURE_CONTROL_NAME[] = "pressureRaw";

/** @brief Bosch BME280 reference temperature/pressure coefficients and H1. */
static const uint8_t BME280_SIMULATOR_CALIBRATION_DATA[BME280_SIMULATOR_CALIBRATION_BYTE_COUNT] = {
    0x70, 0x6B, 0x43, 0x67, 0x18, 0xFC, 0x7D, 0x8E, 0x43, 0xD6, 0xD0, 0x0B, 0x27,
    0x0B, 0x8C, 0x00, 0xF9, 0xFF, 0x8C, 0x3C, 0xF8, 0xC6, 0x70, 0x17, 0x00, 0x4B,
};

/** @brief Bosch BME280 reference humidity coefficients. */
static const uint8_t BME280_SIMULATOR_HUMIDITY_CALIBRATION_DATA[BME280_SIMULATOR_HUMIDITY_CALIBRATION_BYTE_COUNT] = {
    0x6A, 0x01, 0x00, 0x14, 0x25, 0x03, 0x1E,
};

/** @brief Bosch reference raw pressure, temperature, and humidity measurements. */
static const uint8_t BME280_SIMULATOR_MEASUREMENT_DATA[BME280_SIMULATOR_DATA_BYTE_COUNT] = {
    0x65, 0x5A, 0xC0, 0x7E, 0xED, 0x00, 0x7E, 0x01,
};

static Bme280SimulatorState bme280Simulator;

/** @brief Refreshes the modeled raw pressure from its Wokwi control. */
static void updatePressureControl(void* userData);

/** @brief Accepts transactions addressed to the simulated BME280. */
static bool connectI2c(void* userData, const uint32_t address, const bool read) {
    Bme280SimulatorState* simulator = (Bme280SimulatorState*)userData;
    if (address != BME280_SIMULATOR_I2C_ADDRESS) {
        return false;
    }
    if (!read) {
        simulator->expectingRegisterAddress = true;
    }
    return true;
}

/** @brief Returns a dynamically controlled pressure byte or a stored register. */
static uint8_t readI2c(void* userData) {
    Bme280SimulatorState* simulator = (Bme280SimulatorState*)userData;
    const uint8_t measurementOffset =
        (uint8_t)(simulator->registerPointer - BME280_SIMULATOR_DATA_REGISTER);
    uint8_t value = simulator->registers[simulator->registerPointer];

    if (simulator->registerPointer >= BME280_SIMULATOR_DATA_REGISTER &&
        measurementOffset < BME280_SIMULATOR_PRESSURE_REGISTER_BYTE_COUNT) {
        updatePressureControl(simulator);
        const uint32_t rawPressure = simulator->pressureRawValue;
        if (measurementOffset == 0) {
            value = (uint8_t)(rawPressure >> BME280_SIMULATOR_PRESSURE_MSB_SHIFT);
        } else if (measurementOffset == 1) {
            value = (uint8_t)(rawPressure >> BME280_SIMULATOR_PRESSURE_LSB_SHIFT);
        } else {
            value = (uint8_t)((rawPressure & BME280_SIMULATOR_PRESSURE_XLSB_MASK) <<
                              BME280_SIMULATOR_PRESSURE_XLSB_SHIFT);
            value |= (uint8_t)(BME280_SIMULATOR_MEASUREMENT_DATA[2] &
                               BME280_SIMULATOR_PRESSURE_XLSB_MASK);
        }
    }

    ++simulator->registerPointer;
    return value;
}

/** @brief Selects a register or stores a byte written by the MCU. */
static bool writeI2c(void* userData, const uint8_t value) {
    Bme280SimulatorState* simulator = (Bme280SimulatorState*)userData;
    if (simulator->expectingRegisterAddress) {
        simulator->registerPointer = value;
        simulator->expectingRegisterAddress = false;
    } else {
        simulator->registers[simulator->registerPointer] = value;
        ++simulator->registerPointer;
    }
    return true;
}

/** @brief Ends the current I2C transaction without discarding its register pointer. */
static void disconnectI2c(void* userData) {
    Bme280SimulatorState* simulator = (Bme280SimulatorState*)userData;
    simulator->expectingRegisterAddress = false;
}

/** @brief Updates the raw pressure value from the Wokwi range control. */
static void updatePressureControl(void* userData) {
    Bme280SimulatorState* simulator = (Bme280SimulatorState*)userData;
    float pressureRaw = attr_read_float(simulator->pressureRawAttribute);
    if (pressureRaw < BME280_SIMULATOR_PRESSURE_MINIMUM_RAW) {
        pressureRaw = BME280_SIMULATOR_PRESSURE_MINIMUM_RAW;
    } else if (pressureRaw > BME280_SIMULATOR_PRESSURE_MAXIMUM_RAW) {
        pressureRaw = BME280_SIMULATOR_PRESSURE_MAXIMUM_RAW;
    }
    simulator->pressureRawValue = (uint32_t)pressureRaw;
}

/** @brief Initializes calibration, measurement data, control, and I2C interface. */
void chip_init(void) {
    memset(&bme280Simulator, 0, sizeof(bme280Simulator));
    bme280Simulator.registers[BME280_SIMULATOR_CHIP_ID_REGISTER] = BME280_SIMULATOR_CHIP_ID;
    memcpy(&bme280Simulator.registers[BME280_SIMULATOR_CALIBRATION_REGISTER],
           BME280_SIMULATOR_CALIBRATION_DATA, sizeof(BME280_SIMULATOR_CALIBRATION_DATA));
    memcpy(&bme280Simulator.registers[BME280_SIMULATOR_HUMIDITY_CALIBRATION_REGISTER],
           BME280_SIMULATOR_HUMIDITY_CALIBRATION_DATA,
           sizeof(BME280_SIMULATOR_HUMIDITY_CALIBRATION_DATA));
    memcpy(&bme280Simulator.registers[BME280_SIMULATOR_DATA_REGISTER],
           BME280_SIMULATOR_MEASUREMENT_DATA, sizeof(BME280_SIMULATOR_MEASUREMENT_DATA));
    bme280Simulator.pressureRawAttribute = attr_init_float(
        BME280_SIMULATOR_PRESSURE_CONTROL_NAME, BME280_SIMULATOR_PRESSURE_DEFAULT_RAW);
    updatePressureControl(&bme280Simulator);

    const i2c_config_t i2cConfiguration = {
        .address = BME280_SIMULATOR_I2C_ADDRESS,
        .scl = pin_init(BME280_SIMULATOR_SCL_PIN_NAME, INPUT_PULLUP),
        .sda = pin_init(BME280_SIMULATOR_SDA_PIN_NAME, INPUT_PULLUP),
        .connect = connectI2c,
        .read = readI2c,
        .write = writeI2c,
        .disconnect = disconnectI2c,
        .user_data = &bme280Simulator,
    };
    (void)i2c_init(&i2cConfiguration);
}