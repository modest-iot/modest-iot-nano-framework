# StatusIndicator

This example blinks an external status LED by routing periodic timer events through the Modest IoT Nano Framework event handler to the `Led` actuator.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Device` provides the periodic sampler timer and asynchronous execution, `SamplingScheduler` maps a custom event to an interval, the application handles that event, and `Led` applies a toggle command. The scheduler registration is checked before starting the engine so a failed registration cannot be reported as a running indicator.

**Applying these patterns:** Replace the fixed toggle with explicit status events for conditions such as initialization, connectivity, or faults, and choose a cadence that fits the user interface and power budget. Timer intervals and task scheduling are not hard real-time guarantees; use measured timing and a suitable platform design when the application has strict timing needs.

## Wokwi simulation

The circuit uses an ESP32 DevKit V1, with GPIO27 driving an external blue LED through a 220 Ω series resistor. The scenario checks that startup completes and the output alternates low/high over three timer events. It verifies simulated GPIO and event handling, not exact 500 ms timing, physical LED visibility, or electrical safety.

Build the sketch from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/StatusIndicator/build/wokwi \
  examples/StatusIndicator/StatusIndicator.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/StatusIndicator --scenario scenario.yaml
```

## Physical ESP32 wiring

For a classic ESP32 DevKit/WROOM board, connect GPIO27 to the LED anode through a 220–330 Ω current-limiting resistor and connect the LED cathode to GND. GPIO27 is used instead of the classic ESP32 GPIO2 strapping pin. Confirm the selected board's pinout and LED current before wiring. This example does not validate board-specific boot behavior or physical LED operation.

No physical ESP32 or LED testing has been performed.