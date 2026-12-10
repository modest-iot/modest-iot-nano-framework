/**
 * @file PharmaceuticalCleanRoom.ino
 * @brief Nested EventAggregator chains for clean room contamination detection (W31).
 *
 * This example demonstrates **nested EventAggregator** instances where composite events
 * from one aggregator feed into another, forming a multi-level pattern detection chain.
 * The scenario is a pharmaceutical clean room monitoring system that detects environmental
 * deviations, correlates them into contamination risks, and escalates to batch quarantine.
 *
 * Unlike IntrusionDetector (standard patterns) and ColdChainMonitor (conditional patterns),
 * this example focuses on **chaining aggregators** to express hierarchical detection logic
 * that mirrors how clean room protocols actually work: faults → situations → escalation.
 *
 * @par Aggregator Chain Architecture:
 *
 * ```
 * Sensors → Device anomaly policy → Aggregator Level 1 (Environmental Deviations)
 *            ↓ composite events (sourceId = DEVICE_SOURCE_ID)
 *          Aggregator Level 2 (Contamination Risks)
 *            ↓ composite events (sourceId = DEVICE_SOURCE_ID)
 *          Aggregator Level 3 (Batch Protection)
 *            ↓ composite events
 *          Device::on(Event) — triggers relay lockdown, buzzer, LED
 * ```
 *
 * @par Level 1 — Environmental Deviations:
 * - **Pressure Breach**: Pressure change beyond its threshold AND door opened (72)
 *   within 15 seconds → composite event 500.
 *   Uses source-aware matching for the synthetic pressure-deviation event.
 * - **Environmental Anomaly**: Gas detected (40) OR temperature outside its configured
 *   range within 30 seconds → composite event 501.
 *   Demonstrates `addAnyMatchPattern()` (OR logic) — any one event triggers the pattern.
 *
 * @par Level 2 — Contamination Risks:
 * - **Contamination Risk**: Pressure breach (500) AND environmental anomaly (501) within
 *   60 seconds → composite event 600.
 *   Uses `DEVICE_SOURCE_ID` source filtering to match only composite events from Level 1,
 *   not raw sensor events that might share the same identifier.
 *
 * @par Level 3 — Batch Protection:
 * - **Quarantine Batch**: Contamination risk (600) within 10 seconds → composite event 700.
 *   Single-event pattern that triggers the full emergency response.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - Nested `EventAggregator` chains via `setOutputHandler()`
 * - `EventAggregator::DEVICE_SOURCE_ID` for source filtering between aggregator levels
 * - `addAllMatchPattern()` for AND logic (Levels 1, 2, 3)
 * - `addAnyMatchPattern()` for OR logic (Level 1 environmental anomaly)
 * - Source-aware patterns distinguish sensors sharing the same event identifier
 * - `removePattern()` for dynamic pattern removal during cleanup
 * - `cleanupPatterns()` for removing all patterns in one call
 * - `PthSensor` for pressure monitoring (DATA_READ, I2C), filtered into pressure-change events
 * - `DhtSensor` for temperature monitoring (DATA_READ), filtered into range-based excursions
 * - `GasSensor` for VOC/particle detection (periodic sampling of its digital threshold output)
 * - `DoorWindowSensor` for clean room door state (interrupt-driven)
 * - `RelayActuator` for HVAC lockdown control
 * - `Buzzer` for audible alerts
 * - `Led` for visual status indication
 * - Bounded event aggregation via fixed-size circular buffers
 *
 * @par Serial Output Example:
 * @code
 * [PharmaceuticalCleanRoom] Level 1: pressure breach pattern registered (500)
 * [PharmaceuticalCleanRoom] Level 1: environmental anomaly (OR) pattern registered (501)
 * [PharmaceuticalCleanRoom] Level 2: contamination risk pattern registered (600)
 * [PharmaceuticalCleanRoom] Level 3: quarantine batch pattern registered (700)
 * [PharmaceuticalCleanRoom] Pressure deviation: 1006.5 -> 1206.0 hPa.
 * [PharmaceuticalCleanRoom] Temperature excursion: 30.0 C.
 * [PharmaceuticalCleanRoom] AGGREGATOR=Level1 EVENT=500
 * [PharmaceuticalCleanRoom] AGGREGATOR=Level1 EVENT=501
 * [PharmaceuticalCleanRoom] AGGREGATOR=Level2 EVENT=600
 * [PharmaceuticalCleanRoom] AGGREGATOR=Level3 EVENT=700
 * [PharmaceuticalCleanRoom] *** QUARANTINE: Batch isolated, HVAC locked down. ***
 * [PharmaceuticalCleanRoom] Alarm active: yes
 * @endcode
 *
 * @date 2026-11-20
 * @version 1.0
 */

#include <Arduino.h>
#include <cmath>
#include <ModestIoT.h>

/** @name Top-Level Declarative Canvas */
//@{

/** @name Engine Configuration */
//@{
/** @brief Device scheduler polling tick (ms); sensors retain their own effective intervals. */
static const unsigned long SCHEDULER_POLLING_INTERVAL_IN_MILLISECONDS = 200;
/** @brief Sampler event queue length. */
static const int ASYNC_ENGINE_QUEUE_DEPTH = 5;
//@} // Engine Configuration

/** @name Hardware Pin Assignments and Event Sources */
//@{
/** @brief Event source identifier used by the PthSensor; the sensor uses the shared I2C pins. */
static const int PTH_SENSOR_SOURCE_ID = 8;
/** @brief Shared I2C bus configuration for the BME280 pressure sensor. */
static const I2cBusConfiguration PHARMA_CLEAN_ROOM_I2C_CONFIGURATION{-1, -1, 100000};
/** @brief GPIO pin for the DHT temperature/humidity sensor. */
static const int DHT_SENSOR_PIN = 17;
/** @brief ADC GPIO connected to the gas sensor analog output. */
static const int GAS_SENSOR_ANALOG_PIN = 34;
/** @brief GPIO connected to the gas threshold output. */
static const int GAS_SENSOR_DIGITAL_PIN = 16;
/** @brief This example expects LOW from the gas module when its threshold is detected. */
static constexpr GasSensor::DigitalInputPolarity GAS_SENSOR_DIGITAL_INPUT_POLARITY =
    GasSensor::DigitalInputPolarity::ActiveLow;
/** @brief GPIO pin for the clean room door sensor. */
static const int DOOR_SENSOR_PIN = 5;
/** @brief GPIO pin for the HVAC control relay actuator. */
static const int HVAC_RELAY_PIN = 25;
/** @brief GPIO pin for the buzzer. */
static const int BUZZER_PIN = 26;
/** @brief GPIO pin for the status LED. */
static const int STATUS_LED_PIN = 2;
//@} // GPIO Pin Assignments

/** @name Device Configuration */
//@{
/** @brief Firmware version string for this device. */
static const char* PHARMA_CLEAN_ROOM_FIRMWARE_VERSION = "PCR-300 FW 1.0.0";
//@} // Device Configuration

/** @name Serial Output Configuration */
//@{
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;
/** @brief Log prefix for all PharmaceuticalCleanRoom serial output. */
static const char* PHARMA_CLEAN_ROOM_LOG_PREFIX = "[PharmaceuticalCleanRoom]";
/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;
//@} // Serial Output Configuration

/** @name Level 1 Event Identifiers (Environmental Deviations) */
//@{
/** @brief Composite event: pressure breach detected (pressure change + door opened). */
static const int COMPOSITE_PRESSURE_BREACH = 500;
/** @brief Composite event: environmental anomaly (gas OR temperature deviation). */
static const int COMPOSITE_ENVIRONMENTAL_ANOMALY = 501;
/** @brief Internal event emitted when pressure differs from its reference by the configured threshold. */
static const int PRESSURE_DEVIATION_EVENT_IDENTIFIER = 510;
/** @brief Internal event emitted on entry into the configured temperature-excursion range. */
static const int TEMPERATURE_EXCURSION_EVENT_IDENTIFIER = 511;
//@} // Level 1 Event Identifiers

/** @name Environmental Deviation Thresholds */
//@{
/** @brief Minimum absolute change from the pressure reference before declaring a deviation (hPa). */
static constexpr float PRESSURE_CHANGE_THRESHOLD_IN_HECTOPASCALS = 2.0f;
/** @brief Minimum acceptable clean-room temperature (°C). */
static constexpr float MINIMUM_TEMPERATURE_IN_CELSIUS = 18.0f;
/** @brief Maximum acceptable clean-room temperature (°C). */
static constexpr float MAXIMUM_TEMPERATURE_IN_CELSIUS = 25.0f;
/** @brief Frequency of the quarantine alarm tone (Hz). */
static const int ALARM_TONE_FREQUENCY_IN_HERTZ = 2000;
/** @brief Duration of the quarantine alarm tone (ms). */
static const unsigned long ALARM_TONE_DURATION_IN_MILLISECONDS = 1000;
//@} // Environmental Deviation Thresholds

/** @name Level 2 Composite Event Identifiers (Contamination Risks) */
//@{
/** @brief Composite event: contamination risk (pressure breach AND environmental anomaly). */
static const int COMPOSITE_CONTAMINATION_RISK = 600;
//@} // Level 2 Composite Event Identifiers

/** @name Level 3 Composite Event Identifiers (Batch Protection) */
//@{
/** @brief Composite event: batch quarantine triggered. */
static const int COMPOSITE_QUARANTINE_BATCH = 700;
//@} // Level 3 Composite Event Identifiers

/** @name Level 1 Pattern Time Windows */
//@{
/** @brief Maximum seconds between pressure change and door open for pressure breach. */
static const uint32_t PRESSURE_BREACH_TIME_WINDOW_SECONDS = 15;
/** @brief Maximum seconds for gas OR temperature anomaly. */
static const uint32_t ENVIRONMENTAL_ANOMALY_TIME_WINDOW_SECONDS = 30;
//@} // Level 1 Pattern Time Windows

/** @name Level 2 Pattern Time Windows */
//@{
/** @brief Maximum seconds between pressure breach and environmental anomaly. */
static const uint32_t CONTAMINATION_RISK_TIME_WINDOW_SECONDS = 60;
//@} // Level 2 Pattern Time Windows

/** @name Level 3 Pattern Time Windows */
//@{
/** @brief Maximum seconds for contamination risk to trigger quarantine. */
static const uint32_t QUARANTINE_TIME_WINDOW_SECONDS = 10;
//@} // Level 3 Pattern Time Windows

//@} // Top-Level Declarative Canvas

/** @name Application Mediator Implementation */
//@{

/**
 * @brief Logs composite events and forwards them to the next aggregator in the chain.
 */
class CompositeEventObserver : public EventHandler {
private:
    const char* levelName;
    int observedEventIdentifiers[2];
    uint8_t observedEventIdentifierCount;
    EventHandler* outputHandler = nullptr;

public:
    CompositeEventObserver(const char* observerLevelName,
                           const int firstEventIdentifier,
                           const int secondEventIdentifier = 0,
                           const uint8_t eventIdentifierCount = 1)
        : levelName(observerLevelName)
        , observedEventIdentifiers{firstEventIdentifier, secondEventIdentifier}
        , observedEventIdentifierCount(eventIdentifierCount) {}

    void setOutputHandler(EventHandler* handler) {
        outputHandler = handler;
    }

    void on(Event event) override {
        for (uint8_t identifierIndex = 0;
             identifierIndex < observedEventIdentifierCount;
             ++identifierIndex) {
            if (event.identifier == observedEventIdentifiers[identifierIndex]) {
                Serial.printf("%s AGGREGATOR=%s EVENT=%d\n",
                              PHARMA_CLEAN_ROOM_LOG_PREFIX, levelName, event.identifier);
                break;
            }
        }
        if (outputHandler != nullptr) {
            outputHandler->on(event);
        }
    }
};

/**
 * @brief Converts raw sensor events into clean-room anomalies before Level 1 aggregation.
 */
class CleanRoomSensorEventRouter : public EventHandler {
private:
    PthSensor* pressureSensor = nullptr;
    DhtSensor* temperatureSensor = nullptr;
    EventAggregator* firstLevelAggregator = nullptr;
    bool hasPressureReference = false;
    float pressureReferenceInHectopascals = 0.0f;
    bool temperatureExcursionActive = false;

    void handlePressureReading(const Event& event) {
        const float pressureInHectopascals = pressureSensor->getPressureInHectopascals();
        if (!hasPressureReference) {
            pressureReferenceInHectopascals = pressureInHectopascals;
            hasPressureReference = true;
            Serial.printf("%s Pressure baseline: %.1f hPa.\n",
                          PHARMA_CLEAN_ROOM_LOG_PREFIX, pressureInHectopascals);
            return;
        }

        if (std::fabs(pressureInHectopascals - pressureReferenceInHectopascals) <
            PRESSURE_CHANGE_THRESHOLD_IN_HECTOPASCALS) {
            return;
        }

        Serial.printf("%s Pressure deviation: %.1f -> %.1f hPa.\n",
                      PHARMA_CLEAN_ROOM_LOG_PREFIX,
                      pressureReferenceInHectopascals,
                      pressureInHectopascals);
        pressureReferenceInHectopascals = pressureInHectopascals;
        Event pressureDeviation(PRESSURE_DEVIATION_EVENT_IDENTIFIER);
        pressureDeviation.sourceId = event.sourceId;
        firstLevelAggregator->on(pressureDeviation);
    }

    void handleTemperatureReading(const Event& event) {
        const float temperatureInCelsius = temperatureSensor->getTemperatureInCelsius();
        const bool temperatureIsOutOfRange =
            temperatureInCelsius < MINIMUM_TEMPERATURE_IN_CELSIUS ||
            temperatureInCelsius > MAXIMUM_TEMPERATURE_IN_CELSIUS;
        if (temperatureIsOutOfRange && !temperatureExcursionActive) {
            Serial.printf("%s Temperature excursion: %.1f C.\n",
                          PHARMA_CLEAN_ROOM_LOG_PREFIX, temperatureInCelsius);
            Event temperatureExcursion(TEMPERATURE_EXCURSION_EVENT_IDENTIFIER);
            temperatureExcursion.sourceId = event.sourceId;
            firstLevelAggregator->on(temperatureExcursion);
        } else if (!temperatureIsOutOfRange && temperatureExcursionActive) {
            Serial.printf("%s Temperature returned to normal: %.1f C.\n",
                          PHARMA_CLEAN_ROOM_LOG_PREFIX, temperatureInCelsius);
        }
        temperatureExcursionActive = temperatureIsOutOfRange;
    }

public:
    void configure(PthSensor& sensor, DhtSensor& temperature, EventAggregator& aggregator) {
        pressureSensor = &sensor;
        temperatureSensor = &temperature;
        firstLevelAggregator = &aggregator;
    }

    void on(Event event) override {
        switch (event.identifier) {
            case Sensor::DATA_READ_EVENT_IDENTIFIER:
                if (pressureSensor != nullptr && event.sourceId == PTH_SENSOR_SOURCE_ID) {
                    handlePressureReading(event);
                } else if (temperatureSensor != nullptr && event.sourceId == DHT_SENSOR_PIN) {
                    handleTemperatureReading(event);
                }
                break;
            case GasSensor::DIGITAL_GAS_DETECTED_EVENT_IDENTIFIER:
                event.sourceId = GAS_SENSOR_DIGITAL_PIN;
                Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                    " Gas threshold detected.").c_str());
                firstLevelAggregator->on(event);
                break;
            case DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER:
                Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) + " Door opened.").c_str());
                firstLevelAggregator->on(event);
                break;
            case DoorWindowSensor::DOOR_CLOSED_EVENT_IDENTIFIER:
                Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) + " Door closed.").c_str());
                break;
            default:
                break;
        }
    }
};

/**
 * @brief Pharmaceutical clean room monitor using nested EventAggregator chains.
 *
 * Extends Device to filter sensor readings into explicit anomaly events and handle
 * composite events from a 3-level EventAggregator chain.
 * Level 1 detects environmental deviations, Level 2 correlates contamination risks,
 * and Level 3 triggers batch quarantine. The chain demonstrates:
 * - `addAllMatchPattern()` for AND logic across all levels
 * - `addAnyMatchPattern()` for OR logic at Level 1
 * - `EventAggregator::DEVICE_SOURCE_ID` for source filtering between levels
 * - `removePattern()` and `cleanupPatterns()` for proper housekeeping
 *
 * The aggregator chain:
 * ```
 * Sensors → anomaly router → Level 1 (deviations) → Level 2 (risks)
 *         → Level 3 (quarantine) → Device
 * ```
 */
class PharmaceuticalCleanRoom : public Device {
private:
    ArduinoI2cBus i2cBus;
    PthSensor pressureSensor;
    DhtSensor tempSensor;
    GasSensor gasSensor;
    DoorWindowSensor doorSensor;
    RelayActuator hvacRelay;
    Buzzer buzzer;
    Led statusLed;

    /// @brief Level 1 aggregator: detects environmental deviations.
    EventAggregator aggregatorLevel1;

    /// @brief Level 2 aggregator: correlates deviations into contamination risks.
    EventAggregator aggregatorLevel2;

    /// @brief Level 3 aggregator: triggers batch quarantine.
    EventAggregator aggregatorLevel3;

    /// @brief Emits stable trace messages for Level 1 composite events.
    CompositeEventObserver level1EventObserver{
        "Level1", COMPOSITE_PRESSURE_BREACH, COMPOSITE_ENVIRONMENTAL_ANOMALY, 2};

    /// @brief Emits stable trace messages for Level 2 composite events.
    CompositeEventObserver level2EventObserver{"Level2", COMPOSITE_CONTAMINATION_RISK};

    /// @brief Emits stable trace messages for Level 3 composite events.
    CompositeEventObserver level3EventObserver{"Level3", COMPOSITE_QUARANTINE_BATCH};

    /// @brief Keeps raw sensor filtering separate from the aggregator output chain.
    CleanRoomSensorEventRouter sensorEventRouter;

    /**
     * @brief Registers Level 1 pattern: Pressure Breach (AND pattern).
     *
     * A pressure-deviation event AND door opened within 15 seconds. The deviation
     * is generated only when pressure differs from its reference by the threshold.
     */
    void setupLevel1PressureBreachPattern() {
        int identifiers[] = {
            PRESSURE_DEVIATION_EVENT_IDENTIFIER,
            DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER
        };
        int sources[] = {
            PTH_SENSOR_SOURCE_ID,
            EventAggregator::ANY_SOURCE  // door: any source
        };
        bool ok = aggregatorLevel1.addAllMatchPattern(
            identifiers, 2, sources, PRESSURE_BREACH_TIME_WINDOW_SECONDS,
            COMPOSITE_PRESSURE_BREACH);
        if (ok) {
            Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                " Level 1: pressure breach pattern registered (" +
                COMPOSITE_PRESSURE_BREACH + ")").c_str());
        }
    }

    /**
     * @brief Registers Level 1 pattern: Environmental Anomaly (OR pattern).
     *
     * Gas detected (40) OR an explicit temperature-excursion event
     * within 30 seconds. Demonstrates `addAnyMatchPattern()` — any one event
     * triggers the composite event.
     */
    void setupLevel1EnvironmentalAnomalyPattern() {
        int identifiers[] = {
            GasSensor::DIGITAL_GAS_DETECTED_EVENT_IDENTIFIER,
            TEMPERATURE_EXCURSION_EVENT_IDENTIFIER
        };
        int sources[] = {
            EventAggregator::ANY_SOURCE,  // GasSensor event source is assigned by the device.
            DHT_SENSOR_PIN
        };
        bool ok = aggregatorLevel1.addAnyMatchPattern(
            identifiers, 2, sources, ENVIRONMENTAL_ANOMALY_TIME_WINDOW_SECONDS,
            COMPOSITE_ENVIRONMENTAL_ANOMALY);
        if (ok) {
            Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                " Level 1: environmental anomaly (OR) pattern registered (" +
                COMPOSITE_ENVIRONMENTAL_ANOMALY + ")").c_str());
        }
    }

    /**
     * @brief Registers Level 2 pattern: Contamination Risk (AND pattern).
     *
     * Pressure breach (500) AND environmental anomaly (501) within 60 seconds.
     * Uses `DEVICE_SOURCE_ID` source filtering to match only composite events
     * from Level 1, not raw sensor events that might share the same identifier.
     */
    void setupLevel2ContaminationRiskPattern() {
        int identifiers[] = {
            COMPOSITE_PRESSURE_BREACH,
            COMPOSITE_ENVIRONMENTAL_ANOMALY
        };
        int sources[] = {
            EventAggregator::DEVICE_SOURCE_ID,  // from Level 1 aggregator
            EventAggregator::DEVICE_SOURCE_ID   // from Level 1 aggregator
        };
        bool ok = aggregatorLevel2.addAllMatchPattern(
            identifiers, 2, sources, CONTAMINATION_RISK_TIME_WINDOW_SECONDS,
            COMPOSITE_CONTAMINATION_RISK);
        if (ok) {
            Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                " Level 2: contamination risk pattern registered (" +
                COMPOSITE_CONTAMINATION_RISK + ")").c_str());
        }
    }

    /**
     * @brief Registers Level 3 pattern: Quarantine Batch (AND pattern).
     *
     * Contamination risk (600) within 10 seconds → triggers full quarantine.
     * Single-event pattern demonstrating the final escalation level.
     * Uses `DEVICE_SOURCE_ID` to match only composite events from Level 2.
     */
    void setupLevel3QuarantineBatchPattern() {
        int identifiers[] = {
            COMPOSITE_CONTAMINATION_RISK
        };
        int sources[] = {
            EventAggregator::DEVICE_SOURCE_ID  // from Level 2 aggregator
        };
        bool ok = aggregatorLevel3.addAllMatchPattern(
            identifiers, 1, sources, QUARANTINE_TIME_WINDOW_SECONDS,
            COMPOSITE_QUARANTINE_BATCH);
        if (ok) {
            Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                " Level 3: quarantine batch pattern registered (" +
                COMPOSITE_QUARANTINE_BATCH + ")").c_str());
        }
    }

public:
    PharmaceuticalCleanRoom(
        int pthSourceId,
        int dhtPin,
        int gasAnalogPin,
        int gasDigitalPin,
        int doorPin,
        int relayPin,
        int buzzerPin,
        int ledPin)
        : Device(SCHEDULER_POLLING_INTERVAL_IN_MILLISECONDS, 0)
        , i2cBus()
        , pressureSensor(i2cBus, pthSourceId, PthSensor::DEFAULT_I2C_ADDRESS, nullptr)
        , tempSensor(dhtPin, DhtSensor::SENSOR_MODEL_DHT22, nullptr)
        , gasSensor(gasAnalogPin, gasDigitalPin, nullptr,
                    GasSensor::OperatingMode::RawMode,
                    GAS_SENSOR_DIGITAL_INPUT_POLARITY)
        , doorSensor(doorPin, nullptr)
        , hvacRelay(relayPin, true, this)
        , buzzer(buzzerPin, this)
        , statusLed(ledPin, false, this)
    {}

    bool start() {
        Device::setFirmwareVersion(PHARMA_CLEAN_ROOM_FIRMWARE_VERSION);
        buzzer.setTone(ALARM_TONE_FREQUENCY_IN_HERTZ, ALARM_TONE_DURATION_IN_MILLISECONDS);
        const I2cStatus busStatus = i2cBus.start(PHARMA_CLEAN_ROOM_I2C_CONFIGURATION);
        if (busStatus != I2cStatus::Ok) {
            Serial.printf("%s I2C bus startup failed (status %u).\n",
                          PHARMA_CLEAN_ROOM_LOG_PREFIX, static_cast<unsigned int>(busStatus));
            return false;
        }
        if (!pressureSensor.start()) {
            Serial.printf("%s BME280 startup failed (status %u).\n",
                          PHARMA_CLEAN_ROOM_LOG_PREFIX,
                          static_cast<unsigned int>(pressureSensor.getLastI2cResult().status));
            return false;
        }

        sensorEventRouter.configure(pressureSensor, tempSensor, aggregatorLevel1);
        pressureSensor.setHandler(&sensorEventRouter);
        tempSensor.setHandler(&sensorEventRouter);
        gasSensor.setHandler(&sensorEventRouter);
        doorSensor.setHandler(&sensorEventRouter);

        // Door state is edge-triggered; gas threshold state is sampled because GasSensor
        // only reads its digital input while processing a measurement request.
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        // Sensor registrations resolve each sensor's own effective interval; DHT22 is
        // clamped to its 2-second minimum while the scheduler polls at a finer tick.
        if (appendSensorToTriggeringScheduler(
                &doorSensor, DoorWindowSensor::DOOR_OPENED_EVENT_IDENTIFIER, CHANGE) == 0 ||
            !appendSensorToScheduler(
                &pressureSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) ||
            !appendSensorToScheduler(
                &tempSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER) ||
            !appendSensorToScheduler(
                &gasSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            rollbackSensorRegistrations();
            Serial.println("[PharmaceuticalCleanRoom] Required sensor scheduler registration failed.");
            return false;
        }

        // Chain each aggregator through a diagnostic observer before the next level.
        aggregatorLevel1.setOutputHandler(&level1EventObserver);
        level1EventObserver.setOutputHandler(&aggregatorLevel2);
        aggregatorLevel2.setOutputHandler(&level2EventObserver);
        level2EventObserver.setOutputHandler(&aggregatorLevel3);
        aggregatorLevel3.setOutputHandler(&level3EventObserver);
        level3EventObserver.setOutputHandler(this);

        // Register patterns at each level
        setupLevel1PressureBreachPattern();
        setupLevel1EnvironmentalAnomalyPattern();
        setupLevel2ContaminationRiskPattern();
        setupLevel3QuarantineBatchPattern();

        // Launch internal background task workers
        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            rollbackSensorRegistrations();
            return false;
        }
        Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) + " Ready.").c_str());
        return true;
    }

    ~PharmaceuticalCleanRoom() override {
        stopAsynchronousEngine();
        // Demonstrate removePattern() by explicitly removing one pattern before cleanup.
        // In a real system, this could be used to dynamically disable patterns
        // when certain conditions change (e.g., maintenance mode).
        aggregatorLevel1.removePattern(COMPOSITE_PRESSURE_BREACH);

        // Remove all remaining patterns from all aggregator levels.
        aggregatorLevel1.cleanupPatterns();
        aggregatorLevel2.cleanupPatterns();
        aggregatorLevel3.cleanupPatterns();

    }

    /**
     * @brief Handles composite events from the Level 3 EventAggregator.
     *
     * Only the final Level 3 quarantine event triggers this device-level response.
     *
     * @param event The composite event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        switch (event.identifier) {
            case COMPOSITE_QUARANTINE_BATCH:
                // Level 3 matched: contamination risk confirmed.
                // Trigger full emergency response: HVAC lockdown, alarm, status LED.
                Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                    " *** QUARANTINE: Batch isolated, HVAC locked down. ***").c_str());
                hvacRelay.handle(RelayActuator::RELAY_OFF_COMMAND);
                buzzer.handle(Buzzer::PLAY_TONE_COMMAND);
                statusLed.handle(Led::TOGGLE_LED_COMMAND);
                Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
                    " Alarm active: " + (buzzer.isActive() ? "yes" : "no")).c_str());
                break;
            default:
                break;
        }
    }
};
//@} // Application Mediator Implementation

static PharmaceuticalCleanRoom* pharmaCleanRoomDevice = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);

    pharmaCleanRoomDevice = new PharmaceuticalCleanRoom(
        PTH_SENSOR_SOURCE_ID,
        DHT_SENSOR_PIN,
        GAS_SENSOR_ANALOG_PIN,
        GAS_SENSOR_DIGITAL_PIN,
        DOOR_SENSOR_PIN,
        HVAC_RELAY_PIN,
        BUZZER_PIN,
        STATUS_LED_PIN
    );
    if (pharmaCleanRoomDevice->start()) {
        Serial.println((String(PHARMA_CLEAN_ROOM_LOG_PREFIX) +
            " Clean room monitoring active — nested aggregator chain initialized.").c_str());
    } else {
        Serial.println("[PharmaceuticalCleanRoom] Startup failed; monitoring engine was not started.");
    }
}

void loop() {
    // Sensor sampling and event handling run asynchronously; this loop yields to FreeRTOS.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
