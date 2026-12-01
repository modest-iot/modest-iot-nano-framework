#ifndef ENVIRONMENTAL_GAS_SENSOR_H
#define ENVIRONMENTAL_GAS_SENSOR_H

/**
 * @file EnvironmentalGasSensor.h
 * @brief Declares the BME680-compatible environmental gas sensor adapter.
 * @ingroup sensors_module
 * @copyright (c) 2025-2026 Angel Velasquez
 */

#include "BmeEnvironmentalSensor.h"

/**
 * @brief Event-driven adapter for a BME680-compatible environmental gas sensor.
 *
 * The sensor provides factory-calibrated readings for temperature, humidity,
 * atmospheric pressure, and gas resistance (VOC detection) via I²C. On each
 * @ref Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER request, the adapter reads
 * all four values, applies Bosch compensation formulas, and emits
 * @ref Sensor::DATA_READ_EVENT_IDENTIFIER when any value changes beyond the
 * configured epsilon thresholds.
 *
 * Initialization reads the factory calibration coefficients from non-volatile
 * registers. Check isInitialized() before relying on readings.
 *
 * @note The BME680 ADDR pin selects @ref DEFAULT_I2C_ADDRESS (low) or
 *       @ref ALTERNATE_I2C_ADDRESS (high). Legacy constructors initialize
 *       Wire; the injected-bus constructor performs no hardware I/O.
 * @see BmeEnvironmentalSensor
 */
class EnvironmentalGasSensor : public BmeEnvironmentalSensor {
protected:
    /** @name BME680 Gas Calibration Coefficients */
    //@{
    int8_t digG1;  ///< Gas heater calibration coefficient GH1.
    int16_t digG2; ///< Gas heater calibration coefficient GH2.
    int8_t digG3;  ///< Gas heater calibration coefficient GH3.
    int8_t resHeatValue; ///< Factory heater-resistance calibration value.
    uint8_t resHeatRange; ///< Factory heater-resistance range.
    int8_t rangeSwitchError; ///< Factory gas-range switching error.
    uint16_t rawGasResistance; ///< Raw gas ADC value captured with the environmental field.
    uint8_t gasRange; ///< Gas ADC range captured with the environmental field.
    bool gasMeasurementValid; ///< Whether the field reports valid, stable gas-heater data.
    bool measurementPending; ///< Whether a forced measurement was triggered and is awaiting a field.
    //@} // BME680 Gas Calibration Coefficients

    float cachedGasResistanceInKOhms;      ///< Cached gas resistance in kilo-ohms.
    float lastNotifiedGasResistanceInKOhms; ///< Last-notified gas resistance for change detection.

    /** @name Gas Resistance Change Detection */
    //@{
    static constexpr float GAS_RESISTANCE_CHANGE_EPSILON = 1000.0f; ///< Minimum gas resistance change to emit event (kΩ).
    static constexpr float INITIAL_CACHED_GAS_RESISTANCE_IN_KOHMS = 0.0f; ///< Initial cached gas resistance.
    static constexpr float INITIAL_LAST_NOTIFIED_GAS_RESISTANCE_IN_KOHMS = -1.0f; ///< Initial last-notified gas resistance sentinel.
    //@} // Gas Resistance Change Detection

    /** @name BME680 Chip-Specific Configuration */
    //@{
    static constexpr uint8_t BME680_CHIP_ID_VALUE = 0x61; ///< BME680 chip ID value.
    static constexpr uint8_t BME680_MODE_FORCED = 0x01; ///< Forced measurement mode.
    static constexpr uint8_t BME680_VARIANT_ID_REGISTER = 0xF0; ///< BME variant ID register.
    static constexpr uint8_t BME680_LOW_GAS_VARIANT_ID = 0x00; ///< Supported BME680 low-gas-range variant.
    static constexpr uint8_t BME680_REGISTER_FIELD_0 = 0x1D; ///< First BME680 measurement-field register.
    static constexpr uint8_t BME680_FIELD_BYTE_COUNT = 17; ///< BME680 measurement-field width.
    static constexpr uint8_t BME680_REGISTER_RES_HEAT_0 = 0x5A; ///< Heater-resistance register.
    static constexpr uint8_t BME680_REGISTER_GAS_WAIT_0 = 0x64; ///< Gas-heater duration register.
    static constexpr uint8_t BME680_REGISTER_CTRL_GAS_1 = 0x71; ///< Gas-heater control register.
    static constexpr uint8_t BME680_REGISTER_CTRL_HUM = 0x72; ///< Humidity oversampling register.
    static constexpr uint8_t BME680_REGISTER_CTRL_MEAS = 0x74; ///< Measurement control register.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_1_REGISTER = 0x8A; ///< First factory calibration block.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_1_BYTE_COUNT = 23; ///< First calibration block width.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_2_REGISTER = 0xE1; ///< Second factory calibration block.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_2_BYTE_COUNT = 14; ///< Second calibration block width.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_3_REGISTER = 0x00; ///< Third factory calibration block.
    static constexpr uint8_t BME680_CALIBRATION_BLOCK_3_BYTE_COUNT = 5; ///< Third calibration block width.
    static constexpr uint8_t BME680_NEW_DATA_MASK = 0x80; ///< New measurement available bit.
    static constexpr uint8_t BME680_GAS_VALID_MASK = 0x20; ///< Gas ADC data valid bit.
    static constexpr uint8_t BME680_HEATER_STABLE_MASK = 0x10; ///< Gas heater stable bit.
    static constexpr uint8_t BME680_GAS_RANGE_MASK = 0x0F; ///< Gas ADC range field mask.
    static constexpr uint8_t BME680_GAS_VALUE_SHIFT = 2; ///< Raw gas ADC packing shift.
    static constexpr uint8_t BME680_GAS_VALUE_MSB_INDEX = 13; ///< Raw gas ADC MSB field offset.
    static constexpr uint8_t BME680_GAS_VALUE_LSB_INDEX = 14; ///< Raw gas ADC LSB/range field offset.
    static constexpr uint8_t BME680_FIELD_STATUS_INDEX = 0; ///< Field status and gas-index byte offset.
    static constexpr uint8_t BME680_PRESSURE_MSB_INDEX = 2; ///< Raw pressure field offset.
    static constexpr uint8_t BME680_TEMPERATURE_MSB_INDEX = 5; ///< Raw temperature field offset.
    static constexpr uint8_t BME680_HUMIDITY_MSB_INDEX = 8; ///< Raw humidity field offset.
    static constexpr uint8_t BME680_REGISTER_VALUE_COUNT = 2; ///< Register address/value write length.
    static constexpr uint8_t BME680_GAS_RUN_ENABLED = 0x10; ///< Enable low-range gas measurement.
    static constexpr uint8_t BME680_SLEEP_MODE = 0x00; ///< Sleep mode value for CTRL_MEAS.
    static constexpr uint16_t BME680_HEATER_TARGET_IN_CELSIUS = 320; ///< Gas-heater target temperature.
    static constexpr uint8_t BME680_AMBIENT_TEMPERATURE_IN_CELSIUS = 25; ///< Ambient temperature estimate.
    static constexpr uint16_t BME680_HEATER_MAXIMUM_TEMPERATURE_IN_CELSIUS = 400; ///< Heater target limit.
    static constexpr uint16_t BME680_HEATER_DURATION_IN_MILLISECONDS = 150; ///< Single-shot heater duration.
    static constexpr uint8_t BME680_GAS_WAIT_DURATION_MAXIMUM = 0x3F; ///< Encoded gas-wait duration maximum.
    static constexpr uint8_t BME680_GAS_WAIT_FACTOR_SHIFT = 6; ///< Gas-wait multiplier bit offset.
    static constexpr uint8_t BME680_GAS_WAIT_FACTOR_MULTIPLIER = 4; ///< Gas-wait multiplier radix.
    static constexpr uint8_t BME680_HEATER_RANGE_MASK = 0x30; ///< Heater resistance range mask.
    static constexpr uint8_t BME680_HEATER_RANGE_SHIFT = 4; ///< Heater range bit offset.
    static constexpr uint8_t BME680_RANGE_SWITCH_ERROR_MASK = 0xF0; ///< Gas range-switch error mask.
    static constexpr uint8_t BME680_RANGE_SWITCH_ERROR_SHIFT = 4; ///< Gas range-switch error offset.
    static constexpr uint8_t BME680_RANGE_SWITCH_ERROR_DIVISOR = 16; ///< Signed range-switch error divisor.
    static constexpr uint8_t BME680_COEFFICIENT_T2_LSB_INDEX = 0;
    static constexpr uint8_t BME680_COEFFICIENT_T3_INDEX = 2;
    static constexpr uint8_t BME680_COEFFICIENT_P1_LSB_INDEX = 4;
    static constexpr uint8_t BME680_COEFFICIENT_P2_LSB_INDEX = 6;
    static constexpr uint8_t BME680_COEFFICIENT_P3_INDEX = 8;
    static constexpr uint8_t BME680_COEFFICIENT_P4_LSB_INDEX = 10;
    static constexpr uint8_t BME680_COEFFICIENT_P5_LSB_INDEX = 12;
    static constexpr uint8_t BME680_COEFFICIENT_P6_INDEX = 15;
    static constexpr uint8_t BME680_COEFFICIENT_P7_INDEX = 14;
    static constexpr uint8_t BME680_COEFFICIENT_P8_LSB_INDEX = 18;
    static constexpr uint8_t BME680_COEFFICIENT_P9_LSB_INDEX = 20;
    static constexpr uint8_t BME680_COEFFICIENT_P10_INDEX = 22;
    static constexpr uint8_t BME680_COEFFICIENT_H1_MSB_INDEX = 25;
    static constexpr uint8_t BME680_COEFFICIENT_H1_LSB_INDEX = 24;
    static constexpr uint8_t BME680_COEFFICIENT_H2_MSB_INDEX = 23;
    static constexpr uint8_t BME680_COEFFICIENT_H2_LSB_INDEX = 24;
    static constexpr uint8_t BME680_COEFFICIENT_H3_INDEX = 26;
    static constexpr uint8_t BME680_COEFFICIENT_H4_INDEX = 27;
    static constexpr uint8_t BME680_COEFFICIENT_H5_INDEX = 28;
    static constexpr uint8_t BME680_COEFFICIENT_H6_INDEX = 29;
    static constexpr uint8_t BME680_COEFFICIENT_H7_INDEX = 30;
    static constexpr uint8_t BME680_COEFFICIENT_T1_LSB_INDEX = 31;
    static constexpr uint8_t BME680_COEFFICIENT_T1_MSB_INDEX = 32;
    static constexpr uint8_t BME680_COEFFICIENT_G2_LSB_INDEX = 33;
    static constexpr uint8_t BME680_COEFFICIENT_G2_MSB_INDEX = 34;
    static constexpr uint8_t BME680_COEFFICIENT_G1_INDEX = 35;
    static constexpr uint8_t BME680_COEFFICIENT_G3_INDEX = 36;
    static constexpr uint8_t BME680_COEFFICIENT_RES_HEAT_VALUE_INDEX = 37;
    static constexpr uint8_t BME680_COEFFICIENT_RES_HEAT_RANGE_INDEX = 39;
    static constexpr uint8_t BME680_COEFFICIENT_RANGE_SWITCH_ERROR_INDEX = 41;
    static constexpr uint8_t BME680_COEFFICIENT_BLOCK_1_OFFSET = 23;
    static constexpr uint8_t BME680_COEFFICIENT_BLOCK_2_OFFSET = 37;
    static constexpr uint8_t BME680_COEFFICIENT_TOTAL_BYTE_COUNT = 42;
    static constexpr uint8_t BME680_CONTROL_HUMIDITY_OSRS_16 = 0x05;
    static constexpr uint8_t BME680_GAS_ADC_MAXIMUM_RANGE = 15;
    //@} // BME680 Chip-Specific Configuration

    /** @name BME680 Gas Resistance Calculation */
    //@{
    static constexpr float BME680_GAS_RESISTANCE_ADC_OFFSET = 512.0f;
    static constexpr float BME680_GAS_RESISTANCE_RANGE_ERROR_SCALE = 5.0f;
    static constexpr float BME680_GAS_RESISTANCE_BASE_SCALE = 1340.0f;
    static constexpr float BME680_GAS_RESISTANCE_SCALE = 0.000000125f;
    static constexpr float BME680_GAS_RESISTANCE_LOOKUP_DIVISOR = 100.0f;
    static constexpr float BME680_GAS_RESISTANCE_BASE_FACTOR = 1.0f;
    static constexpr float BME680_GAS_RESISTANCE_ZERO = 0.0f;
    static constexpr float BME680_OHMS_TO_KOHMS = 1000.0f; ///< Ohms to kilo-ohms conversion factor.
    static constexpr float BME680_HUMIDITY_TEMPERATURE_SCALE = 5120.0f;
    static constexpr float BME680_HUMIDITY_H1_SCALE = 16.0f;
    static constexpr float BME680_HUMIDITY_H3_SCALE = 2.0f;
    static constexpr float BME680_HUMIDITY_H2_SCALE = 262144.0f;
    static constexpr float BME680_HUMIDITY_H4_SCALE = 16384.0f;
    static constexpr float BME680_HUMIDITY_H5_SCALE = 1048576.0f;
    static constexpr float BME680_HUMIDITY_H6_SCALE = 16384.0f;
    static constexpr float BME680_HUMIDITY_H7_SCALE = 2097152.0f;
    static constexpr float BME680_HUMIDITY_MAX_PERCENTAGE = 100.0f;
    static constexpr float BME680_HUMIDITY_MIN_PERCENTAGE = 0.0f;
    static constexpr float BME680_HEATER_GH1_DIVISOR = 16.0f;
    static constexpr float BME680_HEATER_GH2_DIVISOR = 32768.0f;
    static constexpr float BME680_HEATER_GH3_DIVISOR = 1024.0f;
    static constexpr float BME680_HEATER_GH2_SCALE = 0.0005f;
    static constexpr float BME680_HEATER_GH2_OFFSET = 0.00235f;
    static constexpr float BME680_HEATER_GH1_OFFSET = 49.0f;
    static constexpr float BME680_HEATER_RESISTANCE_SCALE = 3.4f;
    static constexpr float BME680_HEATER_RESISTANCE_OFFSET = 25.0f;
    static constexpr float BME680_HEATER_RANGE_BASE = 4.0f;
    static constexpr float BME680_HEATER_VALUE_SCALE = 0.002f;
    static constexpr float BME680_HEATER_VALUE_BASE = 1.0f;
    static constexpr float BME680_HEATER_ROUNDING_OFFSET = 0.5f;
    static constexpr float BME680_HEATER_FLOAT_ONE = 1.0f;
    static constexpr float BME680_HEATER_FLOAT_RESISTANCE_MULTIPLIER = 4.0f;
    static constexpr int32_t BME680_HEATER_GH1_INTEGER_OFFSET = 784;
    static constexpr int32_t BME680_HEATER_GH2_INTEGER_OFFSET = 154009;
    static constexpr int32_t BME680_HEATER_INTEGER_SCALE = 131;
    static constexpr int32_t BME680_HEATER_INTEGER_DIVISOR = 100;
    static constexpr int32_t BME680_HEATER_INTEGER_BASE = 65536;
    static constexpr int32_t BME680_HEATER_INTEGER_OFFSET = 250;
    static constexpr int32_t BME680_HEATER_INTEGER_MULTIPLIER = 34;
    static constexpr int32_t BME680_HEATER_INTEGER_ROUNDING_OFFSET = 50;
    static constexpr uint8_t BME680_GAS_WAIT_FACTOR_MAXIMUM = 3;
    //@} // BME680 Gas Resistance Calculation
    //@} // BME680 Gas Resistance Calculation

    [[nodiscard]] bool readCalibrationData() override;
    bool readRawData(int32_t& rawTemperature, int32_t& rawPressure, uint16_t& rawHumidity) override;
    [[nodiscard]] bool configureGasMeasurement();
    [[nodiscard]] bool triggerMeasurement();
    [[nodiscard]] bool writeRegister(uint8_t registerAddress, uint8_t value);
    [[nodiscard]] uint8_t calculateHeaterResistance(uint16_t heaterTemperature) const;
    [[nodiscard]] uint8_t encodeGasWaitDuration(uint16_t durationInMilliseconds) const;

    /**
     * @brief Compensates raw gas resistance reading.
     * @param rawGasResistance Raw 20-bit gas ADC value.
     * @param gasRange Gas ADC range (0-15).
     * @return Compensated gas resistance in kilo-ohms.
     */
    float compensateGasResistance(uint16_t rawGasResistance, uint8_t gasRange) const;
    float compensateHumidity(uint16_t rawHumidity) const override;

    /**
     * @brief Handles measurement requests and emits data-read events.
     * @param event Request event to inspect and, when applicable, replace with a
     *              data-read event or the propagation-suppression identifier.
     * @details Non-measurement events are left unchanged. A measurement request is
     *          suppressed while uninitialized, on read failure, or when no value
     *          has changed beyond the epsilon thresholds.
     * @runs_on{sampler}
     */
    void processEvent(Event& event) override;

    [[nodiscard]] uint32_t getDefaultSamplingIntervalInMilliseconds() const override;
    [[nodiscard]] uint32_t getMinimalSamplingIntervalInMilliseconds() const override;

public:
    /// Default sampling interval in milliseconds.
    static constexpr uint32_t DEFAULT_SAMPLING_INTERVAL_IN_MILLISECONDS = 2000;
    /// Minimum sampling interval in milliseconds.
    static constexpr uint32_t MINIMUM_SAMPLING_INTERVAL_IN_MILLISECONDS = 500;

    /**
     * @brief Constructs and initializes a BME680-compatible sensor adapter using legacy Wire access.
     * @param signalGpioPin Framework source identifier attached to emitted events;
     *                       this sensor communicates over I2C and does not use it
     *                       as a GPIO pin.
     * @param i2cAddress Sensor's 7-bit I2C address; use
     *                   @ref DEFAULT_I2C_ADDRESS or @ref ALTERNATE_I2C_ADDRESS.
     * @param parentHandler Optional handler that receives emitted events.
     * @note Calls Wire.begin() and attempts initialize(); inspect isInitialized()
     *       to determine whether initialization succeeded.
     */
    explicit EnvironmentalGasSensor(int signalGpioPin, uint8_t i2cAddress = DEFAULT_I2C_ADDRESS,
                                    EventHandler* parentHandler = nullptr);

    /**
     * @brief Constructs a configuration-only BME680 adapter using a shared bus.
     * @param bus Non-owning I2C bus reference; it must outlive this sensor.
     * @param signalGpioPin Framework source identifier attached to emitted events.
     * @param i2cAddress Sensor's 7-bit I2C address; use @ref DEFAULT_I2C_ADDRESS
     *                   or @ref ALTERNATE_I2C_ADDRESS.
     * @param parentHandler Optional handler that receives emitted events.
     * @note Performs no hardware I/O. Start @p bus before calling @ref start.
     */
    explicit EnvironmentalGasSensor(I2cBus& bus, int signalGpioPin,
                                    uint8_t i2cAddress = DEFAULT_I2C_ADDRESS,
                                    EventHandler* parentHandler = nullptr);

    /// Releases the adapter; the shared Wire interface is not shut down.
    ~EnvironmentalGasSensor() override = default;

    /**
     * @brief Retries the BME680 initialization sequence.
     * @return @c true if the chip ID and calibration data were read successfully.
     * @details Reads the chip ID to verify connectivity, then reads all calibration
     *          coefficients. On success, configures the sensor for forced mode.
     */
    bool initialize();

    /**
     * @brief Starts the sensor on its configured transport.
     * @return @c true if the chip ID, calibration data, and mode setup succeeded.
     * @note For the injected path, the bus must already be started. The last
     *       transaction detail is available through @ref getLastI2cResult.
     */
    bool start();

    /**
     * @brief Returns the gas resistance from the most recent successful sample.
     * @return Gas resistance in kilo-ohms (kΩ).
     * @warning Check isInitialized() first; before initialization this returns 0.
     */
    [[nodiscard]] float getGasResistanceInKOhms() const;
};

#endif // ENVIRONMENTAL_GAS_SENSOR_H
