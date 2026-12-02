/**
 * @file WaterFlowMonitor.ino
 * @brief Water consumption monitor with real-time flow rate measurement.
 *
 * Uses a YF-S201 Hall effect flow sensor to measure water flow rate in liters per
 * minute. A sensor-owned rising-edge ISR counts pulses, and the periodic sampler
 * computes the flow rate from that count.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with async engine for loop-less execution
 * - `WaterFlowSensor` with Hall effect pulse counting
 * - Per-instance rising-edge pulse capture inside `WaterFlowSensor`
 * - `appendSensorToScheduler()` for periodic flow-rate computation
 * - Periodic flow rate computation via `getFlowRateInLitersPerMinute()`
 * - Cross-task event routing via `on(Event)` handler
 * @date 2026-11-09
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

/** @brief GPIO input connected to the flow sensor's pulse output. */
static const int WATER_FLOW_SIGNAL_PIN = 4;
/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;
/** @brief Periodic flow-rate sampling interval. */
static const unsigned long SAMPLING_INTERVAL_IN_MILLISECONDS = 1000;
/** @brief Main-loop delay; application work is performed asynchronously. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;
/** @brief Default hardware timer channel index. */
static const int TIMER_GROUP_INDEX = 0;
/** @brief Asynchronous engine queue depth. */
static const int ASYNC_ENGINE_QUEUE_DEPTH = 16;
/** @brief Startup confirmation printed after the engine starts. */
static const char* SYSTEM_BOOT_MESSAGE = "[System Boot] Water Flow Monitor active.";
/** @brief Flow-rate diagnostic format. */
static const char* FLOW_RATE_FORMAT = "Flow rate: %.2f L/min";

/**
 * @brief Water Flow Monitor Device.
 * Monitors water flow rate using a YF-S201 Hall effect sensor with a sensor-owned
 * rising-edge pulse counter and periodic flow-rate computation.
 */
class WaterFlowMonitor : public Device {
public:
    ~WaterFlowMonitor() override { stopAsynchronousEngine(); }

private:
    WaterFlowSensor flowSensor;

    /**
     * @brief Logs the current flow rate to Serial.
     */
    void logFlowRate() {
        char buffer[32];
        snprintf(buffer, sizeof(buffer), FLOW_RATE_FORMAT, flowSensor.getFlowRateInLitersPerMinute());
        Serial.println(buffer);
    }

public:
    WaterFlowMonitor(int signalPin)
        : Device(SAMPLING_INTERVAL_IN_MILLISECONDS, TIMER_GROUP_INDEX),
          flowSensor(signalPin, this)
    {
        // Register periodic flow-rate calculation. WaterFlowSensor captures each
        // rising edge independently so trigger coalescing cannot lose pulses.
        if (!appendSensorToScheduler(&flowSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            return;
        }

        if (!initializeAsynchronousEngine(ASYNC_ENGINE_QUEUE_DEPTH)) {
            return;
        }
    }

    /**
     * @brief Handles sensor data-ready events to log the flow rate.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            logFlowRate();
        }
    }
};

static WaterFlowMonitor* waterFlowApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("WFM-211 FW 1.0.0");
    waterFlowApplication = new WaterFlowMonitor(WATER_FLOW_SIGNAL_PIN);
    if (!waterFlowApplication->isAsynchronousEngineStarted()) {
        Serial.println("[WaterFlowMonitor] Engine startup failed; monitoring was not started.");
        return;
    }
    Serial.println(SYSTEM_BOOT_MESSAGE);
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, sensor sampling, and flow monitoring asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
