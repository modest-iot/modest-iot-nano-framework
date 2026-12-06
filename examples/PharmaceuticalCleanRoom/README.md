# PharmaceuticalCleanRoom

This example filters sensor measurements into explicit environmental anomalies, then chains three `EventAggregator` instances to correlate a pressure deviation with an open door, combine that pressure breach with a temperature or gas anomaly, and quarantine the batch.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** application-level sensor event filtering, source-aware event patterns, AND/OR aggregation, forwarding composite events across multiple aggregators, configurable `GasSensor` digital-input polarity, and local relay/buzzer/LED actions. The gas sensor is sampled periodically because its digital threshold output is read by `GasSensor` during a measurement request.

**Applying these patterns:** define process-specific limits from validated sensor data, turn only meaningful threshold transitions into events, and choose aggregation windows from the real response requirements. Keep a local safe response independent of cloud services. This demo uses a 2.0 hPa pressure-change threshold and an 18–25°C temperature range; these are illustrative values, not pharmaceutical clean-room specifications.

## Wokwi simulation

The scenario starts with a normal BME280 reference pressure and 22°C DHT22 reading, verifies that the HVAC relay starts enabled, exercises a temperature excursion and recovery without quarantine, drives the gas chip's active-low `DO` signal to its detection level, changes the BME280 raw pressure input, then opens the door. It asserts the Level 1, Level 2, and Level 3 composite events, quarantine output, and relay/LED GPIO states.

Compile from the repository root and run the scenario:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/PharmaceuticalCleanRoom/build/wokwi examples/PharmaceuticalCleanRoom/PharmaceuticalCleanRoom.ino
wokwi-cli examples/PharmaceuticalCleanRoom --scenario scenario.yaml
```

The shared BME280 chip exposes `pressureRaw`, a raw register control used to cause a repeatable pressure change; it is not a pressure-in-hPa model. The gas custom chip drives an active-low digital threshold signal and a fixed analog voltage; it does not simulate gas chemistry, sensor warm-up, MQ calibration, or concentration. Serial and GPIO assertions validate simulator logic and accepted local output states only—not physical sensor accuracy, relay contacts or load, audible alarm level, wiring, electrical safety, or clean-room compliance.

## Physical ESP32 wiring

Use a 3.3 V-compatible ESP32 DevKit and share ground across low-voltage components. The default I²C pins on the classic ESP32 are SDA GPIO21 and SCL GPIO22; the BME280 address must be `0x76`. Use a DHT22 with its data line pulled up to 3.3 V (typically 4.7–10 kΩ when the module does not include one). This example configures `GasSensor::DigitalInputPolarity::ActiveLow`, so LOW on the MQ-2-style digital output means its threshold is detected; select `ActiveHigh` (or omit the option) for a module with the opposite polarity. Verify the actual module’s comparator behavior rather than assuming all MQ-2 boards use the same polarity. Many MQ-2 modules require a 5 V heater supply, and their analog or digital outputs may exceed ESP32 input limits when powered at 5 V. Use suitable voltage scaling or level shifting on both outputs, keep grounds common, and follow the module datasheet for supply and warm-up requirements.

| Device signal | ESP32 connection |
|---|---|
| BME280 SDA / SCL | GPIO21 / GPIO22 |
| DHT22 data | GPIO17 |
| Gas-sensor analog output / active-low threshold output | GPIO34 / GPIO16 |
| Door contact | GPIO5 to 3.3 V when open, with a 10 kΩ pull-down |
| HVAC relay input | GPIO25 |
| Buzzer signal | GPIO26 |
| Quarantine status LED | GPIO2 through a current-limiting resistor |

The relay is commanded ON at startup and OFF after quarantine; select the initial and fault state for the actual HVAC system through a hazard analysis. Use a properly rated relay/driver and never connect a mains load directly to ESP32 GPIO. Wokwi does not establish electrical safety or that an HVAC load is safely controlled.

## Physical MQ-2 bench test

Use this only as a supervised, low-voltage integration check—not as a clean-room, fire, or life-safety test. This example samples the MQ-2 analog output in `RawMode`, but gas detection is decided from the module's digital `D0` threshold output. It does not calculate calibrated gas concentration. The sketch expects `D0` to be HIGH in clean air and LOW when the threshold is detected; module polarity and trim-pot behavior vary, so verify your exact board before connecting it.

1. **Check the module and power requirements.** Read the datasheet for the exact MQ-2 breakout, including its pinout, heater supply, current demand, comparator output type, and output voltage range. The [Winsen MQ-2 specifications](https://www.winsen-sensor.com/sensors/combustible-sensor/mq2.html) specify a 5.0 V heater and over 48 hours of preheating for standard test conditions; follow the requirements for your particular sensor and do not treat readings before adequate stabilization as calibrated.
2. **Make the signals ESP32-safe before wiring.** Power the heater/module from a suitable regulated supply, not an ESP32 GPIO or 3.3 V output, and connect supply ground to ESP32 ground. With the ESP32 signal wires disconnected, measure `A0` and `D0` against ground in their expected states. Use a properly designed divider for the analog input and an appropriate level shifter or interface for `D0` so both GPIO34 and GPIO16 remain within the specific ESP32 board's input limits. Do not assume a 5 V module output is safe, or use a divider on an open-collector output without checking the module circuit.
3. **Verify the clean-air state.** With the sensor stabilized in the conditions required by its datasheet, start the example and watch the Serial Monitor. Confirm the conditioned `D0` level is HIGH when the module is below its comparator threshold; the configured active-low input should not report a gas detection in this state. If the measured polarity differs, stop and either configure the matching `GasSensor::DigitalInputPolarity` for that module or use a correctly designed interface—do not compensate by wiring a potentially unsafe voltage directly to the ESP32.
4. **Exercise a threshold transition safely.** Only use a manufacturer-approved test procedure and suitable controlled test gas in an appropriate, ventilated setup, following the module and test-gas safety instructions. Do not use a lighter, open flame, unmetered propane/natural gas, smoke, aerosol, or solvent as an improvised stimulus. When the module's `D0` output goes LOW, the next scheduled gas sample should print `[PharmaceuticalCleanRoom] Gas threshold detected.` and report the Level 1 environmental anomaly. Return the module to its specified clean-air condition and verify `D0` returns HIGH; this sketch does not currently print a separate gas-clear message.
5. **Check escalation separately, if required.** A gas event alone must not trigger batch quarantine: the example also requires its pressure-breach/door pattern and subsequent aggregation conditions. If validating that chain, use controlled low-voltage inputs and keep the HVAC relay's load disconnected; observe only the relay module's isolated status indicator or a safe low-voltage test output. The relay is commanded ON at startup and OFF on quarantine, so do not connect operational HVAC equipment or mains while testing this example.
6. **Power down before changing wiring.** MQ-series sensor heads become hot during operation. Disconnect the supplies, allow the sensor and module to cool, and only then adjust wiring or handle the assembly.

If no approved test-gas setup is available, stop after the electrical and clean-air checks. A separate 3.3 V-safe logic-level test source with the MQ-2 `D0` disconnected can exercise the firmware's active-low input path, but that is not a test of the MQ-2 sensing element or comparator. Physical MQ-2/ESP32 testing has not been performed for this example. For ESP32 electrical limits, consult the datasheet for the exact chip/module and board; the [ESP32 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf) is a reference for the classic ESP32 family.