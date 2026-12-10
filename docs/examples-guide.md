# Examples and Learning Guide

The 28 sketches in [`examples/`](../examples/) show complete device behaviors built from framework components. Use this guide to find a starting point by capability, then read the example's `README.md` for build instructions, wiring, and simulator boundaries.

## Suggested learning path

1. **Start with event routing:** [`StatusIndicator`](../examples/StatusIndicator/) schedules a timer event and routes it to an LED; [`TogglableLedDevice`](../examples/TogglableLedDevice/) adds interrupt-driven button input and debounce.
2. **Connect sensor readings to outputs:** [`AirConditioningDevice`](../examples/AirConditioningDevice/) and [`SmartGreenhouseDevice`](../examples/SmartGreenhouseDevice/) combine sampling, application decisions, and local actuators.
3. **Compose events and rules:** [`IntrusionDetector`](../examples/IntrusionDetector/), [`SmartFactoryAlarm`](../examples/SmartFactoryAlarm/), and [`PharmaceuticalCleanRoom`](../examples/PharmaceuticalCleanRoom/) demonstrate time-windowed aggregation and multi-stage policy actions.
4. **Explore diagnostics and sensor-specific paths:** [`EquipmentHealthMonitor`](../examples/EquipmentHealthMonitor/), [`WaterFlowMonitor`](../examples/WaterFlowMonitor/), and [`VibrationMonitor`](../examples/VibrationMonitor/) cover diagnostics, pulse counting, and inertial sensing/inference.
5. **Move to service integrations:** use the advanced examples below after the local sensor/event paths are familiar; they need a companion device, broker, test API, or signing configuration.

## Capability index

| Capability or concept | Example | What to study / adaptation idea |
|---|---|---|
| Timer events and actuator commands | [StatusIndicator](../examples/StatusIndicator/) | Register a periodic event before engine startup, then route it to a local LED. The example uses an external LED on GPIO 27. |
| Interrupt input and debounce | [TogglableLedDevice](../examples/TogglableLedDevice/) | Observe press/release edges and adapt the debounced button pattern to local user controls. |
| Sensor scheduling, display, and actuator decisions | [AirConditioningDevice](../examples/AirConditioningDevice/) | Combine DHT22 readings, buttons, LCD updates, and servo commands; preserve a visible waiting/error state until readings are valid. |
| Soil sensing and multiple actuators | [SmartGreenhouseDevice](../examples/SmartGreenhouseDevice/) | Route soil and climate readings to independent pump/vent decisions; calibrate ADC thresholds for the target board and probe. |
| Staggered multi-sensor sampling and sleep policy | [CropMonitoringStation](../examples/CropMonitoringStation/) | Compare per-sensor sampling intervals and the periodic Wokwi demo with the physical tickless defaults; Wokwi does not validate sleep/wake or power savings. |
| Ambient-light/motion state control | [OutdoorSecurityLightController](../examples/OutdoorSecurityLightController/) | Combine independent light and motion inputs and review the safe output state on sensor faults. |
| Multi-instance event source routing | [PerimeterMonitor](../examples/PerimeterMonitor/) | Keep events from several same-type PIR sensors isolated to their respective zones and outputs. |
| Event aggregation and local alarms | [ColdChainMonitor](../examples/ColdChainMonitor/) | Correlate cargo/door conditions and adapt the policy to a safe, explicitly tested relay state. Some PIR interaction is manual in Wokwi. |
| Event aggregation with independent windows | [IntrusionDetector](../examples/IntrusionDetector/) | Compare separate motion/door and leak/door windows; keep unrelated event pairs from cross-triggering alerts. |
| Rule actions from composite events | [SmartFactoryAlarm](../examples/SmartFactoryAlarm/) | Follow event aggregation into `RulesEngine` decisions and local actuator commands. |
| Nested anomaly and quarantine policy | [PharmaceuticalCleanRoom](../examples/PharmaceuticalCleanRoom/) | Study filtered environmental/gas anomaly events flowing through nested aggregators to a safe-state policy. |
| Diagnostics snapshots and custom engine settings | [EquipmentHealthMonitor](../examples/EquipmentHealthMonitor/) | Report framework diagnostics alongside sensor readings without treating build-dependent heap/stack values as fixed targets; load is only a vibration proxy. |
| Multiple load-cell channels and aggregation | [SmartScaleDevice](../examples/SmartScaleDevice/) | Combine readings from four HX711 channels and present the result; real load-cell calibration requires known physical weights. |
| 1-Wire temperature and nonblocking alarm output | [PipeTemperatureMonitor](../examples/PipeTemperatureMonitor/) | Review DS18B20 event handling and warning/critical/recovery behavior without blocking the sampling path. |
| Water-flow pulse counting | [WaterFlowMonitor](../examples/WaterFlowMonitor/) | Convert interrupt pulse counts into a flow estimate; calibrate the sensor constant against a measured physical flow. |
| GPS UART and location parsing | [DriverAssistantDevice](../examples/DriverAssistantDevice/) | Parse NMEA data through the normal serial sensor path; the Wokwi NEO-6M chip supplies a prerecorded route. |
| Environmental I²C sensors and timekeeping | [WeatherStation](../examples/WeatherStation/) | Combine BME280/DHT22/light/battery readings and review timestamp fallback; Wokwi does not validate sleep power or battery calibration. |
| BME680 and OLED output | [IndoorAirQualityDisplay](../examples/IndoorAirQualityDisplay/) | Read environmental/gas fields and update an OLED; simulated gas resistance is not a calibrated IAQ or safety measurement. |
| Gas-sensor calibration and local feedback | [AirQualityMonitor](../examples/AirQualityMonitor/) | Exercise calibration, analog readings, LCD, and buzzer paths; simulated MQ-2 values do not model chemistry or accurate PPM. |
| Vibration features and local inference | [VibrationMonitor](../examples/VibrationMonitor/) | Inspect MPU6050 windowed features and inference flow; its steady simulated inputs do not represent real motor vibration. |
| RFID decision and actuator demonstration | [RfidAccessController](../examples/RfidAccessController/) | Follow SPI tag detection, allow/deny decisions, and servo commands; UID-only checks and a simulated servo are not secure/qualified access control. |
| Local security alarms and priority telemetry | [HomeSecurityDevice](../examples/HomeSecurityDevice/) | Keep local alarm behavior independent of broker connectivity and compare priority versus routine telemetry handling. |
| Pulse processing with optional MQTT | [SmartBandMqtt](../examples/SmartBandMqtt/) | Use its controlled waveform to study pulse sampling, event routing, DHT22, and button input. Simulated BPM is not medical validation. |
| BLE NUS telemetry | [BleVitalsTransmitter](../examples/BleVitalsTransmitter/) | Learn BLE advertising and JSON-line notifications to a phone/central; Wokwi does not support the BLE behavior needed for an automated scenario. See its guide before wiring. |
| Inbound MQTT commands and queue handoff | [RemoteLedController](../examples/RemoteLedController/) | Trace broker subscription → `Device::enqueueCommand()` → sampler-side RGB LED handling; requires a dedicated test broker and companion publisher. |
| HTTPS authentication and telemetry replay | [ClimateDataUploader](../examples/ClimateDataUploader/) | Study token acquisition and claim/send/ack replay with the isolated test API, not production credentials or endpoints. |
| CA-validated MQTT/TLS publishing | [MqttTlsDevice](../examples/MqttTlsDevice/) | Trace sensor telemetry over a CA-validated TLS socket; use its isolated test broker, and note the gateway has no MQTT client authentication. |
| Signed OTA and startup health checks | [OtaUpdateDevice](../examples/OtaUpdateDevice/) | Review signed-image verification and conditional rollback setup; requires local signing/secrets configuration and the correct deployed partition/bootloader settings. |

## Advanced integration examples

Start with the local examples above before these service- or configuration-dependent integrations:

- **`RemoteLedController`** needs an isolated MQTT broker and a synchronized publisher. It uses plaintext, unauthenticated MQTT on port 1883; never point the demonstration at production or an untrusted network.
- **`ClimateDataUploader`** needs a controlled HTTPS test API, a trusted CA configuration, and local test settings. Keep production credentials and endpoints out of the example configuration.
- **`MqttTlsDevice`** needs an isolated TLS broker, a trusted CA, and local settings. TLS protects transport and validates the broker certificate; the current MQTT client does not authenticate itself to the broker.
- **`OtaUpdateDevice`** needs a protected signing key, a generated public-key header, device-specific local settings, signed upload tooling, and a rollback-capable partition/bootloader configuration. Its OTA traffic is not encrypted.
- **`BleVitalsTransmitter`** needs a BLE central (for example, a phone app that supports Nordic UART Service) to receive notifications. Wokwi's lack of BLE support means its transport path requires a physical BLE-capable device for interactive validation.

These are advanced examples because their service setup and security assumptions are part of the exercise. Their README files explain isolated test configuration and what is not verified; do not treat successful local builds or simulator runs as evidence of production service availability.

## Wokwi coverage and its limits

In this checkout, 26 of the 28 examples have at least one checked-in Wokwi automation scenario, for 27 scenario YAML files total; `WeatherStation` has separate bright- and dark-light scenarios. `BleVitalsTransmitter` and `OtaUpdateDevice` have no automation scenario. The service-backed MQTT and HTTPS scenarios also require their documented test fixtures. The scenario count describes available files, not a guarantee that every external fixture is configured or every run has passed.

The ten-example Wokwi list in v2.0.0 release materials is the historical release-validation baseline, not the current checkout's expanded inventory. A Wokwi scenario verifies only the controllable simulator path; it does not qualify physical wiring, electrical safety, sensor calibration/chemistry, visible display quality, mechanical actuator behavior, production networking, or medical/security performance.
