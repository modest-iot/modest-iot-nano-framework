/**
 * @file bh1750.chip.c
 * @brief Implements a controllable Wokwi BH1750 ambient-light sensor simulator.
 * @details Models the BH1750 power, reset, and continuous high-resolution commands
 *          and returns the selected lux value using the sensor's 1.2 raw-count factor.
 */

#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t illuminanceControl; ///< Interactive lux control exposed to scenarios.
    uint32_t i2cAvailabilityControl; ///< Interactive control for sensor disconnection tests.
    uint8_t readByteIndex; ///< Index of the next measurement byte returned over I2C.
    bool poweredOn; ///< Whether the sensor has received its power-on command.
    bool continuousMeasurementEnabled; ///< Whether high-resolution mode was selected.
} Bh1750SimulatorState;

enum {
    BH1750_SIMULATOR_I2C_ADDRESS = 0x23,
    BH1750_SIMULATOR_POWER_DOWN_COMMAND = 0x00,
    BH1750_SIMULATOR_POWER_ON_COMMAND = 0x01,
    BH1750_SIMULATOR_RESET_COMMAND = 0x07,
    BH1750_SIMULATOR_CONTINUOUS_HIGH_RESOLUTION_COMMAND = 0x10,
    BH1750_SIMULATOR_MAX_RAW_MEASUREMENT = UINT16_MAX,
    BH1750_SIMULATOR_MEASUREMENT_BYTE_COUNT = 2,
    BH1750_SIMULATOR_I2C_UNAVAILABLE = 0,
    BH1750_SIMULATOR_I2C_AVAILABLE = 1,
};

static const char BH1750_SIMULATOR_SDA_PIN_NAME[] = "SDA";
static const char BH1750_SIMULATOR_SCL_PIN_NAME[] = "SCL";
static const char BH1750_SIMULATOR_LUX_CONTROL_NAME[] = "lux";
static const char BH1750_SIMULATOR_I2C_AVAILABILITY_CONTROL_NAME[] = "available";
static const float BH1750_SIMULATOR_RAW_COUNTS_PER_LUX = 1.2f;

static Bh1750SimulatorState bh1750Simulator;

/** @brief Accepts the configured BH1750 address and resets the byte offset for reads. */
static bool connectI2c(void* userData, const uint32_t address, const bool read) {
    Bh1750SimulatorState* simulator = (Bh1750SimulatorState*)userData;
    if (address != BH1750_SIMULATOR_I2C_ADDRESS ||
        attr_read(simulator->i2cAvailabilityControl) == BH1750_SIMULATOR_I2C_UNAVAILABLE) {
        return false;
    }
    if (read) {
        if (!simulator->poweredOn || !simulator->continuousMeasurementEnabled) {
            return false;
        }
        simulator->readByteIndex = 0;
    }
    return true;
}

/** @brief Returns the current lux control as the BH1750's two-byte raw measurement. */
static uint8_t readI2c(void* userData) {
    Bh1750SimulatorState* simulator = (Bh1750SimulatorState*)userData;
    float illuminanceInLux = attr_read_float(simulator->illuminanceControl);
    if (illuminanceInLux < 0.0f) {
        illuminanceInLux = 0.0f;
    }

    const float rawMeasurement = illuminanceInLux * BH1750_SIMULATOR_RAW_COUNTS_PER_LUX;
    const uint16_t boundedMeasurement = rawMeasurement >= BH1750_SIMULATOR_MAX_RAW_MEASUREMENT
                                            ? BH1750_SIMULATOR_MAX_RAW_MEASUREMENT
                                            : (uint16_t)(rawMeasurement + 0.5f);
    const uint8_t shift = simulator->readByteIndex < BH1750_SIMULATOR_MEASUREMENT_BYTE_COUNT
                              ? (uint8_t)((BH1750_SIMULATOR_MEASUREMENT_BYTE_COUNT - 1U -
                                           simulator->readByteIndex) * 8U)
                              : 0;
    ++simulator->readByteIndex;
    return (uint8_t)(boundedMeasurement >> shift);
}

/** @brief Applies the supported BH1750 command bytes. */
static bool writeI2c(void* userData, const uint8_t command) {
    Bh1750SimulatorState* simulator = (Bh1750SimulatorState*)userData;
    switch (command) {
        case BH1750_SIMULATOR_POWER_DOWN_COMMAND:
            simulator->poweredOn = false;
            simulator->continuousMeasurementEnabled = false;
            break;
        case BH1750_SIMULATOR_POWER_ON_COMMAND:
            simulator->poweredOn = true;
            break;
        case BH1750_SIMULATOR_RESET_COMMAND:
            simulator->readByteIndex = 0;
            break;
        case BH1750_SIMULATOR_CONTINUOUS_HIGH_RESOLUTION_COMMAND:
            simulator->continuousMeasurementEnabled = true;
            break;
        default:
            return false;
    }
    return true;
}

/** @brief Completes the I2C transaction without additional state changes. */
static void disconnectI2c(void* userData) {
    (void)userData;
}

/** @brief Initializes the I2C interface and the interactive illuminance control. */
void chip_init(void) {
    bh1750Simulator.illuminanceControl = attr_init_float(BH1750_SIMULATOR_LUX_CONTROL_NAME, 200.0f);
    bh1750Simulator.i2cAvailabilityControl = attr_init(
        BH1750_SIMULATOR_I2C_AVAILABILITY_CONTROL_NAME, BH1750_SIMULATOR_I2C_AVAILABLE);
    bh1750Simulator.readByteIndex = 0;
    bh1750Simulator.poweredOn = false;
    bh1750Simulator.continuousMeasurementEnabled = false;

    const i2c_config_t i2cConfiguration = {
        .address = BH1750_SIMULATOR_I2C_ADDRESS,
        .scl = pin_init(BH1750_SIMULATOR_SCL_PIN_NAME, INPUT_PULLUP),
        .sda = pin_init(BH1750_SIMULATOR_SDA_PIN_NAME, INPUT_PULLUP),
        .connect = connectI2c,
        .read = readI2c,
        .write = writeI2c,
        .disconnect = disconnectI2c,
        .user_data = &bh1750Simulator,
    };
    (void)i2c_init(&i2cConfiguration);
}
