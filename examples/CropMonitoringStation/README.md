# CropMonitoringStation

This example samples soil moisture, air temperature/humidity, and ambient light at separate intervals. The sensor events are routed through the device mediator, and each reading queues a telemetry snapshot for an MQTT gateway.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The example combines analog, single-wire digital, and I²C sensors; registers each with the common measurement-request event; and assigns different sampling intervals through the scheduler. `PowerMode::Tickless` configures the sampler to use the tickless/light-sleep path between due readings, while telemetry is handed off through the asynchronous device queue.

**Applying these patterns:** Choose each sensor interval from its response time, the process being monitored, and the device's measured power budget. Check sensor registration and engine-start results, use event source IDs to distinguish sensors, and calibrate analog thresholds for the exact board and probe. Measure actual sleep current and wake behavior on the target rather than inferring battery life from the configured intervals.

## Wokwi

The circuit uses the shared controllable soil-moisture voltage chip, a native DHT22, and the shared controllable BH1750 model. The scenario changes all three inputs and asserts the resulting local serial readings, including the BH1750 dark-to-bright classification. For a practical simulator run, the Wokwi-only build uses 2/4/8-second intervals; the normal physical build retains 30/60/120 seconds:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-property build.partitions=huge_app --build-property upload.maximum_size=3145728 --build-property compiler.cpp.extra_flags=-DCROP_MONITORING_WOKWI_SIMULATION --build-path examples/CropMonitoringStation/build/wokwi examples/CropMonitoringStation/CropMonitoringStation.ino
wokwi-cli chip compile examples/common/chips/soil-moisture-sensor/soil-moisture-sensor.chip.c -o examples/common/chips/soil-moisture-sensor/soil-moisture-sensor.chip.wasm
wokwi-cli chip compile examples/common/chips/bh1750/bh1750.chip.c -o examples/common/chips/bh1750/bh1750.chip.wasm
wokwi-cli . --scenario scenario.yaml --timeout 60000
```

The Wokwi compile flag selects periodic timer operation because the initial simulator run panicked during the ESP32 light-sleep path; normal physical builds retain `PowerMode::Tickless`. The scenario does not require MQTT broker delivery. Wokwi assertions confirm simulated input processing and local event reporting only; they do not validate tickless sleep/wake, power savings, or physical sensor behavior. The simulated ADC reports about `2703` counts at 3.3 V with this board configuration; physical ADC scaling varies by board and attenuation. See [`examples/common/chips/README.md`](../common/chips/README.md) for shared-chip guidance.

## Physical ESP32 wiring

Use an ESP32 DevKit and join all grounds. Verify sensor power and output levels against the exact module documentation; ESP32 GPIOs are not 5 V tolerant.

| Device | ESP32 connection |
|---|---|
| Soil-moisture analog output | GPIO34 (ADC input) |
| Soil sensor supply / ground | Sensor-rated supply / GND |
| DHT22 DATA / VCC / GND | GPIO4 / 3.3 V / GND |
| BH1750 SDA / SCL | GPIO21 / GPIO22 |
| BH1750 VCC / GND / ADDR | 3.3 V / GND / GND or unconnected (default address `0x23`) |

For a bare DHT22, add a 4.7–10 kΩ pull-up from DATA to 3.3 V if the sensor does not include one. Ensure the soil sensor analog output never exceeds the ESP32 ADC input limit. The example reports raw ADC counts, not a standardized moisture percentage; calibrate the probe and thresholds in the actual soil and installation. The BH1750 model's lux control is a deterministic register input, not a calibrated optical environment.

The sketch exceeds the default ESP32 application partition, so the Wokwi build uses the 3 MB `huge_app` partition and its merged firmware image. That layout has no OTA app slot; choose and flash a suitable partition table for physical deployment. The configured MQTT endpoint is a plaintext demonstration on port 1883 and must be restricted to a trusted isolated network. Broker connectivity and telemetry delivery are not covered by the Wokwi scenario. Validate I²C wiring, sensor readings, tickless wake behavior, sleep current, and battery life on the physical board before deployment.