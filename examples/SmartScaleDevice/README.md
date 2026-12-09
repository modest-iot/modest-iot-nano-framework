# SmartScaleDevice

This example aggregates four independent HX711/load-cell channels and displays
the total on a 16×2 I²C LCD. Each channel uses a data-ready interrupt to wake
sampling; periodic reads perform the HX711 conversion and change detection.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** Four `LoadCellAmplifier` instances are sampled from their data-ready events, and the device aggregates their readings before updating a shared display. This demonstrates scaling a repeated sensor channel while keeping per-channel acquisition and whole-device presentation separate.

**Applying these patterns:** Use one driver instance per independent measurement channel, validate and calibrate each channel separately, and aggregate only after checking that its data is usable. For other multi-input devices, replace the load cells with equivalent independent sources and define how missing or stale channels affect the combined result.

## Wokwi simulation

The circuit uses four native 50 kg HX711 models and an I²C LCD. Its scenario
checks a 4.00 kg total from four 1.00 kg inputs, changes one corner to 19.3 kg
and expects a 22.30 kg total, then removes all loads and verifies return to
zero. The Serial total is printed only after the display update's I²C transfers
complete successfully. This confirms the software aggregation and accepted LCD
writes, not visual legibility or real load-cell accuracy.

Build the ESP32 firmware from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/SmartScaleDevice/build/wokwi \
  examples/SmartScaleDevice/SmartScaleDevice.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/SmartScaleDevice --scenario scenario.yaml
```

The sketch's default per-channel raw ranges are configured for the Wokwi HX711
model, which maps 0–21,000 raw counts to 0–50,000 g. These are simulator
calibration values, not universal HX711/load-cell calibration. Before physical
use, adjust `FRONT_LEFT_WOKWI_MAXIMUM_RAW_VALUE`,
`FRONT_RIGHT_WOKWI_MAXIMUM_RAW_VALUE`, `REAR_LEFT_WOKWI_MAXIMUM_RAW_VALUE`, and
`REAR_RIGHT_WOKWI_MAXIMUM_RAW_VALUE` to the measured raw range for each installed
cell at its known calibration weight; verify each corner independently before
relying on the total.

## Physical ESP32 wiring

Use a classic ESP32 DevKit, four HX711 modules, four load cells, and a
16×2 HD44780 LCD with an I²C backpack at address `0x27`. The example pins are:

| Channel / device | DOUT / SDA | SCK / SCL | Power |
|---|---:|---:|---|
| Front-left HX711 | GPIO4 | GPIO5 | Supply and ground per module |
| Front-right HX711 | GPIO18 | GPIO19 | Supply and ground per module |
| Rear-left HX711 | GPIO26 | GPIO27 | Supply and ground per module |
| Rear-right HX711 | GPIO32 | GPIO33 | Supply and ground per module |
| I²C LCD | GPIO21 | GPIO22 | 5 V and common ground, with 3.3 V-safe I²C levels |

Connect each load cell to its own HX711 bridge-input terminals and join all
grounds. Do not expose ESP32 pins to 5 V logic: use 3.3 V-compatible HX711
modules or suitable level shifting for DOUT, SCK, and the LCD I²C signals.
Calibrate each channel with known weights and verify corner summation, tare
stability, and safe mechanical mounting before use. The simulator does not
validate load-cell wiring, mounting, mechanical overload, calibration drift,
electrical levels, or visible display quality.