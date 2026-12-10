#ifndef BME_ENVIRONMENTAL_SENSOR_H
#define BME_ENVIRONMENTAL_SENSOR_H

/**
 * @file BmeEnvironmentalSensor.h
 * @brief Declares the abstract base class for Bosch BME280/BME680 environmental sensors.
 * @ingroup sensors_module
 * @copyright (c) 2025-2026 Angel Velasquez
 */

#include "Sensor.h"
#include "I2cBus.h"
#include <Arduino.h>
#include <Wire.h>
#include <cstddef>
#include <cstdint>

/**
 * @brief Abstract base class for Bosch BME280/BME680 environmental sensors.
 *
 * Encapsulates the shared Bosch compensation formulas for temperature, humidity,
 * and pressure, as well as the I²C calibration data reading and register access
 * patterns common to both BME280 and BME680 chips.
 *
 * Subclasses provide chip-specific initialization (chip ID, mode configuration),
 * raw data reading (register addresses, byte counts), and optional extra values
 * (e.g., gas resistance in BME680).
 *
 * @note Legacy constructors initialize the shared Arduino I2C interface.
 *       Injected-bus constructors are configuration-only.
 * @see PthSensor
 * @see EnvironmentalGasSensor
 */
class BmeEnvironmentalSensor : public Sensor {
protected:
    /**
     * @brief Constructs a Bosch environmental sensor adapter.
     * @param signalGpioPin Framework source identifier attached to emitted events.
     * @param i2cAddress Sensor's 7-bit I2C address.
     * @param parentHandler Optional handler that receives emitted events.
     * @note Calls Wire.begin() and initializes all calibration coefficients to zero.
     */
    explicit BmeEnvironmentalSensor(int signalGpioPin, uint8_t i2cAddress,
                                    EventHandler* parentHandler = nullptr);

    /**
     * @brief Constructs a configuration-only BME adapter using a shared bus.
     * @param bus Non-owning bus reference; it must outlive this sensor.
     * @param signalGpioPin Framework source identifier attached to emitted events.
     * @param i2cAddress Sensor's 7-bit I2C address.
     * @param parentHandler Optional handler that receives emitted events.
     * @note Performs no hardware I/O. The owning device must start @p bus before
     *       invoking the concrete sensor's @c start() method.
     */
    explicit BmeEnvironmentalSensor(I2cBus& bus, int signalGpioPin, uint8_t i2cAddress,
                                    EventHandler* parentHandler = nullptr);

    /**
     * @brief Constructs a BME adapter with an optional shared bus pointer.
     * @param bus Non-owning bus pointer; null selects the legacy global @c Wire path.
     * @param signalGpioPin Framework source identifier attached to emitted events.
     * @param i2cAddress Sensor's 7-bit I2C address.
     * @param parentHandler Optional handler that receives emitted events.
     * @note A non-null bus is stored without performing hardware I/O; start it
     *       before invoking the concrete sensor's @c start() method.
     */
    explicit BmeEnvironmentalSensor(I2cBus* bus, int signalGpioPin, uint8_t i2cAddress,
                                    EventHandler* parentHandler = nullptr);

    I2cBus* bus; ///< Non-owning bus for the explicit injection path; null selects legacy Wire access.
    mutable I2cResult lastI2cResult; ///< Result of the most recent low-level transaction.
    uint8_t i2cAddress; ///< Configured BME 7-bit I2C address.

    /** @name BME Factory Calibration Coefficients */
    //@{
    uint16_t digT1; ///< Temperature calibration coefficient T1.
    int16_t digT2;  ///< Temperature calibration coefficient T2.
    int16_t digT3;  ///< Temperature calibration coefficient T3.
    uint16_t digP1; ///< Pressure calibration coefficient P1.
    int16_t digP2;  ///< Pressure calibration coefficient P2.
    int16_t digP3;  ///< Pressure calibration coefficient P3.
    int16_t digP4;  ///< Pressure calibration coefficient P4.
    int16_t digP5;  ///< Pressure calibration coefficient P5.
    int16_t digP6;  ///< Pressure calibration coefficient P6.
    int16_t digP7;  ///< Pressure calibration coefficient P7.
    int16_t digP8;  ///< Pressure calibration coefficient P8.
    int16_t digP9;  ///< Pressure calibration coefficient P9.
    uint8_t digP10; ///< BME680 pressure calibration coefficient P10; zero for BME280.
    uint16_t digH1; ///< Humidity calibration coefficient H1.
    int16_t digH2;  ///< Humidity calibration coefficient H2.
    int16_t digH3;  ///< Humidity calibration coefficient H3.
    int16_t digH4;  ///< Humidity calibration coefficient H4.
    int16_t digH5;  ///< Humidity calibration coefficient H5.
    uint8_t digH6;  ///< Humidity calibration coefficient H6.
    int8_t digH7;   ///< BME680 humidity calibration coefficient H7; zero for BME280.
    //@} // BME Factory Calibration Coefficients

    int32_t tFine; ///< Internal temperature for compensation (5 Q8 format).

    /** @name Cached Readings */
    //@{
    float cachedTemperatureInCelsius;      ///< Cached temperature in degrees Celsius.
    float cachedHumidityInPercentage;      ///< Cached relative humidity in percentage.
    float cachedPressureInHectopascals;    ///< Cached atmospheric pressure in hectopascals.
    //@} // Cached Readings

    /** @name Last-Notified Readings */
    //@{
    float lastNotifiedTemperatureInCelsius;      ///< Last-notified temperature for change detection.
    float lastNotifiedHumidityInPercentage;      ///< Last-notified humidity for change detection.
    float lastNotifiedPressureInHectopascals;    ///< Last-notified pressure for change detection.
    //@} // Last-Notified Readings

    bool initialized; ///< Whether calibration data was read successfully.

    /** @name Change Detection Epsilon Thresholds */
    //@{
    static constexpr float TEMPERATURE_CHANGE_EPSILON = 0.1f; ///< Minimum temperature change to emit event (°C).
    static constexpr float HUMIDITY_CHANGE_EPSILON = 0.1f;    ///< Minimum humidity change to emit event (%).
    static constexpr float PRESSURE_CHANGE_EPSILON = 0.1f;    ///< Minimum pressure change to emit event (hPa).
    //@} // Change Detection Epsilon Thresholds

    /** @name Initial Cached Values */
    //@{
    static constexpr float INITIAL_CACHED_TEMPERATURE_IN_CELSIUS = 0.0f; ///< Initial cached temperature.
    static constexpr float INITIAL_CACHED_HUMIDITY_IN_PERCENTAGE = 0.0f; ///< Initial cached humidity.
    static constexpr float INITIAL_CACHED_PRESSURE_IN_HECTOPASCALS = 0.0f; ///< Initial cached pressure.
    //@} // Initial Cached Values

    /** @name Initial Last-Notified Values */
    //@{
    static constexpr float INITIAL_LAST_NOTIFIED_TEMPERATURE_IN_CELSIUS = -1.0f; ///< Initial last-notified temperature sentinel.
    static constexpr float INITIAL_LAST_NOTIFIED_HUMIDITY_IN_PERCENTAGE = -1.0f; ///< Initial last-notified humidity sentinel.
    static constexpr float INITIAL_LAST_NOTIFIED_PRESSURE_IN_HECTOPASCALS = -1.0f; ///< Initial last-notified pressure sentinel.
    //@} // Initial Last-Notified Values

    static constexpr int PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER = -1; ///< Event identifier used internally to prevent propagation.

    /// Shared BME I2C register addresses (identical for BME280 and BME680).
    static constexpr uint8_t BME_REGISTER_CONTROL_MEASUREMENT = 0xF4;
    static constexpr uint8_t BME_REGISTER_HUMIDITY = 0xF5;
    static constexpr uint8_t BME_REGISTER_DATA = 0xF7;
    static constexpr uint8_t BME_REGISTER_CALIBRATION_START = 0x88;
    static constexpr uint8_t BME_REGISTER_CALIBRATION_HUMIDITY = 0xE1;
    static constexpr uint8_t BME_REGISTER_CHIP_ID = 0xD0;

    /// Shared BME configuration constants.
    static constexpr uint8_t BME_TEMPERATURE_OVERSAMPLING_X16 = 0x05;
    static constexpr uint8_t BME_PRESSURE_OVERSAMPLING_X16 = 0x05;
    static constexpr uint8_t BME_HUMIDITY_OVERSAMPLING_X16 = 0x05;
    static constexpr uint8_t BME_STANDBY_0_5_MS = 0x00;
    static constexpr uint8_t BME_FILTER_COEFFICIENT_X16 = 0x05;

    /// Shared BME data register layout.
    static constexpr uint8_t BME_CALIBRATION_TEMP_PRESSURE_BYTE_COUNT = 26;
    static constexpr uint8_t BME_CALIBRATION_HUMIDITY_BYTE_COUNT = 7;
    static constexpr uint8_t BME_RAW_DATA_BYTE_COUNT = 8;
    static constexpr uint8_t BME_RAW_DATA_SKIP_BYTE_COUNT = 3;
    static constexpr uint8_t BME_RAW_DATA_SHIFT_MSB = 12;
    static constexpr uint8_t BME_RAW_DATA_SHIFT_LSB = 4;

    /// Barometric altitude formula constants.
    static constexpr float ALTITUDE_SCALE_HEIGHT_IN_METERS = 44330.0f;
    static constexpr float ALTITUDE_BAROMETRIC_EXPONENT = 0.1903f;

    /// Divisors for the corresponding terms in Bosch's BME280/BME680 temperature formula.
    static constexpr float BME_TEMPERATURE_LINEAR_RAW_DATA_DIVISOR = 16384.0f;
    static constexpr float BME_TEMPERATURE_LINEAR_REFERENCE_DIVISOR = 1024.0f;
    static constexpr float BME_TEMPERATURE_QUADRATIC_RAW_DATA_DIVISOR = 131072.0f;
    static constexpr float BME_TEMPERATURE_QUADRATIC_REFERENCE_DIVISOR = 8192.0f;
    static constexpr float BME_TEMPERATURE_CELSIUS_CONVERSION_DIVISOR = 5120.0f;

    /// BME pressure compensation constants, named for their terms in Bosch's formula.
    static constexpr float BME_PRESS_COMPENSATION_DIVISOR_2 = 2.0f;
    static constexpr float BME_PRESS_COMPENSATION_OFFSET = 64000.0f;
    static constexpr float BME_PRESSURE_COMPENSATION_NORMALIZATION_DIVISOR = 32768.0f;
    static constexpr float BME_PRESSURE_P4_COEFFICIENT_SCALE = 65536.0f;
    static constexpr float BME_PRESS_COMPENSATION_DIVISOR_4 = 4.0f;
    static constexpr float BME_PRESSURE_P2_P3_COEFFICIENT_DIVISOR = 524288.0f;
    static constexpr float BME_PRESS_RAW_OFFSET = 1048576.0f;
    static constexpr float BME_PRESSURE_OFFSET_CORRECTION_FIXED_POINT_DIVISOR = 4096.0f;
    static constexpr float BME_PRESS_SCALING_FACTOR = 6250.0f;
    static constexpr float BME_PRESS_OVERFLOW_PROTECTION = 2147483648.0f;
    static constexpr float BME_PRESS_DIVISOR_16 = 16.0f;
    static constexpr float BME_PRESS_TO_HECTOPASCALS = 100.0f;
    static constexpr float BME_PRESS_P10_SCALE = 131072.0f;
    static constexpr float BME_PRESS_P10_DIVISOR = 256.0f;

    /// Divisors for the corresponding calibration terms in Bosch's humidity formula.
    static constexpr float BME_HUMID_COMPENSATION_OFFSET = 76800.0f;
    static constexpr float BME_HUMIDITY_H4_COEFFICIENT_DIVISOR = 64.0f;
    static constexpr float BME_HUMIDITY_H5_COEFFICIENT_DIVISOR = 16384.0f;
    static constexpr float BME_HUMIDITY_H2_COEFFICIENT_DIVISOR = 65536.0f;
    static constexpr float BME_HUMIDITY_H3_H6_COEFFICIENT_DIVISOR = 67108864.0f;
    static constexpr float BME_HUMIDITY_H1_COEFFICIENT_DIVISOR = 524288.0f;
    static constexpr float BME_HUMIDITY_MAX_PERCENTAGE = 100.0f;
    static constexpr float BME_HUMIDITY_MIN_PERCENTAGE = 0.0f;

    /**
     * @brief Reads a 16-bit little-endian value from the sensor.
     * @param registerAddress BME register address.
     * @return 16-bit value read from the sensor.
     */
    [[nodiscard]] int16_t readRegister16(uint8_t registerAddress) const;
    [[nodiscard]] bool readRegister8(uint8_t registerAddress, uint8_t& value) const;
    [[nodiscard]] I2cResult readBytes(uint8_t registerAddress, uint8_t* bytes, std::size_t length) const;
    [[nodiscard]] I2cResult writeBytes(const uint8_t* bytes, std::size_t length) const;

    /**
     * @brief Reads the shared factory calibration coefficients (digT1-3, digP1-9, digH1-6).
     * @return @c true if all calibration registers were read successfully.
     * @details Reads 26 bytes for temperature/pressure and 7 bytes for humidity.
     *          Subclasses that need additional coefficients (e.g., gas) should
     *          extend this method or read them separately.
     */
    [[nodiscard]] virtual bool readCalibrationData();

    /**
     * @brief Reads raw temperature, pressure, and humidity data.
     * @param rawTemperature Output receiving raw temperature (20-bit).
     * @param rawPressure Output receiving raw pressure (20-bit).
     * @param rawHumidity Output receiving raw humidity (16-bit).
     * @return @c true if all 8 data bytes were read successfully.
     * @details The register frame stores pressure first, then temperature, then humidity.
     */
    virtual bool readRawData(int32_t& rawTemperature, int32_t& rawPressure, uint16_t& rawHumidity);

    /**
     * @brief Compensates raw temperature reading.
     * @param rawTemperature Raw 20-bit temperature value.
     * @return Compensated temperature in degrees Celsius.
     * @details Updates tFine for use by pressure compensation.
     */
    float compensateTemperature(int32_t rawTemperature);

    /**
     * @brief Compensates raw pressure reading.
     * @param rawPressure Raw 20-bit pressure value.
     * @return Compensated pressure in hectopascals.
     * @details Requires tFine to be set by compensateTemperature first.
     */
    float compensatePressure(int32_t rawPressure) const;

    /**
     * @brief Compensates raw humidity reading.
     * @param rawHumidity Raw 16-bit humidity value.
     * @return Compensated humidity in percentage.
     * @details Requires tFine to be set by compensateTemperature first.
     */
    virtual float compensateHumidity(uint16_t rawHumidity) const;

public:
    /// Default BME address when SDO is low.
    static constexpr uint8_t DEFAULT_I2C_ADDRESS = 0x76;
    /// Alternate BME address when SDO is high.
    static constexpr uint8_t ALTERNATE_I2C_ADDRESS = 0x77;

    /// Releases the adapter; the shared Wire interface is not shut down.
    ~BmeEnvironmentalSensor() override = 0;

    /**
     * @brief Reports the result of the most recent initialization attempt.
     * @return @c true if calibration data was read successfully.
     */
    [[nodiscard]] bool isInitialized() const;

    /**
     * @brief Returns the result of the most recent bus transaction.
     * @return The low-level I2C status and transferred/expected byte counts.
     */
    [[nodiscard]] I2cResult getLastI2cResult() const;

    /**
     * @brief Returns the temperature from the most recent successful sample.
     * @return Temperature in degrees Celsius.
     * @warning Check isInitialized() first; before initialization this returns 0.
     */
    [[nodiscard]] float getTemperatureInCelsius() const;

    /**
     * @brief Returns the humidity from the most recent successful sample.
     * @return Relative humidity in percentage.
     * @warning Check isInitialized() first; before initialization this returns 0.
     */
    [[nodiscard]] float getHumidityInPercentage() const;

    /**
     * @brief Returns the pressure from the most recent successful sample.
     * @return Atmospheric pressure in hectopascals.
     * @warning Check isInitialized() first; before initialization this returns 0.
     */
    [[nodiscard]] float getPressureInHectopascals() const;

    /**
     * @brief Computes altitude from the current pressure reading.
     * @param seaLevelPressureInHectopascals Local sea-level pressure (QNH) for
     *                                        reference; use 1013.25 hPa as the
     *                                        standard atmosphere default.
     * @return Approximate altitude in meters above mean sea level.
     * @details Uses the barometric formula:
     *          altitude = 44330 × (1 − (pressure / seaLevelPressure)^0.1903).
     * @warning Check isInitialized() first; before initialization this returns 0.
     */
    [[nodiscard]] float getAltitudeInMeters(float seaLevelPressureInHectopascals) const;
};

#endif // BME_ENVIRONMENTAL_SENSOR_H
