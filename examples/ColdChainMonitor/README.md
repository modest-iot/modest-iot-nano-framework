# ColdChainMonitor

This example monitors a refrigerated cargo bay using a door switch, PIR motion sensor, HX711 load cell, DHT11, cooler relay, buzzer, and status LED. Its event aggregator demonstrates conditional empty-bay energy saving, active cargo handling, and an unauthorized-access alarm.

## Wokwi

The circuit in `diagram.json` uses Wokwi's HX711, relay, buzzer, and LED parts. Automation pushbuttons stand in for the door switch and PIR output; their GPIO inputs have external pull-down resistors so the simulator and a physical normally-low signal use the same active-high behavior. The sketch retains its DHT11 configuration; the DHT22 simulator part is included for circuit visualization, but the scenario does not validate temperature readings.

Compile the ESP32 firmware from the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/ColdChainMonitor/build/wokwi examples/ColdChainMonitor/ColdChainMonitor.ino
```

Then run the automation scenario from this directory:

```sh
wokwi-cli . --scenario scenario.yaml
```

The scenario verifies that loaded cargo suppresses energy saving, an empty bay switches the cooler relay off, loading activity restores it, and unauthorized access triggers the alarm command and status LED. These checks cover simulated logic and pin states; they do not prove relay-contact operation, audible output, compressor behavior, or physical safety.

## Physical ESP32 wiring

Use a classic ESP32 DevKit. Join all grounds. The door input uses a normally-low switch that connects GPIO32 to 3.3 V when open; add a 10 kΩ pull-down. The motion sensor output is active high.

| Device | ESP32 connection |
|---|---|
| Door switch | GPIO32 to 3.3 V when open; 10 kΩ pull-down to GND |
| PIR OUT / VCC / GND | GPIO18 / sensor-rated supply / GND |
| HX711 DT / SCK | GPIO4 / GPIO15 |
| HX711 VCC / GND | 5 V / GND |
| DHT11 DATA / VCC / GND | GPIO27 / 3.3 V / GND |
| Cooler relay input | GPIO25 |
| Buzzer signal | GPIO26 |
| Status LED | GPIO2 through a current-limiting resistor |

For a bare DHT11, add a 4.7–10 kΩ DATA pull-up to 3.3 V if the sensor board does not include one. Use a properly rated and isolated relay/driver for real refrigeration equipment; do not connect mains or a compressor to the simulator circuit or directly to the ESP32.
