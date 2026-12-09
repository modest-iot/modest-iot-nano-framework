/**
 * @file CropMonitoringStation.ino
 * @brief Crop monitoring station with tickless sampling of environmental sensors.
 *
 * Monitors soil moisture, air temperature/humidity, and sunlight intensity in agricultural
 * fields. Configures ESP32 light sleep between sensor samples and demonstrates the per-slot
 * scheduler's tickless mode with three different sampling intervals.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with `PowerMode::Tickless` for ESP32 light sleep
 * - `SoilMoistureSensor` (analog), `DhtSensor` (digital), `DigitalLightIntensitySensor` (I2C)
 * - Per-slot scheduler with staggered sampling intervals (30s, 60s, 120s)
 * - `ticksUntilNextDue()` for optimal sleep duration calculation
 * - `TelemetryPackage` subclass with a custom `write()` implementation for JSON fields
 * - `MqttGatewayClient` for cloud telemetry publishing
 * - `WiFiConnectivityDriver` for WiFi link management
 * - `JSON_KEY_*` constants for telemetry serialization
 * @date 2026-11-09
 * @version 1.0
 */

#include <Arduino.h>
#include <memory>
#include <ModestIoT.h>

/** @name Default Configuration Constants */
//@{
// Static constants for constructor defaults, allowing use before class declaration.

/** @brief Soil-moisture sampling interval in milliseconds. */
#if defined(CROP_MONITORING_WOKWI_SIMULATION)
static const unsigned long SOIL_SAMPLING_INTERVAL_IN_MILLISECONDS = 2000UL;
#else
static const unsigned long SOIL_SAMPLING_INTERVAL_IN_MILLISECONDS = 30000UL;
#endif

/** @brief Air temperature/humidity sampling interval in milliseconds. */
#if defined(CROP_MONITORING_WOKWI_SIMULATION)
static const unsigned long AIR_SAMPLING_INTERVAL_IN_MILLISECONDS = 4000UL;
#else
static const unsigned long AIR_SAMPLING_INTERVAL_IN_MILLISECONDS = 60000UL;
#endif

/** @brief Light-intensity sampling interval in milliseconds. */
#if defined(CROP_MONITORING_WOKWI_SIMULATION)
static const unsigned long LIGHT_SAMPLING_INTERVAL_IN_MILLISECONDS = 8000UL;
#else
static const unsigned long LIGHT_SAMPLING_INTERVAL_IN_MILLISECONDS = 120000UL;
#endif

/** @brief Default hardware timer channel index. */
static const uint8_t DEFAULT_TIMER_CHANNEL = 0;

/** @brief Sampler event queue length for battery operation. */
static const int SAMPLER_QUEUE_LENGTH = 5;
/** @brief Shared I2C bus configuration for the BH1750 light sensor. */
static const I2cBusConfiguration CROP_MONITORING_I2C_CONFIGURATION{-1, -1, 100000};
/** @brief Log prefix for all CropMonitoringStation serial output. */
static const char* CROP_MONITORING_LOG_PREFIX = "[CropMonitoringStation]";
//@} // Default Configuration Constants

/** @name Telemetry JSON Keys */
//@{
/** @brief JSON key for the soil-moisture sensor's raw ADC reading. */
#define JSON_KEY_SOIL_MOISTURE "soilMoisture"
/** @brief JSON key for air temperature in Celsius. */
#define JSON_KEY_AIR_TEMPERATURE_IN_CELSIUS "airTemperatureInCelsius"
/** @brief JSON key for air humidity in percentage. */
#define JSON_KEY_AIR_HUMIDITY_IN_PERCENTAGE "airHumidityInPercentage"
/** @brief JSON key for light intensity in Lux. */
#define JSON_KEY_LIGHT_INTENSITY_IN_LUX "lightIntensityInLux"
//@} // Telemetry JSON Keys

/** @name Concrete Application Data Schema Specification */
//@{

/**
 * @brief Telemetry package for the Crop Monitoring Station.
 *
 * Contains readings from all three sensors: soil moisture, air temperature,
 * air humidity, and light intensity. Serializes to a single JSON record
 * for MQTT publishing.
 */
class CropMonitoringTelemetryPackage : public TelemetryPackage {
    private:
    int32_t soilMoisture;
    float airTemperatureInCelsius;
    float airHumidityInPercentage;
    float lightIntensityInLux;

    public:
    CropMonitoringTelemetryPackage(
        int moisture,
        float temperature,
        float humidity,
        float light)
        : soilMoisture(moisture),
        airTemperatureInCelsius(temperature),
        airHumidityInPercentage(humidity),
        lightIntensityInLux(light) {}

    ~CropMonitoringTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(JSON_KEY_SOIL_MOISTURE, this->soilMoisture);
        writer.field(JSON_KEY_AIR_TEMPERATURE_IN_CELSIUS, this->airTemperatureInCelsius);
        writer.field(JSON_KEY_AIR_HUMIDITY_IN_PERCENTAGE, this->airHumidityInPercentage);
        writer.field(JSON_KEY_LIGHT_INTENSITY_IN_LUX, this->lightIntensityInLux);
    }
};
//@} // Concrete Application Data Schema Specification

/** @name Application Mediator Implementation */
//@{

/**
 * @brief Implements a crop monitoring station with tickless sensor scheduling.
 *
 * This class extends the `Device` base class to manage three sensors (soil moisture,
 * air temperature/humidity, and sunlight intensity). It demonstrates tickless scheduling
 * where the ESP32 is configured to enter light sleep between sensor samples. Telemetry
 * readings are queued for MQTT publishing on each sensor event.
 *
 * The device wakes from light sleep when the hardware timer alarm fires,
 * reads the due sensor(s), publishes a unified telemetry record via MQTT,
 * and then enters light sleep again until the next sample is due.
 * The `ticksUntilNextDue()` method calculates the optimal sleep duration
 * across all registered sensors.
 */
class CropMonitoringStation : public Device {
public:
    ~CropMonitoringStation() override { stopAsynchronousEngine(); }

    private:
    ArduinoI2cBus i2cBus;
    const unsigned long soilSamplingIntervalInMilliseconds;
    const unsigned long airSamplingIntervalInMilliseconds;
    const unsigned long lightSamplingIntervalInMilliseconds;
    /**
     * @brief Soil moisture sensor for reading soil moisture levels.
     */
    SoilMoistureSensor soilSensor;

    /**
     * @brief DHT sensor for reading air temperature and humidity.
     */
    DhtSensor airSensor;

    /**
     * @brief Digital light sensor for measuring sunlight intensity.
     */
    DigitalLightIntensitySensor lightSensor;

    /**
     * @brief MQTT gateway client for publishing telemetry records.
     */
    MqttGatewayClient& gatewayClient;

    private:
    /**
     * @brief Packages the latest readings from all sensors into a telemetry record
     * and queues it for the network task to publish via MQTT.
     */
    void packageAndQueueTelemetrySnapshot() {
        auto packet = std::make_unique<CropMonitoringTelemetryPackage>(
            soilSensor.getMoistureLevel(),
            airSensor.getTemperatureInCelsius(),
            airSensor.getRelativeHumidityInPercentage(),
            lightSensor.getIlluminanceInLux()
        );
        enqueueTelemetryPayload(std::move(packet));
    }

    protected:
    /**
     * @brief Processes the queued telemetry payload by sending it via MQTT.
     *
     * This method is called from the network task context.
     *
     * @param rawQueueItemPayload The telemetry package to send.
     */
    void processQueuedTelemetryData(const TelemetryPackage* rawQueueItemPayload) const override {
        if (rawQueueItemPayload != nullptr) {
            gatewayClient.sendTelemetryRecord(*rawQueueItemPayload);
        }
    }

    /**
     * @brief Maintains the MQTT connection and processes pending network operations.
     *
     * This method is called from the network dispatch loop.
     */
    void maintainNetworkServices() const override {
        gatewayClient.service();
    }

    public:
    /**
     * @brief Constructs a new CropMonitoringStation application instance.
     *
     * Initializes the device with multiple sensors at different sampling intervals,
     * configures tickless power mode, and sets up the asynchronous engine.
     *
     * @param soilSensorPin GPIO pin connected to the soil moisture sensor analog output.
     * @param dhtSensorPin GPIO pin connected to the DHT sensor data line.
     * @param client Reference to the MQTT gateway client for telemetry publishing.
     * @param soilSamplingIntervalInMilliseconds Interval between soil moisture readings in milliseconds.
     * @param airSamplingIntervalInMilliseconds Interval between air temperature readings in milliseconds.
     * @param lightSamplingIntervalInMilliseconds Interval between light intensity readings in milliseconds.
     * @param timerChannel Hardware timer group index (0-3). Defaults to 0.
     */
    CropMonitoringStation(
        int soilSensorPin,
        int dhtSensorPin,
        MqttGatewayClient& client,
        unsigned long soilSamplingIntervalInMilliseconds = SOIL_SAMPLING_INTERVAL_IN_MILLISECONDS,
        unsigned long airSamplingIntervalInMilliseconds = AIR_SAMPLING_INTERVAL_IN_MILLISECONDS,
        unsigned long lightSamplingIntervalInMilliseconds = LIGHT_SAMPLING_INTERVAL_IN_MILLISECONDS,
        uint8_t timerChannel = DEFAULT_TIMER_CHANNEL)
    : Device(soilSamplingIntervalInMilliseconds, timerChannel),
    i2cBus(),
    soilSamplingIntervalInMilliseconds(soilSamplingIntervalInMilliseconds),
    airSamplingIntervalInMilliseconds(airSamplingIntervalInMilliseconds),
    lightSamplingIntervalInMilliseconds(lightSamplingIntervalInMilliseconds),
    soilSensor(soilSensorPin, this),
    airSensor(dhtSensorPin, DhtSensor::SENSOR_MODEL_DHT22, this),
    lightSensor(i2cBus, 0, DigitalLightIntensitySensor::DEFAULT_I2C_ADDRESS,
                DigitalLightIntensitySensor::DEFAULT_LIGHT_DETECTED_THRESHOLD_IN_LUX, this),
    gatewayClient(client)
    {
        // Configure the physical-device power mode. Wokwi builds use the periodic
        // timer because its light-sleep wake path is not reliable for this example.
#if defined(CROP_MONITORING_WOKWI_SIMULATION)
        setPowerMode(PowerMode::Periodic);
#else
        setPowerMode(PowerMode::Tickless);
#endif

        // Set sampling intervals before registration so the scheduler uses the correct periods
        soilSensor.setSamplingIntervalInMilliseconds(soilSamplingIntervalInMilliseconds);
        airSensor.setSamplingIntervalInMilliseconds(airSamplingIntervalInMilliseconds);
        lightSensor.setSamplingIntervalInMilliseconds(lightSamplingIntervalInMilliseconds);

    }

    bool start() {
        const I2cStatus busStatus = i2cBus.start(CROP_MONITORING_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("[CropMonitoringStation] I2C bus startup failed (status %u).\n",
                          static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!lightSensor.start()) {
            Serial.printf("[CropMonitoringStation] BH1750 startup failed (status %u).\n",
                          static_cast<unsigned int>(lightSensor.getLastI2cResult().status));
            return false;
        }

        // Register sensor reads using the framework-wide measurement request event.
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (!appendSensorToScheduler(&soilSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                     soilSamplingIntervalInMilliseconds, 0) ||
            !appendSensorToScheduler(&airSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                     airSamplingIntervalInMilliseconds, 0) ||
            !appendSensorToScheduler(&lightSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                     lightSamplingIntervalInMilliseconds, 0)) {
            rollbackSensorRegistrations();
            Serial.println("[CropMonitoringStation] Sensor scheduler registration failed.");
            return false;
        }

        // Launch internal background task workers with a small queue for battery operation
        if (!initializeAsynchronousEngine(SAMPLER_QUEUE_LENGTH)) {
            rollbackSensorRegistrations();
            return false;
        }
        return true;
    }

    /**
     * @brief Handles sensor data-ready events to package and queue telemetry.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER &&
            event.sourceId == soilSensor.getPin()) {
            Serial.printf("%s SENSOR=soil-moisture rawAdc=%d\n",
                          CROP_MONITORING_LOG_PREFIX, soilSensor.getMoistureLevel());
        } else if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER &&
                   event.sourceId == airSensor.getPin()) {
            Serial.printf("%s SENSOR=air temperature=%.1fC humidity=%.1f%%\n",
                          CROP_MONITORING_LOG_PREFIX, airSensor.getTemperatureInCelsius(),
                          airSensor.getRelativeHumidityInPercentage());
        } else if (event.sourceId == lightSensor.getPin() &&
                   event.identifier == DigitalLightIntensitySensor::LIGHT_DETECTED_EVENT_IDENTIFIER) {
            Serial.printf("%s SENSOR=light classification=bright illuminance=%.1fLux\n",
                          CROP_MONITORING_LOG_PREFIX, lightSensor.getIlluminanceInLux());
        } else if (event.sourceId == lightSensor.getPin() &&
                   event.identifier == DigitalLightIntensitySensor::LIGHT_ABSENT_EVENT_IDENTIFIER) {
            Serial.printf("%s SENSOR=light classification=dark illuminance=%.1fLux\n",
                          CROP_MONITORING_LOG_PREFIX, lightSensor.getIlluminanceInLux());
        } else {
            return;
        }

        packageAndQueueTelemetrySnapshot();

        // The device will now enter light sleep until the next sample is due.
        // This happens automatically in the sampler task after all handlers complete.
    }

};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

/**
 * @brief GPIO pin for the soil moisture sensor analog input.
 *
 * Connect the soil moisture sensor's A0 output to this pin.
 * The sensor should be powered by 3.3V (ESP32 ADC range).
 */
static const int SOIL_MOISTURE_SENSOR_PIN = 34;

/**
 * @brief GPIO pin for the DHT22 sensor data line.
 *
 * Connect the DHT22 DATA pin to this GPIO. Use a 10kΩ pull-up resistor.
 */
static const int DHT_SENSOR_PIN = 4;

/**
 * @brief Hardware timer channel.
 */
static const uint8_t TIMER_CHANNEL = 0;

/**
 * @brief Serial console baud rate.
 */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/**
 * @brief Delay in the main loop when no work is pending.
 */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @name Network Configuration */
//@{

/**
 * @brief Wi-Fi network SSID.
 */
static const char* WIRELESS_SSID = "Wokwi-GUEST";

/**
 * @brief Wi-Fi network password.
 */
static const char* WIRELESS_PASSWORD = "";

/**
 * @brief MQTT broker IP address.
 */
/** @brief Plaintext demo broker on port 1883; use only on an isolated trusted network. */
static const char* MQTT_BROKER_IP = "192.168.1.200";

/**
 * @brief MQTT broker port.
 */
static const uint16_t MQTT_BROKER_PORT = 1883;

/**
 * @brief MQTT topic for publishing crop monitoring telemetry records.
 */
static const char* MQTT_PUBLISH_TOPIC = "agriculture/crop-station/telemetry";

/**
 * @brief MQTT client identifier for this crop monitoring station.
 */
static const char* MQTT_CLIENT_ID = "CropStation_01";

/**
 * @brief Pointer to the Wi-Fi connectivity driver instance.
 */
static WiFiConnectivityDriver* transportDriver = nullptr;

/**
 * @brief Pointer to the MQTT gateway client instance.
 */
static MqttGatewayClient* gatewayClient = nullptr;

/**
 * @brief Pointer to the CropMonitoringStation application instance.
 */
static CropMonitoringStation* cropMonitoringApplication = nullptr;

/**
 * @brief Arduino setup function.
 *
 * Initializes serial communication, sets up Wi-Fi and MQTT connectivity,
 * and boots the crop monitoring station application. The device will begin
 * the tickless sleep cycle after initialization, publishing telemetry via
 * MQTT on each sensor reading.
 */
void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("CMS-300 FW 1.0.0");
    Serial.println((String(CROP_MONITORING_LOG_PREFIX) + " Starting...").c_str());

    // Set up Wi-Fi connectivity
    transportDriver = new WiFiConnectivityDriver(WIRELESS_SSID, WIRELESS_PASSWORD);

    // Set up MQTT gateway client for telemetry publishing
    gatewayClient = new MqttGatewayClient(
        *transportDriver,
        transportDriver->getNetworkSocket(),
        MQTT_BROKER_IP,
        MQTT_BROKER_PORT,
        MQTT_PUBLISH_TOPIC,
        MQTT_CLIENT_ID
    );

    // Boot the framework application with tickless power mode and MQTT telemetry
    cropMonitoringApplication = new CropMonitoringStation(
        SOIL_MOISTURE_SENSOR_PIN,
        DHT_SENSOR_PIN,
        *gatewayClient,
        SOIL_SAMPLING_INTERVAL_IN_MILLISECONDS,
        AIR_SAMPLING_INTERVAL_IN_MILLISECONDS,
        LIGHT_SAMPLING_INTERVAL_IN_MILLISECONDS,
        TIMER_CHANNEL
    );
    if (!cropMonitoringApplication->start()) {
        Serial.println("[CropMonitoringStation] Startup failed; sampling and telemetry engine were not started.");
        delete cropMonitoringApplication;
        cropMonitoringApplication = nullptr;
        delete gatewayClient;
        gatewayClient = nullptr;
        delete transportDriver;
        transportDriver = nullptr;
    }
}

/**
 * @brief Arduino loop function.
 *
 * This loop is intentionally empty. The Modest-IoT Nano-Framework manages
 * all timing and sensor sampling via FreeRTOS tasks. In tickless mode,
 * the ESP32 enters light sleep between samples, waking only when needed.
 */
void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and light sleep cycles.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
