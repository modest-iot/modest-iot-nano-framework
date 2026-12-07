/**
 * @file TogglableLedDevice.ino
 * @brief Interactive pushbutton that toggles an LED on each press.
 *
 * A practical device for demonstrating interrupt-driven sensor operation: a physical
 * button press triggers a GPIO interrupt, the framework debounces the signal, and
 * dispatches a toggle command to an LED actuator — all without polling in `loop()`.
 *
 * @par Modest IoT Nano Framework aspects illustrated:
 * - `Device` base class with `initializeAsynchronousEngine()` for loop-less execution
 * - `Button` sensor with interrupt-driven operation via `appendSensorToTriggeringScheduler()`
 * - `Led` actuator with prebuilt `TOGGLE_LED_COMMAND`
 * - Event routing via `on(Event)` handler with `BUTTON_PRESSED_EVENT_IDENTIFIER`
 * - Direct actuator command dispatch via `handle(Command)`
 * - Debounce timing configured per-button instance
 * @date 2026-06-12
 * @version 1.0
 */

#include <Arduino.h>
#include <ModestIoT.h>

/** @brief Serial communication baud rate. */
static const unsigned long SERIAL_BAUD_RATE = 115200;

/** @brief Delay in the main loop when no work is pending. */
static const unsigned long MAIN_LOOP_DELAY_IN_MILLISECONDS = 60000;

/** @brief Interrupt on both button press and release transitions. */
static const int BUTTON_INTERRUPT_MODE = CHANGE;

/** @name Serial Output Configuration */
//@{
/** @brief Log prefix for all TogglableLedDevice serial output. */
static const char* TOGGLABLE_LED_DEVICE_LOG_PREFIX = "[TogglableLedDevice]";
//@} // Serial Output Configuration

/** @name Application Mediator Implementation */
//@{

class TogglableLedDevice : public Device {
public:
    ~TogglableLedDevice() override { stopAsynchronousEngine(); }

    private:
    Button toggleLedButton; // Purpose-driven semantic member name
    Led statusLed;          // Purpose-driven semantic member name

    public:
    /**
     * @param buttonPin GPIO target connected to the physical pushbutton.
     * @param ledPin GPIO target connected to the physical status LED.
     * @param timerChannel Dedicated hardware 64-bit timer group index (0-3).
     */
    TogglableLedDevice(int buttonPin, int ledPin, uint8_t timerChannel = 0)
    : Device(50, timerChannel), // Setup polling intervals at a safe 50ms task tick
    toggleLedButton(buttonPin, 200, this), // Pass pin, 200ms debounce window, and parent context
    statusLed(ledPin, false, this)              // Pass pin, false initial active state, and parent context
    {
        // Register both button edges so processEvent() can track release as well as press.
        // The button sensor emits a press event only after a debounced LOW transition.
        // IMPORTANT: Registration must occur before initializeAsynchronousEngine(), because
        // the engine start guard rejects any registration after the engine is running.
        if (appendSensorToTriggeringScheduler(&toggleLedButton,
                                              Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                              BUTTON_INTERRUPT_MODE) == 0) {
            Serial.println("[TogglableLedDevice] Button interrupt registration failed.");
            return;
        }

        // Launch internal background task workers with a bounded queue depth of 5.
        if (!initializeAsynchronousEngine(5)) {
            return;
        }
    }

    /**
     * @brief Inversion of Control interface contract handler.
     * Intercepts framework events dispatched from the background worker tasks.
     * @param event The triggered event context payload.
     * @runs_on{sampler}
     */
    void on(Event event) override {
            // Intercept and evaluate the specific pre-defined button event token
        if (event.identifier == Button::BUTTON_PRESSED_EVENT_IDENTIFIER) {

            // Route the pre-instantiated static toggle command directly to the actuator.
            // The mediator maintains no local state tracking variables or toggles!
            statusLed.handle(Led::TOGGLE_LED_COMMAND);

            Serial.println((String(TOGGLABLE_LED_DEVICE_LOG_PREFIX) + " Toggle LED Button press event caught -> LED toggle dispatched.").c_str());
        }
    }
};
//@} // Application Mediator Implementation

/** @name Top-Level Declarative Canvas */
//@{

// Clean configuration canvas constants aligned perfectly with member variable naming
static const int     TOGGLE_BUTTON_PIN  = 26; // Mapped pushbutton GPIO
static const int     STATUS_LED_PIN     = 27; // External status LED GPIO
static const uint8_t CORE_TIMER_CHANNEL = 0;

static TogglableLedDevice* togglableLedApplication = nullptr;

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    Device::setFirmwareVersion("TLD-110 FW 1.0.0");

    // Boot the framework application.
    // Background execution queues, FreeRTOS tasks, and hardware alarm vectors launch automatically!
    togglableLedApplication = new TogglableLedDevice(TOGGLE_BUTTON_PIN, STATUS_LED_PIN, CORE_TIMER_CHANNEL);

    if (!togglableLedApplication->isAsynchronousEngineStarted()) {
        Serial.println("[TogglableLedDevice] Engine startup failed; toggle control was not started.");
        delete togglableLedApplication;
        togglableLedApplication = nullptr;
        return;
    }
    Serial.println((String(TOGGLABLE_LED_DEVICE_LOG_PREFIX) + " Loop-less interactive toggle node active.").c_str());
}

void loop() {
    // The master loop is completely clean and empty.
    // The framework handles all timing, MQTT communication, and LED control asynchronously.
    // vTaskDelay clarifies that this loop yields to FreeRTOS — the device is loopless.
    vTaskDelay(pdMS_TO_TICKS(MAIN_LOOP_DELAY_IN_MILLISECONDS));
}
//@} // Top-Level Declarative Canvas