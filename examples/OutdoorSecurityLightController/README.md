# OutdoorSecurityLightController

This example turns an outdoor security light on only when motion is present and the ambient light level is below the configured darkness threshold. The light is commanded off when the light-sensor input faults.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** The device combines periodic BH1750 measurements and interrupt-triggered PIR events in one state machine. It uses sensor source IDs to route fault and recovery events and commands an LED actuator to a safe off state when the light sensor fails.

**Applying these patterns:** Track each input's current and fault state separately, then recompute the desired output whenever either changes. Define safe behavior for missing or stale data and verify the actual load interface and electrical protection on hardware. The current `PassiveInfraredSensor` reports GPIO changes but does not detect a disconnected or failed PIR device.

## Wokwi simulation

The circuit uses a shared BH1750 custom chip for controllable illuminance and I²C availability, plus an example-local PIR signal chip with a `motion` control. The scenario checks bright/dark and motion/no-motion combinations, then disconnects and restores the BH1750 to exercise the controller's sensor-fault safe state and recovery. Pin assertions verify the ESP32's LED command output; they do not prove physical light output.

Build the custom chips and firmware from the repository root:

```sh
wokwi-cli chip compile examples/common/chips/bh1750/bh1750.chip.c \
  -o examples/common/chips/bh1750/bh1750.chip.wasm
wokwi-cli chip compile examples/OutdoorSecurityLightController/chips/pir-motion-sensor.chip.c \
  -o examples/OutdoorSecurityLightController/chips/pir-motion-sensor.chip.wasm
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/OutdoorSecurityLightController/build/wokwi \
  examples/OutdoorSecurityLightController/OutdoorSecurityLightController.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/OutdoorSecurityLightController --scenario scenario.yaml
```

The PIR control drives a digital level; it does not simulate infrared detection, sensing range, or hold time. The BH1750 model supplies deterministic register data and can stop responding on I²C; it is not a calibrated physical sensor model. The scenario does not test PIR disconnection detection, electrical safety, outdoor conditions, or a real lamp/driver.

## Physical ESP32 wiring

Use a classic ESP32 DevKit/WROOM board and join all grounds. The sketch uses the board-default I²C pins, GPIO4 for the PIR signal, and GPIO5 for the security-light output.

| Device | ESP32 connection |
|---|---|
| BH1750 SDA / SCL / VCC / GND | GPIO21 / GPIO22 / 3.3 V / GND; I²C address `0x23` |
| PIR OUT / VCC / GND | GPIO4 / module-rated supply / common GND |
| Security-light driver input | GPIO5 through a suitable driver; share ground as required |

Use a PIR module whose output is compatible with the ESP32's 3.3 V GPIO; level-shift if required by the specific module. Ensure I²C pull-ups are connected to 3.3 V, and use a series resistor for a test LED. Do not connect a mains or high-current lamp directly to GPIO5: use a properly rated isolated driver and verify its fail-safe behavior on the target hardware.
