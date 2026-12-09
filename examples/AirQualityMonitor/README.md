# AirQualityMonitor

This example samples an MQ-2-style gas sensor, averages clean-air resistance during calibration, estimates LPG concentration from the resulting `Rs/R0` ratio, updates an I²C LCD, sounds a buzzer when the configured threshold is crossed, and queues readings for MQTT telemetry.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `GasSensor` raw, calibration, and accurate operating modes; scheduled sensor sampling and event delivery; threshold-driven display and buzzer actions; and telemetry handoff to an MQTT gateway. The Wokwi scenario drives the same analog input used by the firmware and checks local behavior without depending on a broker.

**Applying these patterns:** Keep sensor acquisition and local protective actions independent of optional network delivery. Treat the framework's example gas coefficients and `PPM` output as a demonstration only; use the exact sensor module's calibration curve, load resistance, ADC characteristics, warm-up requirements, and validated alarm policy for a real application.

## Wokwi simulation

The circuit uses an ESP32 DevKit V1, a custom MQ-2-style signal source, a 16×2 I²C LCD, and a buzzer. The custom chip's `outputVoltage` control drives GPIO34 (ADC input) from 0 to 3.3 V; its separate `gasDetected` control drives GPIO25 HIGH when active. GPIO25 avoids the classic ESP32 strapping pins. The scenario holds the analog signal at 1.0 V through the firmware's 30-second/10-reading clean-air calibration, changes it to 0.8 V to cross the simulated `Rs/R0` detection threshold, then restores 1.0 V to check recovery. These voltages are chosen to exercise software thresholds, not to represent MQ-2 concentrations.

### Run the project in Wokwi's website editor

You can make a browser-based project without the local Arduino CLI or Wokwi CLI. This is a manual interactive simulation; `scenario.yaml` is for the CLI workflow below and does not run in the website editor.

1. Create a new ESP32 Arduino project at [Wokwi](https://wokwi.com/projects/new/esp32). In the code editor, replace the starter sketch with the contents of [`AirQualityMonitor.ino`](AirQualityMonitor.ino).
2. Open the Library Manager and add `Modest-IoT-Nano-Framework` version `2.0.0` and `MQTT` version `2.6.0`. Alternatively, add a `libraries.txt` file containing:

   ```text
   Modest-IoT-Nano-Framework@2.0.0
   MQTT@2.6.0
   ```

3. Add the custom signal model: in the diagram editor, click **+**, choose **Custom Chip**, select C, and name it `mq-2-sensor-signal`. Replace its generated source and definition with [`mq-2-sensor-signal.chip.c`](chips/mq-2-sensor-signal.chip.c) and [`mq-2-sensor-signal.chip.json`](chips/mq-2-sensor-signal.chip.json). Wokwi builds the chip from these files in the website project; the local `.wasm` and `wokwi.toml` configuration are for the CLI workflow and are not needed here.
4. Open the diagram editor's `diagram.json` file and replace it with [`diagram.json`](diagram.json). Keep the custom chip's project name exactly `mq-2-sensor-signal`, as the diagram refers to it as `chip-mq-2-sensor-signal`.
5. Add a file named `partitions.csv` at the Wokwi project root and copy in the contents of [`partitions.csv`](partitions.csv) from this example folder. This 3 MB application layout is needed because the firmware exceeds the default ESP32 application partition; Wokwi's website simulator uses the file to select the partition table.

6. Start the simulation and use the MQ-2 chip's controls. Begin with `outputVoltage` at `1.0` V and `gasDetected` at `0`; wait for the Serial Monitor to report `mode=ACCURATE`. Set the voltage to `0.8` V and `gasDetected` to `1` to exercise detection, then restore `1.0` V and `0` to exercise recovery. Observe the Serial Monitor, LCD, and buzzer. The sketch's MQTT broker address is a placeholder, so broker connectivity and telemetry delivery are not part of this local behavior check.

Wokwi's [ESP32 guide](https://docs.wokwi.com/guides/esp32) describes the website-only `partitions.csv` behavior; see also its guides for [Arduino libraries](https://docs.wokwi.com/guides/libraries) and [custom chips](https://docs.wokwi.com/chips-api/getting-started). The controls provide repeatable signal inputs but do not model MQ-2 chemistry, heater behavior, warm-up, ageing, or calibrated PPM. The browser simulation is not physical hardware validation.

Build the signal chip and firmware from the repository root, then run the automation scenario:

```sh
wokwi-cli chip compile examples/AirQualityMonitor/chips/mq-2-sensor-signal.chip.c
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-property build.partitions=huge_app --build-property upload.maximum_size=3145728 --build-path examples/AirQualityMonitor/build/wokwi examples/AirQualityMonitor/AirQualityMonitor.ino
wokwi-cli examples/AirQualityMonitor --scenario scenario.yaml --timeout 90000 --timeout-exit-code 0
```

The build produces a merged firmware image containing the bootloader, matching `huge_app` partition table, and application. Wokwi must use this merged image (`.ino.merged.bin`), not the application-only `.ino.bin`, so the simulator boots with the same partition layout used to build the sketch.

The scenario checks the calibration prompt, sensor mode/detection diagnostics, successful LCD I²C updates and backlight commands, buzzer software state, and the custom chip's digital output. An accepted I²C transfer does not prove that LCD characters are legible, and a buzzer command/state does not prove audible output. The custom chip does not model gas chemistry, heater behavior, MQ-2 response time, sensor ageing, or calibrated PPM. Wi-Fi/MQTT availability and delivery are deliberately not assertions.

## Physical ESP32 wiring and limitations

The firmware pin assignments are GPIO34 for analog input, GPIO25 for the digital threshold input, GPIO13 for the buzzer, and GPIO21/GPIO22 for I²C SDA/SCL. GPIO25 avoids classic ESP32 boot-strapping pins; still check the exact target-board pinout before wiring.

| Device signal | ESP32 connection | Important condition |
|---|---|---|
| MQ-2 module `A0` | GPIO34 through a suitable analog interface | Ensure the maximum voltage at the ESP32 ADC is within the board's input limits. |
| MQ-2 module `D0` | GPIO25 through a suitable level interface | Verify the module's polarity and output type; configure `GasSensor::DigitalInputPolarity` if using its digital mode. |
| MQ-2 module supply | Separate regulated supply as required by the exact module; common ground with ESP32 | MQ-2 heaters commonly require 5 V and substantial current. Do not power the heater from an ESP32 GPIO or assume a 3.3 V rail is adequate. |
| I²C LCD SDA/SCL | GPIO21/GPIO22 | Use pull-ups or a level shifter that keeps bus signals within ESP32-safe voltage limits; some 5 V LCD backpacks pull SDA/SCL up to 5 V. |
| Passive buzzer signal/ground | GPIO13 / GND | Use a suitable transistor driver if the buzzer current exceeds the GPIO rating. |

Never connect a module's 5 V analog or digital output directly to an ESP32 GPIO. Verify levels with the sensor output disconnected from the ESP32 before wiring; use appropriate dividers or level shifters and common ground. Follow the datasheet for the exact module's heater supply, initial burn-in, and clean-air stabilization. The framework's 30-second software calibration is not MQ-2 heater warm-up or manufacturer calibration; [Winsen's MQ-2 specifications](https://www.winsen-sensor.com/sensors/combustible-sensor/mq2.html) specify an initial preheat period of over 48 hours for their standard test conditions. The default framework gas coefficients are illustrative and do not establish accurate LPG PPM or suitability for life-safety use.

The example's library/dependency footprint exceeds the default ESP32 app partition, so the Wokwi compile command selects the 3 MB `huge_app` application partition (without OTA space). Use a partition layout suitable for the application on a physical board, and ensure the flashed firmware and partition table match; `huge_app` is not compatible with an OTA workflow requiring two app slots.

The example's demo Wi-Fi/MQTT settings are not production credentials or a secure transport configuration. Use a reachable trusted-network broker only where appropriate; a failed broker connection does not invalidate the local sensor/display/alarm scenario. Wokwi and compilation do not validate physical wiring, electrical safety, MQ-2 measurement accuracy, alarm audibility, or deployment behavior. No physical ESP32/MQ-2 test has been performed.
