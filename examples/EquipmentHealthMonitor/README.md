# EquipmentHealthMonitor

This standalone example samples an HX711 load cell and a DHT22 using the framework's asynchronous engine. It reports a warning when the configured load-cell reading exceeds 5 g and prints a diagnostics snapshot every ten sensor data events. The sketch enables framework INFO logging, while `build_opt.h` enables the ESP32 core's INFO logger; both settings are needed for native log output because the core logger is disabled by default. No Wi-Fi or broker is required.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `EngineConfiguration` customizes worker resources, `LoadCellAmplifier` combines HX711 data-ready interrupts with periodic sampling, `DhtSensor` reports temperature events, and `Device::collectDiagnostics()` provides runtime health metrics. The sketch also demonstrates compile-time log-level selection.

**Applying these patterns:** Choose diagnostic fields and log levels that support your device's maintenance workflow, and use sensor-specific thresholds calibrated for the installation. Keep diagnostics observational: the reported heap, stack, and timing values are runtime snapshots, not guaranteed resource limits or performance measurements.

## Wokwi simulation

The circuit uses Wokwi's ESP32 DevKit V1, native 50 kg HX711, and DHT22 parts. The scenario changes the DHT22 temperature and HX711 load, checks the above-threshold warning and return to the simulated zero reading, and waits for a periodic diagnostics report. The HX711 scenario control represents applied load, not vibration frequency; diagnostics values are deliberately not asserted because they vary by build and run.

From the repository root, build the firmware and run the scenario:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/EquipmentHealthMonitor/build/wokwi examples/EquipmentHealthMonitor/EquipmentHealthMonitor.ino
wokwi-cli examples/EquipmentHealthMonitor --scenario scenario.yaml
```

The scenario verifies local firmware processing of simulated inputs and serial reporting only. It does not model mechanical vibration or establish equipment health, sensor accuracy, physical actuator behavior, electrical safety, or hardware performance.

## Physical ESP32 wiring

Use an ESP32-WROOM development board and connect all grounds together:

| Component | ESP32 connection |
|---|---|
| HX711 `DT` / `DOUT` | GPIO34 (input-only pin) |
| HX711 `SCK` | GPIO32 |
| HX711 `VCC` / `GND` | Supply and ground appropriate for the specific module |
| Load cell | The HX711 module's rated `E+`, `E-`, `A+`, and `A-` terminals |
| DHT22 `DATA` | GPIO27; add a 4.7–10 kΩ pull-up to 3.3 V if the sensor board does not include one |
| DHT22 `VCC` / `GND` | 3.3 V / ground, subject to the sensor module's specifications |

Before powering the circuit, verify the HX711 module's logic voltage and the ESP32 input/output limits. Do not connect a 5 V logic signal directly to an ESP32 pin; use a 3.3 V-compatible module or suitable level shifting. Calibrate the load-cell endpoints against known loads before using real measurements—the sketch's example calibration and Wokwi load values are not physical calibration data.

A load cell measures force/load; this setup does not measure vibration acceleration, frequency, or spectrum. Do not use this example as a safety instrument or as proof of machinery condition. Validate mounting, sensor calibration, wiring, electrical safety, and the intended maintenance policy on the target equipment before operational use.
