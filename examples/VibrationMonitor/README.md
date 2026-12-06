# VibrationMonitor

This example samples an MPU6050, extracts windowed per-axis RMS and peak-to-peak
acceleration features, passes them to an emlearn-generated classifier, and
commands a buzzer when the model reports an anomaly.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The example connects `ImuSensor` acquisition to windowed feature extraction and an emlearn inference controller, then routes the classification to a buzzer action. It demonstrates a complete local sensor-to-model-to-actuator path.

**Applying these patterns:** Train and validate a model with data from the target sensor mounting and operating conditions, and keep feature units, scaling, sampling rate, and window length consistent with training. The simulator’s steady acceleration values are not representative vibration data, and this example is not a machine-safety monitor.

## Wokwi simulation

The circuit uses Wokwi's controllable MPU6050 and a piezo buzzer. The automation
scenario starts with the normal 1 g Z-axis reading, changes X and Z acceleration
to trigger the model's anomaly classification, then restores normal inputs. The
scenario checks the initialization and inference messages; the anomaly message
is emitted immediately before the sketch issues the buzzer tone command. It does
not assert the audible sound or physical actuator response.

Build the ESP32 firmware from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/VibrationMonitor/build/wokwi \
  examples/VibrationMonitor/VibrationMonitor.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/VibrationMonitor --scenario scenario.yaml
```

The model's features are quantized as `g × 1000`; the sketch scales the
`ImuSensor`'s g-force features to this training unit before inference. Wokwi
controls set steady acceleration values and exercise the software decision
path; they do not generate realistic vibration waveforms. The current example
samples once per second, which is not sufficient to measure typical machinery
vibration frequencies. Select a sampling rate, sensor bandwidth, feature window,
and model trained for the target installation before using physical equipment.

## Physical ESP32 wiring

Use a classic ESP32 DevKit and an MPU6050 module with 3.3 V-compatible I²C logic.
The example uses the ESP32 default I²C pins and an active-high tone output.

| Device | ESP32 connection |
|---|---|
| MPU6050 SDA | GPIO21 (SDA) |
| MPU6050 SCL | GPIO22 (SCL) |
| MPU6050 VCC / GND | 3.3 V / GND |
| MPU6050 AD0 | GND or leave at its module's default low level (I²C address `0x68`) |
| Piezo buzzer positive / negative | GPIO13 / GND |

Join grounds. Use only a piezo or a suitable transistor/driver interface for the
buzzer output; do not drive a high-current sounder directly from the GPIO. This
example and its simulator scenario do not qualify vibration safety, sensor
mounting, calibration, or industrial alarm performance.