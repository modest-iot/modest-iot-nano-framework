# WaterFlowMonitor

This example samples a YF-S201 Hall-effect flow sensor. `WaterFlowSensor`
captures every rising edge in a sensor-owned GPIO interrupt and computes a flow
rate periodically from the accumulated pulse count. The nominal YF-S201
calibration is 450 pulses per liter; individual sensors and installations must
be calibrated against a known volume.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `WaterFlowSensor` counts GPIO pulse edges in an interrupt context and calculates a flow rate from the accumulated count on scheduled reads. The example separates fast pulse capture from slower application-level reporting.

**Applying these patterns:** Use interrupt-based pulse counting for sensors whose output frequency could be missed by periodic polling, then derive physical units using a calibration measured on the installed sensor. Keep the interrupt handler minimal and verify input voltage, pulse polarity, and maximum frequency for the chosen board and sensor.

## Wokwi simulation

The diagram uses an example-local custom YF-S201 flow sensor chip. Its
`frequencyHz` control sets the output pulse frequency, and the scenario verifies
zero flow, a 20 Hz input reported as approximately 2.67 L/min, and recovery to
zero after the pulses stop. This exercises the ESP32 interrupt counter and
periodic sensor-to-device event path; the chip outputs a controlled pulse train
and does not model liquid, pressure, or the physical sensor's accuracy.

Build the custom chip and ESP32 firmware from the repository root:

```sh
wokwi-cli chip compile examples/WaterFlowMonitor/chips/yf-s201-flow-sensor.chip.c \
  -o examples/WaterFlowMonitor/chips/yf-s201-flow-sensor.chip.wasm
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/WaterFlowMonitor/build/wokwi \
  examples/WaterFlowMonitor/WaterFlowMonitor.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/WaterFlowMonitor --scenario scenario.yaml
```

## Physical ESP32 wiring

Use a classic ESP32 DevKit and a YF-S201 flow sensor. The example's signal pin
is GPIO4. The sensor is commonly powered from 5 V, but its output must never
apply 5 V directly to an ESP32 GPIO. Confirm the specific module's output
circuit; use an appropriate 3.3 V pull-up or level shifter, and join the sensor
and ESP32 grounds.

| YF-S201 lead | ESP32 connection |
|---|---|
| VCC (commonly red) | Regulated 5 V supply suitable for the sensor |
| GND (commonly black) | ESP32 GND and supply GND |
| Signal (commonly yellow) | GPIO4 through a 3.3 V-safe interface |

The nominal 450-pulse/L calibration is a starting point, not a substitute for
measuring the installed sensor with a known volume and adjusting the
calibration accordingly. Wokwi validates pulse handling and software
calculations only; it does not validate plumbing, leakage, pressure rating,
electrical isolation, or real flow accuracy.