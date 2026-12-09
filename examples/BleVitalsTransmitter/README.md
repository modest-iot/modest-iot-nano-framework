# BleVitalsTransmitter

This example demonstrates the framework's BLE peripheral and telemetry-gateway path. It advertises as `VitalsBand`, packages pulse and DHT22 readings, and sends newline-delimited JSON telemetry to a connected BLE central using Nordic UART Service (NUS). It does not require Wi-Fi or an MQTT broker.

## Framework capabilities illustrated

- `BleConnectivityDriver` starts the BLE peripheral and advertises the configured device name.
- `BleGatewayClient` serializes telemetry and sends it as NUS notifications; the gateway exposes send success/failure statistics.
- `PulseSensor` and `DhtSensor` provide sensor events that the `Device` subclass packages into telemetry.
- The example keeps its Arduino `loop()` out of the sensing and telemetry workflow, which is handled by framework tasks.

## Run and inspect telemetry

Build and upload `BleVitalsTransmitter.ino` for a supported ESP32 board using the repository's normal Arduino build setup. Open Serial Monitor at 115200 baud, then use a phone or another BLE central that supports NUS:

1. Scan for and connect to `VitalsBand`.
2. Subscribe to the NUS TX notification characteristic.
3. Inspect the newline-delimited JSON records containing the heart-rate and temperature fields. The central must remain connected for notifications to be delivered. Failed sends are retained for framework retry, and cumulative success/failure statistics are printed to Serial about once per minute.

This is a framework transport demonstration, not a medical device or validated skin-temperature monitor.

## Important pulse-sampling limitation

The current sketch configures a 2,000 ms device scheduler tick, while `PulseSensor` documents that approximately 20 ms sampling is needed to resolve a pulse waveform. The current cadence is too slow for reliable BPM detection, so treat its heart-rate output as illustrative only. To adapt it for pulse sensing, use a sufficiently short scheduler tick and separately limit telemetry packaging to a slower rate so every fast sensor sample does not become a BLE notification. `SmartBandMqtt` is the example with a 20 ms scheduler tick and controlled pulse-signal scenario.

## Physical wiring and limitations

The sketch uses GPIO 15 for the pulse sensor's analog output and GPIO 4 for DHT22 data. Connect grounds together, power each module according to its specifications, and ensure every signal presented to an ESP32 input stays within the board's permitted range (normally no more than 3.3 V). Add a data-line pull-up for a bare DHT22 if its board/module does not include one. GPIO 15 is a strapping pin on classic ESP32 modules; verify its boot-level requirements with the exact board and sensor, or select a suitable boot-safe ADC pin and update `PULSE_SENSOR_PIN` before wiring.

Wokwi does not support the BLE central/peripheral behavior needed to automate this example's defining transport path, and this folder has no automation scenario. BLE pairing, phone compatibility, physical sensor calibration, and sustained radio behavior require validation on the intended hardware; no such physical test is claimed here.
