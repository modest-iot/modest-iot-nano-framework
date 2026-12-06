# IntrusionDetector

This example combines a PIR motion sensor, a door/window contact, and a water-leak sensor. Motion plus an open door within 10 seconds raises an intrusion alert; a leak plus an open door within 30 seconds raises a separate leak-near-entry warning.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The example routes interrupt-triggered sensor events through `EventAggregator`, registers two independent AND patterns with different time windows, and sends matching composite events to the device's `on()` handler. It configures the buzzer before asynchronous processing starts and uses a latched LED command for the intrusion alert.

**Applying these patterns:** Use event aggregation when a policy depends on multiple independent observations, and choose a time window that matches the real process rather than treating event arrival as simultaneous. Define how alerts are acknowledged/reset, how sensor faults affect the policy, and whether local actions must continue when networking is unavailable. The example's standard patterns match event identifiers only; they do not prove that the underlying sensors are calibrated or trustworthy.

## Wokwi simulation

The circuit uses the shared `pir-motion-sensor` control chip, a door pushbutton with an external pull-down, an active-low leak pushbutton, a buzzer, and an alert LED. The automation scenario checks that motion alone does not activate outputs, lets that motion event expire before the leak/door pair, verifies the leak warning does not light the intrusion LED, waits for the 30-second leak window to expire, then verifies a new motion/door pair activates the intrusion LED and buzzer command. The scenario takes about 42 seconds because it exercises the configured windows.

Build the shared chip and firmware from the repository root:

```sh
wokwi-cli chip compile examples/common/chips/pir-motion-sensor/pir-motion-sensor.chip.c \
  -o examples/common/chips/pir-motion-sensor/pir-motion-sensor.chip.wasm
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/IntrusionDetector/build/wokwi \
  examples/IntrusionDetector/IntrusionDetector.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/IntrusionDetector --scenario scenario.yaml --timeout 90000
```

Serial assertions verify the firmware's event and command path, and the LED pin assertion checks the simulated GPIO state. The buzzer message means the firmware started a tone command; it does not prove audible output. The PIR control drives a digital level and does not model infrared detection, range, hold time, or wiring faults. The scenario does not test broker/cloud delivery, physical sensor behavior, electrical safety, or a real alarm system.

## Physical ESP32 wiring

Use a classic ESP32 DevKit/WROOM board and join all grounds. The selected pins avoid the classic ESP32 strapping pins used by the former door and LED assignments.

| Device | ESP32 connection |
|---|---|
| PIR OUT / VCC / GND | GPIO18 / module-rated supply / common GND |
| Door contact | GPIO19 to 3.3 V when open; add an external 10 kΩ pull-down from GPIO19 to GND |
| Water-leak digital output | GPIO4; the example treats LOW as leak detected and enables the GPIO pull-up |
| Buzzer signal / GND | GPIO25 / common GND; use a suitable transistor/driver if the buzzer exceeds GPIO drive limits |
| Alert LED | GPIO26 through a current-limiting resistor to GND |

Verify the specific PIR and leak module's output polarity, supply requirements, and maximum output voltage before connecting it. ESP32 GPIOs are not 5 V tolerant; level-shift or otherwise condition any signal that can exceed the ESP32 input limits. The LED remains latched on after an intrusion alert in this demonstration; an application should define and implement its own authenticated/operator reset policy. No physical ESP32, sensors, or alarm hardware have been tested.