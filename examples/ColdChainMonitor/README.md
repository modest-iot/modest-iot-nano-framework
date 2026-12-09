# ColdChainMonitor

This example monitors a refrigerated cargo bay using a door switch, PIR motion sensor, HX711 load cell, DHT22, cooler relay, buzzer, and status LED. Its event aggregator demonstrates conditional empty-bay energy saving, active cargo handling, and an unauthorized-access alarm.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `EventAggregator` combines sensor events and cargo conditions over time before the `Device` applies cooler and alarm actions. It shows how multiple sensor types can feed a single application policy instead of making each sensor control an actuator independently.

**Applying these patterns:** Model your equipment’s operational states and the sensor conditions that should cause transitions, then use an aggregator or rules to coordinate them. Calibrate each sensor against the real installation and define safe output behavior for faults; the Wokwi load calibration is simulator-specific.

## Wokwi

The circuit in `diagram.json` uses Wokwi's 50 kg HX711, PIR, relay, buzzer, and LED parts, plus a custom `DoorWindowSensor` chip because Wokwi does not provide a dedicated reed-contact sensor part. The chip exposes a `Door open` control (`0` = closed, `1` = open) and drives GPIO32 LOW or HIGH accordingly; the scenario uses this control to test both transitions. This models the framework sensor's digital logic, not the physical reed contact itself. The sketch calibration maps the simulator's 0–21,000 raw range to 0–50,000 g, so a `load` control value of 19.3 kg should report 19,300 g. The PIR output is connected directly to GPIO18. Wokwi's PIR is triggered interactively and is not exposed as an automation-scenario control, so motion-dependent behavior must be tested by triggering the PIR manually in the simulator. The DHT22 part is included, but the scenario does not validate temperature readings.

Compile the ESP32 firmware from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/ColdChainMonitor/build/wokwi examples/ColdChainMonitor/ColdChainMonitor.ino
wokwi-cli chip compile examples/ColdChainMonitor/chips/door-window-sensor.chip.c -o examples/ColdChainMonitor/chips/door-window-sensor.chip.wasm
```

Then run the automation scenario from this directory:

```sh
wokwi-cli . --scenario scenario.yaml
```

The scenario verifies that loaded cargo suppresses energy saving and that an empty bay switches the cooler relay off. It does not automate PIR-triggered loading activity or unauthorized-access alarms; trigger the PIR manually to exercise those paths. The automated checks cover simulated logic and pin states, not relay-contact operation, audible output, compressor behavior, or physical safety.

## Physical ESP32 wiring

Use a classic ESP32 DevKit. Join all grounds. The physical reed contact and 10 kΩ pull-down must make GPIO32 read LOW while the door is closed and HIGH while it is open. The Wokwi custom chip provides the same LOW-closed/HIGH-open logic output directly. The motion sensor output is active high. The load-cell raw range depends on the physical load cell and HX711 module; calibrate the `LOAD_CELL_MIN_RAW_VALUE`/`LOAD_CELL_MAX_RAW_VALUE` endpoints against known weights before using real hardware. The Wokwi values are not a physical calibration.

| Device | ESP32 connection |
|---|---|
| Door/window reed contact | Configure GPIO32 LOW when closed and HIGH when open; 10 kΩ pull-down to GND |
| PIR OUT / VCC / GND | GPIO18 / sensor-rated supply / GND |
| HX711 DT / SCK | GPIO4 / GPIO15 |
| HX711 VCC / GND | 5 V / GND |
| DHT22 DATA / VCC / GND | GPIO27 / 3.3 V / GND |
| Cooler relay input | GPIO25 |
| Buzzer signal | GPIO26 |
| Status LED | GPIO2 through a current-limiting resistor |

For a bare DHT22, add a 4.7–10 kΩ DATA pull-up to 3.3 V if the sensor board does not include one. Use a properly rated and isolated relay/driver for real refrigeration equipment; do not connect mains or a compressor to the simulator circuit or directly to the ESP32.
