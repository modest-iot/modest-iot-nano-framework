# TogglableLedDevice

This example toggles a local LED from an interrupt-driven pushbutton without polling the input in `loop()`.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Button` converts GPIO transitions into a debounced press event, `Device` routes that event to the application handler, and `Led` executes a toggle command. The button is registered for both edges so the sensor can observe release and recognize later presses; asynchronous engine startup occurs only after trigger registration succeeds.

**Applying these patterns:** Use the framework event path to keep application decisions separate from GPIO handling, and select a debounce interval appropriate to the switch and user interaction. For safety-relevant or noisy inputs, validate the electrical design and debounce behavior on the target rather than relying on this simple demonstration.

## Wokwi simulation

The circuit uses a native pushbutton on GPIO26 and an external LED on GPIO27 through a 220 Ω series resistor. The scenario checks the initial released/off state, two press/release cycles, and that releasing the button does not toggle the LED; it holds each state for at least 250 ms to exceed the configured 200 ms debounce interval. The simulated button has bounce disabled so transitions are deterministic; this does not model real contact bounce.

Build the sketch from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/TogglableLedDevice/build/wokwi \
  examples/TogglableLedDevice/TogglableLedDevice.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/TogglableLedDevice --scenario scenario.yaml
```

Serial assertions confirm that the firmware handled each press, and pin assertions check simulated input/output levels. They do not prove physical switch reliability, LED visibility, or electrical safety.

## Physical ESP32 wiring

Use a classic ESP32 DevKit/WROOM board and connect all grounds. The pushbutton is normally open between GPIO26 and GND; the firmware enables the ESP32's internal pull-up, so the input is HIGH when released and LOW when pressed. Connect GPIO27 through a 220–330 Ω current-limiting resistor to the LED anode, and connect its cathode to GND. This is an external LED, not a presumed onboard LED.

The example's 200 ms debounce setting is illustrative and does not guarantee rejection of all switch noise or wiring faults. Confirm GPIO voltage limits and the resistor/LED current for the chosen board and components. No physical ESP32, switch, or LED test has been performed.