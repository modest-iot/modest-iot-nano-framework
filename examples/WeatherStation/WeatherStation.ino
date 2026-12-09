/**
 * @file WeatherStation.ino
 * @brief Battery-powered outdoor weather station with adaptive power management.
 *
 * Monitors air temperature, humidity, atmospheric pressure, and light intensity.
 * Starts in Periodic mode for normal operation, and automatically switches to
 * DeepSleep mode when low battery is detected. The low-battery flag persists
 * across reboots via RTC memory and clears after a valid reading reaches the
 * configured recovery voltage. NTP time synchronization provides absolute Unix
 * timestamps for server-side data correlation. PowerManager monitors the battery
 * voltage via ADC and triggers the power mode transition.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with adaptive `PowerMode` switching (Periodic → DeepSleep)
 * - `DhtSensor` (digital) for temperature/humidity
 * - `PthSensor` (I2C BME280) for atmospheric pressure
 * - `DigitalLightIntensitySensor` (I2C) for ambient light
 * - `TimeSynchronizationDriver` with NTP and RTC save/restore for deep sleep persistence
 * - `PowerManager` for battery voltage sensing, level calculation, and low-battery alerts
 * - `Device::setFirmwareVersion()` for fleet management in telemetry
 * - `RTC_DATA_ATTR` for variables that survive deep sleep reboot
 * - `reportWakeReason()` for boot cycle tracking
 * - Cross-task event routing via `on(Event)` handler
 * @date 2026-11-15
 * @version 1.2
 */

#include <Arduino.h>
#include <ModestIoT.h>
#include "WeatherStationBatteryPolicy.h"

/** @name Hardware Configuration */
//@{
/** @brief GPIO pin for the DHT22 sensor data line. */
static const int DHT_SENSOR_PIN = 27;
/** @brief ADC pin for the battery voltage divider circuit. */
static const int BATTERY_ADC_PIN = 34;
//@} // Hardware Configuration

/** @name Timing Configuration */
//@{
/** @brief Demonstration sampling interval in milliseconds (30 seconds). */
static const unsigned long DEFAULT_DEEP_SLEEP_INTERVAL_IN_MILLISECONDS = 30000UL;
/** @brief Initial sensor settling delay, matching the DHT22 minimum sample interval. */
static const unsigned long INITIAL_SENSOR_SETTLING_DELAY_IN_MILLISECONDS =
    DhtSensor::minimumSamplingIntervalFor(DhtSensor::SENSOR_MODEL_DHT22);
/** @brief Maximum number of attempts for the initial DHT22 measurement. */
static const uint8_t INITIAL_DHT_READ_ATTEMPT_COUNT = 3;
/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;
//@} // Timing Configuration

/** @name Framework Configuration */
//@{
/** @brief Default hardware timer channel index. */
static const uint8_t DEFAULT_TIMER_CHANNEL = 0;
/** @brief Sampler event queue length for battery operation. */
static const int SAMPLER_QUEUE_LENGTH = 5;
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;
//@} // Framework Configuration

/** @name NTP Configuration */
//@{
/** @brief Timezone identifier for NTP synchronization. */
static const char* WEATHER_STATION_TIMEZONE = "UTC";
/** @brief Primary NTP server for time synchronization. */
static const char* WEATHER_STATION_NTP_SERVER = "pool.ntp.org";
//@} // NTP Configuration

/** @brief Shared I2C bus configuration for the BME280 and BH1750 sensors. */
static const I2cBusConfiguration WEATHER_STATION_I2C_CONFIGURATION{-1, -1, 100000};

/** @name PowerManager Configuration */
//@{
/** @brief Voltage divider ratio for the battery monitoring circuit (2:1 divider). */
static const float BATTERY_DIVIDER_RATIO = 2.0f;
/** @brief Assumed 11 dB ADC full-scale conversion; calibrate against a meter for each board. */
static const uint32_t BATTERY_ADC_FULL_SCALE_IN_MILLIVOLTS = 3100;
/** @brief Configured ADC full-scale raw value for 12-bit sampling. */
static const uint16_t BATTERY_ADC_MAX_RAW_VALUE = ADC_MAX_VALUE;
/** @brief Battery voltage below which the application latches low-battery mode. */
static const uint32_t LOW_BATTERY_THRESHOLD_IN_MILLIVOLTS = 3300;
/** @brief Healthy voltage required to clear the low-battery latch (hysteresis). */
static const uint32_t BATTERY_RECOVERY_THRESHOLD_IN_MILLIVOLTS = 3500;
/** @brief Empty-voltage endpoint for the configured battery chemistry. */
static const uint32_t BATTERY_EMPTY_VOLTAGE_IN_MILLIVOLTS = 3000;
/** @brief Full-voltage endpoint for the configured battery chemistry. */
static const uint32_t BATTERY_FULL_VOLTAGE_IN_MILLIVOLTS = 4200;
static_assert(LOW_BATTERY_THRESHOLD_IN_MILLIVOLTS > 0 &&
              LOW_BATTERY_THRESHOLD_IN_MILLIVOLTS < BATTERY_RECOVERY_THRESHOLD_IN_MILLIVOLTS &&
              BATTERY_RECOVERY_THRESHOLD_IN_MILLIVOLTS <= BATTERY_FULL_VOLTAGE_IN_MILLIVOLTS,
              "WeatherStation battery thresholds must be ordered within the configured range");
//@} // PowerManager Configuration

/** @name Change-Only Mode Configuration */
//@{
/** @brief Temperature deadband in °C; suppresses telemetry when change is below this threshold. */
static const float TEMPERATURE_DEADBAND_CELSIUS = 0.5f;
//@} // Change-Only Mode Configuration

/** @name Serial Output Configuration */
//@{
/** @brief Buffer size for formatted serial output messages. */
static const size_t SERIAL_OUTPUT_BUFFER_SIZE = 128;
/** @brief Log prefix for all WeatherStation serial output. */
static const char* WEATHER_STATION_LOG_PREFIX = "[WeatherStation]";
//@} // Serial Output Configuration

/** @name RTC Memory Variables */
//@{
/** @brief Boot cycle counter that survives deep sleep. */
RTC_DATA_ATTR uint32_t rtcBootCount = 0;
/** @brief Telemetry sequence counter that survives deep sleep. */
RTC_DATA_ATTR uint32_t rtcSequenceCounter = 0;
/** @brief Flag set when low battery is detected; persists across deep sleep reboots. */
RTC_DATA_ATTR bool rtcLowBatteryDetected = false;
//@} // RTC Memory Variables

/**
 * @brief Battery-Powered Weather Station Device.
 * Demonstrates adaptive power management: starts in Periodic mode for normal
 * operation, and automatically switches to DeepSleep mode when low battery
 * is detected. The low-battery flag persists across reboots via RTC memory,
 * and clears after a valid reading reaches the configured recovery voltage.
 * All initialization and behavior is owned by this class; the sketch's setup()
 * is only responsible for instance creation and calling start().
 */
class WeatherStation : public Device {
public:
    ~WeatherStation() override { stopAsynchronousEngine(); }

private:
    ArduinoI2cBus i2cBus;
    DhtSensor dhtSensor;
    PthSensor pthSensor;
    DigitalLightIntensitySensor lightSensor;

    /**
     * @brief Announces boot status with energy saving metrics.
     */
    void announceBoot() {
        char buffer[SERIAL_OUTPUT_BUFFER_SIZE];
        snprintf(buffer, sizeof(buffer),
                 "%s Boot #%lu | Deep Sleep: ~10µA (10,000x energy saving)",
                 WEATHER_STATION_LOG_PREFIX, rtcBootCount);
        Serial.println(buffer);
    }

    /**
     * @brief Displays the current weather readings on Serial.
     */
    void displayWeatherReadings() {
        char buffer[SERIAL_OUTPUT_BUFFER_SIZE];
        snprintf(buffer, sizeof(buffer),
                 "%s Temp: %.1f°C, Humidity: %.1f%%, Pressure: %.1f hPa, Light: %.1f lux",
                 WEATHER_STATION_LOG_PREFIX,
                 dhtSensor.getTemperatureInCelsius(),
                 dhtSensor.getRelativeHumidityInPercentage(),
                 pthSensor.getPressureInHectopascals(),
                 lightSensor.getIlluminanceInLux());
        Serial.println(buffer);
    }

    /**
     * @brief Displays the current battery status on Serial.
     * Checks for low battery and switches to DeepSleep mode if needed.
     * The low-battery flag persists across reboots via RTC memory and clears
     * after a valid reading reaches the configured recovery voltage.
     */
    void displayBatteryStatus() {
        const BatteryMeasurement measurement = PowerManager::getBatteryMeasurement();
        if (!measurement.valid) {
            Serial.printf("%s Battery measurement unavailable; low-battery state unchanged.\n",
                          WEATHER_STATION_LOG_PREFIX);
            return;
        }

        const uint32_t batteryVoltage = measurement.voltageInMillivolts;
        const float batteryLevel = PowerManager::getBatteryLevelInPercentage(measurement);
        char buffer[SERIAL_OUTPUT_BUFFER_SIZE];
        snprintf(buffer, sizeof(buffer),
                 "%s Battery: %lu mV (%.1f%%)",
                 WEATHER_STATION_LOG_PREFIX, batteryVoltage, batteryLevel);
        Serial.println(buffer);

        const WeatherStationBatteryPolicy::LatchTransition transition =
            WeatherStationBatteryPolicy::updateLowBatteryLatch(
                rtcLowBatteryDetected, measurement,
                PowerManager::getLowBatteryThresholdInMillivolts(),
                BATTERY_RECOVERY_THRESHOLD_IN_MILLIVOLTS);
        if (transition == WeatherStationBatteryPolicy::LatchTransition::LowBatteryDetected) {
            Serial.printf("%s WARNING: Low battery detected!\n",
                          WEATHER_STATION_LOG_PREFIX);
        }

        if (rtcLowBatteryDetected && getPowerMode() != PowerMode::DeepSleep) {
            setPowerMode(PowerMode::DeepSleep);
            Serial.printf("%s Switched to DeepSleep mode to conserve power.\n",
                          WEATHER_STATION_LOG_PREFIX);
        } else if (transition == WeatherStationBatteryPolicy::LatchTransition::BatteryRecovered) {
            Serial.printf("%s Battery recovered; low-battery latch cleared.\n",
                          WEATHER_STATION_LOG_PREFIX);
            if (getPowerMode() == PowerMode::DeepSleep) {
                setPowerMode(PowerMode::Periodic);
                Serial.printf("%s Resumed Periodic mode after battery recovery.\n",
                              WEATHER_STATION_LOG_PREFIX);
            }
        }
    }

public:
    /**
     * @brief Constructs the weather station device.
     * @param dhtSensorPin GPIO pin connected to the DHT sensor data output.
     * @param deepSleepIntervalInMilliseconds Interval between deep sleep cycles in milliseconds.
     * @param timerChannel Hardware timer group index. Defaults to 0.
     */
    WeatherStation(
        int dhtSensorPin,
        unsigned long deepSleepIntervalInMilliseconds = DEFAULT_DEEP_SLEEP_INTERVAL_IN_MILLISECONDS,
        uint8_t timerChannel = DEFAULT_TIMER_CHANNEL)
        : Device(deepSleepIntervalInMilliseconds, timerChannel),
          i2cBus(),
          dhtSensor(dhtSensorPin, DhtSensor::SENSOR_MODEL_DHT22, this),
          pthSensor(i2cBus, 0, PthSensor::DEFAULT_I2C_ADDRESS, this),
          lightSensor(i2cBus, 0, DigitalLightIntensitySensor::DEFAULT_I2C_ADDRESS,
                      DigitalLightIntensitySensor::DEFAULT_LIGHT_DETECTED_THRESHOLD_IN_LUX, this)
    {
        // Start in Periodic mode; switch to DeepSleep when low battery is detected
        setPowerMode(PowerMode::Periodic);
    }

    /**
     * @brief Handles sensor data-ready events to log weather readings.
     * After this handler returns, the device enters the current power mode
     * (Periodic or DeepSleep) until the next sampling interval.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            displayWeatherReadings();
            displayBatteryStatus();
            if (getPowerMode() == PowerMode::DeepSleep) {
                Serial.printf("%s Entering deep sleep (~10µA) until next sample...\n",
                              WEATHER_STATION_LOG_PREFIX);
            } else {
                Serial.printf("%s Waiting for next sample (Periodic mode)...\n",
                              WEATHER_STATION_LOG_PREFIX);
            }
        } else if (event.identifier == DigitalLightIntensitySensor::LIGHT_DETECTED_EVENT_IDENTIFIER) {
            Serial.printf("%s Light threshold crossed: bright.\n", WEATHER_STATION_LOG_PREFIX);
            displayWeatherReadings();
        } else if (event.identifier == DigitalLightIntensitySensor::LIGHT_ABSENT_EVENT_IDENTIFIER) {
            Serial.printf("%s Light threshold crossed: dark.\n", WEATHER_STATION_LOG_PREFIX);
            displayWeatherReadings();
        }
    }

    /**
     * @brief Initializes all subsystems and starts the deep sleep cycle.
     * This method encapsulates all setup logic so the sketch's setup()
     * is only responsible for instance creation.
     */
    bool start() {
        const I2cStatus busStatus = i2cBus.start(WEATHER_STATION_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("%s I2C bus startup failed (status %u).\n",
                          WEATHER_STATION_LOG_PREFIX, static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!pthSensor.start()) {
            Serial.printf("%s BME280 startup failed (status %u).\n",
                          WEATHER_STATION_LOG_PREFIX,
                          static_cast<unsigned int>(pthSensor.getLastI2cResult().status));
            return false;
        }
        if (!lightSensor.start()) {
            Serial.printf("%s BH1750 startup failed (status %u).\n",
                          WEATHER_STATION_LOG_PREFIX,
                          static_cast<unsigned int>(lightSensor.getLastI2cResult().status));
            return false;
        }

        // Increment boot count (survives deep sleep via RTC_DATA_ATTR)
        ++rtcBootCount;

        // Report how the device woke up
        Device::reportWakeReason();

        // Restore time from RTC memory after deep sleep wake
        TimeSynchronizationDriver::restoreFromRtc();

        // Announce boot with energy saving status
        announceBoot();

        // Register sensors
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        // Register the DHT sensor for temperature and humidity with change-only mode.
        // Deadband of 0.5°C suppresses telemetry when temperature is stable, reducing
        // Wi-Fi transmissions by ~80% for slowly changing sensors.
        if (!appendSensorToScheduler(&dhtSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                     TEMPERATURE_DEADBAND_CELSIUS) ||
            !appendSensorToScheduler(&pthSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) ||
            !appendSensorToScheduler(&lightSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            rollbackSensorRegistrations();
            Serial.printf("%s Required sensor scheduler registration failed; sampling was not started.\n",
                          WEATHER_STATION_LOG_PREFIX);
            return false;
        }

        // The PthSensor and BH1750 sample on each request; the light sensor emits
        // threshold events only when its bright/dark state changes.

        // Let the DHT22 and BH1750 settle before the first sample; later reads
        // follow the demonstration's 30-second periodic scheduler cadence.
        delay(INITIAL_SENSOR_SETTLING_DELAY_IN_MILLISECONDS);
        const Event startupMeasurementRequest(Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        pthSensor.on(startupMeasurementRequest);
        lightSensor.on(startupMeasurementRequest);
        for (uint8_t attempt = 0; attempt < INITIAL_DHT_READ_ATTEMPT_COUNT; ++attempt) {
            dhtSensor.on(startupMeasurementRequest);
            if (dhtSensor.hasValidReading()) {
                break;
            }

            if (attempt + 1U < INITIAL_DHT_READ_ATTEMPT_COUNT) {
                Serial.printf("%s Initial DHT22 read failed (attempt %u/%u); retrying.\n",
                              WEATHER_STATION_LOG_PREFIX,
                              static_cast<unsigned int>(attempt + 1U),
                              static_cast<unsigned int>(INITIAL_DHT_READ_ATTEMPT_COUNT));
                delay(INITIAL_SENSOR_SETTLING_DELAY_IN_MILLISECONDS);
            } else {
                Serial.printf("%s Initial DHT22 reading unavailable after %u attempts.\n",
                              WEATHER_STATION_LOG_PREFIX,
                              static_cast<unsigned int>(INITIAL_DHT_READ_ATTEMPT_COUNT));
            }
        }

        // Launch internal background task workers with a small queue for battery operation
        if (!initializeAsynchronousEngine(SAMPLER_QUEUE_LENGTH)) {
            rollbackSensorRegistrations();
            return false;
        }
        return true;
    }

    /**
     * @brief Prepares the device for first boot or subsequent wake-ups.
     * Initializes framework-level services (firmware version, NTP, PowerManager)
     * and then starts the device behavior.
     */
    bool initializeAndStart() {
        // Set firmware version for fleet management in telemetry
        Device::setFirmwareVersion("WS-3200 FW 1.1.0");

        // Initialize NTP time synchronization for absolute timestamps
        TimeSynchronizationDriver::initialize(WEATHER_STATION_TIMEZONE, WEATHER_STATION_NTP_SERVER);

        // Configure the board-specific ADC resolution and attenuation before
        // applying the provisional linear scale; calibrate it against a meter.
        analogReadResolution(12);
        analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
        if (!PowerManager::begin(BATTERY_ADC_PIN, BATTERY_DIVIDER_RATIO,
                                 BATTERY_ADC_FULL_SCALE_IN_MILLIVOLTS,
                                 BATTERY_ADC_MAX_RAW_VALUE) ||
            !PowerManager::setBatteryVoltageRange(BATTERY_EMPTY_VOLTAGE_IN_MILLIVOLTS,
                                                  BATTERY_FULL_VOLTAGE_IN_MILLIVOLTS) ||
            !PowerManager::setLowBatteryThresholdInMillivolts(
                LOW_BATTERY_THRESHOLD_IN_MILLIVOLTS)) {
            Serial.printf("%s Battery monitor configuration is invalid.\n",
                          WEATHER_STATION_LOG_PREFIX);
            return false;
        }

        // Restore DeepSleep mode if low battery was detected in a previous cycle
        if (rtcLowBatteryDetected) {
            setPowerMode(PowerMode::DeepSleep);
            Serial.printf("%s Low battery detected previously — running in DeepSleep mode.\n",
                          WEATHER_STATION_LOG_PREFIX);
        }

        // Start the device behavior
        return start();
    }
};

static WeatherStation* weatherStationApplication = nullptr;

/**
 * @brief Application entry point.
 * Initializes Serial and creates the device; all further initialization
 * is handled by the WeatherStation class itself.
 */
void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    weatherStationApplication = new WeatherStation(DHT_SENSOR_PIN);
    if (!weatherStationApplication->initializeAndStart()) {
        Serial.println("[WeatherStation] Device startup failed; asynchronous sampling was not started.");
    }
}

/**
 * @brief Empty loop — the framework handles all timing and deep sleep cycles.
 */
void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and telemetry publishing asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
