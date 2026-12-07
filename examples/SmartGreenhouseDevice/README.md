# SmartGreenhouseDevice

This example monitors soil moisture and air temperature to control an irrigation pump relay and a ventilation servo.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The device routes soil-moisture and DHT22 readings through event handling to make separate pump and ventilation decisions. It demonstrates combining an analog sensor with a digital sensor and driving different actuator types from application policy.

**Applying these patterns:** Keep each sensor’s calibration and decision threshold specific to the target device, then separate unrelated control decisions so one measurement does not accidentally drive another actuator. Add hysteresis, sensor-fault handling, and hardware-rated drivers before controlling a real pump or vent.

## Wokwi

The circuit uses a custom analog soil-moisture sensor chip with an interactive `Sensor output voltage (V)` control, a DHT22, a relay module, and a servo. The soil control drives the same GPIO34 ADC input used by a physical analog sensor; the sketch has no Wokwi-specific code. The automation scenario changes the soil output voltage across the pump threshold, then changes DHT22 temperature across the ventilation threshold. It asserts the pump's GPIO level and the example's actuator decisions; it does not prove pump or servo movement.

Compile the ESP32 firmware and custom chip from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/SmartGreenhouseDevice/build/wokwi examples/SmartGreenhouseDevice/SmartGreenhouseDevice.ino
wokwi-cli chip compile examples/common/chips/soil-moisture-sensor/soil-moisture-sensor.chip.c -o examples/common/chips/soil-moisture-sensor/soil-moisture-sensor.chip.wasm
```

Run the scenario from this directory:

```sh
wokwi-cli . --scenario scenario.yaml
```

## Physical ESP32 wiring

Use a classic ESP32 DevKit and join all grounds. Use an analog soil-moisture sensor/module whose analog output stays within the ESP32 ADC input limits. GPIO34 is input-only. The example's `MOISTURE_DRY_THRESHOLD` is a raw ADC count; calibrate it using the actual sensor, target board, ADC resolution, and attenuation before relying on automatic watering. The framework reports the target board's raw `analogRead()` value, which is not guaranteed to be a 0–1023 range.

| Device | ESP32 connection |
|---|---|
| Soil-moisture sensor AO / VCC / GND | GPIO34 / sensor-rated supply / GND |
| DHT22 DATA / VCC / GND | GPIO27 / 3.3 V / GND |
| Pump relay control input | GPIO26 |
| Vent servo signal | GPIO13 |

For a bare DHT22, add a 4.7–10 kΩ DATA pull-up to 3.3 V if the sensor does not include one. Power the servo from a suitable external supply and connect its ground to ESP32 ground; do not power a pump or other load directly from an ESP32 GPIO. Use a properly rated relay/driver and appropriate electrical isolation for the real pump.
