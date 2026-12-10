# WeatherStation

This example samples a DHT22, BME280, and BH1750, reports weather and battery readings, and switches to deep sleep when the battery is low. It also demonstrates NTP time synchronization and retaining the low-battery latch across deep-sleep restarts.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The device schedules sensors at different cadences, combines environmental and battery readings, uses network time, and applies an application policy to enter deep sleep when battery state requires it. It also demonstrates retaining a small state decision across sleep/restart cycles.

**Applying these patterns:** Match each sensor’s sampling cadence to its response time and the application’s freshness needs, then define what pending work must be handled before sleep. Calibrate battery measurement on the target board and measure actual sleep current; the simulator cannot establish energy consumption or battery life.

## Wokwi

The circuit uses Wokwi's DHT22 and potentiometer parts, plus two documented custom I²C simulators because Wokwi does not provide native BME280 or BH1750 parts. The shared BME280 model returns Bosch reference calibration and measurement data and exposes a `pressureRaw` control for deterministic register-level tests; it is not a physical sensor model. The shared BH1750 model has controllable `lux` and `available` values. The potentiometer wiper represents the battery divider's ADC output, not the battery voltage itself.

Compile the ESP32 sketch and custom chips from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/WeatherStation/build/wokwi examples/WeatherStation/WeatherStation.ino
wokwi-cli chip compile examples/common/chips/bme280/bme280.chip.c \
  -o examples/common/chips/bme280/bme280.chip.wasm
wokwi-cli chip compile examples/common/chips/bh1750/bh1750.chip.c \
  -o examples/common/chips/bh1750/bh1750.chip.wasm
```

Run the scenario from this directory:

```sh
wokwi-cli . --scenario scenario.yaml --timeout 180000
wokwi-cli . --scenario scenario-dark.yaml
```

The sketch takes an initial sensor sample during startup, then samples on its configured 30-second demonstration cadence. Wokwi control changes do not generate sensor events by themselves; changed DHT22, BH1750, and battery values appear in Serial after their next scheduled sample. `scenario.yaml` exercises live control changes and needs a longer CLI timeout because the sensors are scheduled independently; `scenario-dark.yaml` checks the dark-light startup case. The BME280 `pressureRaw` control changes its raw register input but does not model real atmospheric pressure. For a real battery-powered deployment, increase `DEFAULT_DEEP_SLEEP_INTERVAL_IN_MILLISECONDS` to a suitable, typically longer interval to reduce power consumption. These scenarios do not validate NTP availability, real sensor accuracy, ESP32 ADC calibration, or physical deep-sleep current.

## Physical ESP32 wiring

Use a classic ESP32 DevKit and join all grounds. The sketch uses GPIO21/GPIO22 for I²C and GPIO34 as an ADC-only input.

| Device | ESP32 connection |
|---|---|
| DHT22 DATA / VCC / GND | GPIO27 / 3.3 V / GND |
| BME280 SDA / SCL / VCC / GND | GPIO21 / GPIO22 / 3.3 V / GND; I²C address `0x76` |
| BH1750 SDA / SCL / VCC / GND | GPIO21 / GPIO22 / 3.3 V / GND; I²C address `0x23` |
| Battery divider output | GPIO34; use a 2:1 divider from the battery positive terminal to ADC and a shared ground |

For a bare DHT22, add a 4.7–10 kΩ DATA pull-up to 3.3 V if the module does not include one. Keep the ADC input within the ESP32's limits; a 2:1 divider maps a 4.2 V battery to 2.1 V. The sketch's ADC voltage scale is provisional and must be calibrated against a meter on the target board before relying on its battery thresholds. NTP synchronization requires network access.
