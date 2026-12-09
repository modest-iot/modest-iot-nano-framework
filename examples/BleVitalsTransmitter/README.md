# BleVitalsTransmitter

This example demonstrates the framework's BLE peripheral and telemetry-gateway path. It advertises as `VitalsBand`, packages pulse and DHT22 readings, and sends newline-delimited JSON telemetry to a connected BLE central using Nordic UART Service (NUS). It does not require Wi-Fi or an MQTT broker.

## Framework capabilities illustrated

- `BleConnectivityDriver` starts the BLE peripheral and advertises the configured device name.
- `BleGatewayClient` serializes telemetry and sends it as NUS notifications; success means the local BLE driver accepted the notification request, not that the central confirmed receipt.
- `PulseSensor` and `DhtSensor` provide sensor events that the `Device` subclass packages into telemetry.
- The example keeps its Arduino `loop()` out of the sensing and telemetry workflow, which is handled by framework tasks.

## Run and inspect telemetry

Build and upload `BleVitalsTransmitter.ino` for a supported ESP32 board using the repository's normal Arduino build setup. Open Serial Monitor at 115200 baud, then use a phone or another BLE central that supports NUS:

1. Scan for and connect to `VitalsBand`.
2. Subscribe to the NUS TX notification characteristic.
3. Inspect the newline-delimited JSON records containing the heart-rate and temperature fields. The central must remain connected and subscribed to the TX characteristic. BLE notifications have no peer receipt acknowledgment, so a locally accepted notification is removed from the framework queue on a best-effort basis; actual central receipt is not guaranteed. Temporary disconnection or transmit failures remain eligible for framework retry, while payloads too large for the fixed serialization buffer are rejected permanently instead of retrying. Cumulative local send-attempt success/failure statistics are printed to Serial about once per minute.

This is a framework transport demonstration, not a medical device or validated skin-temperature monitor.

## Pulse sampling and telemetry cadence

The device scheduler tick follows `PulseSensor`'s 20 ms default so the pulse waveform is sampled at the documented resolution. The DHT22 retains its own 2,000 ms minimum interval, and telemetry snapshots are queued no more than once every 5 seconds even though pulse events arrive more frequently. This improves the example's sampling path but does not validate BPM accuracy for a physical pulse sensor; `SmartBandMqtt` has the controlled pulse-signal Wokwi scenario.

## Physical wiring and limitations

The sketch uses GPIO 15 for the pulse sensor's analog output and GPIO 4 for DHT22 data. Connect grounds together, power each module according to its specifications, and ensure every signal presented to an ESP32 input stays within the board's permitted range (normally no more than 3.3 V). Add a data-line pull-up for a bare DHT22 if its board/module does not include one. GPIO 15 is a strapping pin on classic ESP32 modules; verify its boot-level requirements with the exact board and sensor, or select a suitable boot-safe ADC pin and update `PULSE_SENSOR_PIN` before wiring.

Wokwi does not support the BLE central/peripheral behavior needed to automate this example's defining transport path, and this folder has no automation scenario. BLE pairing, phone compatibility, physical sensor calibration, and sustained radio behavior require validation on the intended hardware; no such physical test is claimed here.
