# IndoorAirQualityDisplay

This example reads temperature, humidity, pressure, and low-range gas resistance
from a BME680 and renders them on a 128×64 SSD1306 OLED. Gas resistance is shown
as an uncalibrated VOC proxy only; the example does not calculate a validated
IAQ index, VOC concentration, or health/safety threshold.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The example uses the framework’s BME680 environmental-sensor driver and shared I²C bus alongside an SSD1306 OLED actuator. It demonstrates collecting multiple environmental values and presenting them locally, while keeping the gas-resistance value explicitly separate from a validated air-quality index.

**Applying these patterns:** Reuse the sensor and display interfaces to build a local dashboard for other measured quantities. Confirm sensor calibration and units, handle failed bus transfers, and only label derived values as an IAQ or safety metric when a validated algorithm and suitable calibration support that claim.

## Wokwi simulation

Wokwi does not provide a native BME680 part, so this example uses a local
register-level custom chip. The model exposes the BME680 chip ID, calibration
blocks, forced-mode register, and a valid 17-byte low-range measurement field.
Its controls supply raw ADC values; the scenario checks that the sketch receives
an initial sample and another sample after temperature, humidity, and gas ADC
controls change. The Serial record is emitted only after the OLED I²C update
succeeds. It does not assert OLED pixel legibility or emulate gas chemistry,
heater physics, BME680 calibration accuracy, or a certified IAQ index.

Build the custom chip and ESP32 firmware from the repository root:

```sh
wokwi-cli chip compile examples/IndoorAirQualityDisplay/chips/bme680-simulator.chip.c \
  -o examples/IndoorAirQualityDisplay/chips/bme680-simulator.chip.wasm
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/IndoorAirQualityDisplay/build/wokwi \
  examples/IndoorAirQualityDisplay/IndoorAirQualityDisplay.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/IndoorAirQualityDisplay --scenario scenario.yaml
```

## Physical ESP32 wiring

Use a classic ESP32 DevKit, a BME680 module with a 3.3 V-safe I²C interface,
and a 128×64 SSD1306 I²C OLED. Both devices share the default ESP32 I²C pins:

| Device | ESP32 connection |
|---|---|
| BME680 SDA / SCL | GPIO21 / GPIO22 |
| BME680 ADDR | GND for address `0x76` |
| SSD1306 SDA / SCL | GPIO21 / GPIO22 |
| SSD1306 VCC / GND | Per module requirements; common ground |

Confirm the BME680 module's address and logic levels, and do not expose ESP32
pins to 5 V. Physical sensor calibration, heater/gas response, display
readability, and ventilation decisions require suitable hardware validation.