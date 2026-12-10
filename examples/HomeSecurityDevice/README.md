# HomeSecurityDevice

This example monitors door/window, motion, and water-leak inputs. It plays a configured local buzzer tone for door-open, motion-detected, and water-leak events; critical door and leak alerts use the framework's high-priority telemetry queue, while routine state changes use the standard queue. Local monitoring starts even when Wi-Fi credentials are not configured.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Device`-based asynchronous sensor event routing, `CHANGE`-edge interrupt registration, checked local actuator state, high-priority versus routine telemetry queues, and typed telemetry serialization.

**Applying these patterns:** Keep local protection independent of cloud services, configure actuators before starting asynchronous workers, and choose queue priorities based on the consequence and freshness requirements of each message. Adapt the sensor polarity and debounce strategy to the actual modules and installation rather than copying the simulator wiring blindly.

## Wokwi simulation

The circuit uses an ESP32 DevKit V1, two controllable pushbuttons, the shared controllable PIR signal chip, and a buzzer. The door input is GPIO26 and is pulled LOW when closed; pressing the door control drives it HIGH. The water-leak input is GPIO4 with the framework's pull-up; pressing its control connects it to ground and indicates a leak. The PIR control drives GPIO18. The scenario asserts startup without Wi-Fi credentials, each input's event path, a door-open/leak overlap, buzzer command acceptance, and the door/leak GPIO levels; MQTT delivery is not required.

Compile from the repository root and run the scenario:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/HomeSecurityDevice/build/wokwi examples/HomeSecurityDevice/HomeSecurityDevice.ino
wokwi-cli examples/HomeSecurityDevice --scenario scenario.yaml
```

The serial buzzer message confirms that the framework accepted the tone command, not that a physical buzzer is audible. GPIO and custom-chip assertions validate simulated signal and event behavior only; this scenario does not validate real sensor performance, wiring, electrical safety, security effectiveness, or MQTT/cloud delivery.

## Physical ESP32 wiring

Use a classic ESP32 DevKit and connect signal grounds to the board ground. Confirm the selected door, leak, and PIR modules provide ESP32-safe logic levels; ESP32 GPIOs are not 5 V tolerant. The door input needs a 10 kΩ pull-down so an open contact reads LOW and a closed contact can be driven HIGH. The leak input is configured with an internal pull-up and expects LOW for leak-detected and HIGH for dry. Do not rely on these example polarity assumptions without checking the actual module.

| Device | ESP32 connection |
|---|---|
| Water-leak sensor output | GPIO4; LOW means leak detected, HIGH means dry |
| Door/window contact or conditioned output | GPIO26; LOW means closed, HIGH means open; 10 kΩ pull-down to GND |
| PIR module output | GPIO18; use a 3.3 V-compatible output |
| Buzzer signal / ground | GPIO25 / GND; use a suitable driver if the buzzer exceeds GPIO limits |
| Sensor and module grounds | Common ground with ESP32 |

Wi-Fi credentials are optional and belong in the ignored local `secrets.h`; without them, only local monitoring and alarms run. When configured, the example uses unauthenticated plaintext MQTT on port 1883 and is intended only for an isolated, trusted demonstration network. This example is not a certified intrusion, fire, or water-damage protection system; use appropriately rated and independently validated devices for safety or security needs.