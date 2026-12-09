# SmartBandMqtt

This example samples an analog pulse signal and a DHT22, reports a local button event, and can publish combined readings through MQTT when local Wi-Fi credentials are configured.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Device` schedules sensor measurements and routes their events to the application, `PulseSensor` derives BPM from an analog waveform, `DhtSensor` provides climate readings, and `Button` delivers a debounced interrupt-driven event. `SmartBandTelemetryPackage` defines a versioned telemetry schema; the MQTT gateway is optional so the local sensor path remains runnable offline.

**Applying these patterns:** Match the device scheduler tick to the fastest sensor sampling requirement, while allowing slower sensors to keep their own periods. Keep local safety or user feedback independent of broker connectivity, and only publish a combined sample after each required sensor has a valid reading. Pulse readings in this example are for software demonstration only, not medical or fitness-device validation.

## Wokwi simulation

The circuit uses a custom analog pulse-signal chip, a native DHT22, and a pushbutton. The chip holds a low baseline for one second so `PulseSensor` can establish its adaptive threshold, then emits triangular pulses. The scenario sets its `beatIntervalMilliseconds` control to 800 ms (75 BPM, aligned to the 20 ms sampling cadence) and checks the local heart-rate reading, a DHT22 sample, and the button event. Developers can adjust the chip control interactively to explore other signal rates; the automated scenario does not assert an in-run rate change. No MQTT or broker delivery is required.

Build the example firmware and custom chip from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/SmartBandMqtt/build/wokwi \
  examples/SmartBandMqtt/SmartBandMqtt.ino
wokwi-cli chip compile examples/SmartBandMqtt/chips/pulse-sensor-signal.chip.c \
  -o examples/SmartBandMqtt/chips/pulse-sensor-signal.chip.wasm
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/SmartBandMqtt --scenario scenario.yaml
```

The custom waveform validates the firmware's analog sampling and beat-detection path; it does not model a physical optical sensor, skin contact, motion artifacts, or clinically accurate heart rate. The custom chip's analog output and the Serial messages are simulator evidence only.

## Physical ESP32 wiring

Use a classic ESP32 DevKit/WROOM board and verify the pinout of the specific board. Join grounds. GPIO34 is an ADC1 input-only pin, suitable for the pulse-sensor output; ensure the module's analog output never exceeds the ESP32's 3.3 V input limit. Connect DHT22 DATA to GPIO4 with a 4.7–10 kΩ pull-up to 3.3 V if the sensor board does not include one. Connect the action button between GPIO14 and GND; the firmware enables the internal pull-up.

| Device | ESP32 connection |
|---|---|
| Pulse sensor analog output / power / ground | GPIO34 / module-rated supply / GND |
| DHT22 DATA / VCC / GND | GPIO4 / 3.3 V / GND |
| Action pushbutton | GPIO14 to GND; internal pull-up enabled |

Use a pulse sensor whose output voltage is compatible with the ESP32 ADC and configure its calibration and sampling needs for the actual board. No physical ESP32, pulse sensor, or DHT22 testing has been performed.
