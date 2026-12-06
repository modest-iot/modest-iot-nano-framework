# PerimeterMonitor

This example monitors four perimeter zones. Each `PassiveInfraredSensor` emits motion-start and motion-stop events, the `Device` routes events by their GPIO source ID, and the matching zone LED is updated while the LCD shows all four current states.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** Four instances of one interrupt-driven sensor class share an event handler while retaining independent `sourceId` values. The example registers CHANGE-edge triggers before starting the asynchronous engine, updates only the matching actuator, and checks whether each LCD I²C write completed.

**Applying these patterns:** Use source IDs to route events from repeated sensors to per-zone state or actuators; keep an explicit state per input so simultaneous events do not overwrite each other. Choose non-strapping, output-capable pins for LEDs or driver inputs on the target board, validate sensor output voltage compatibility, and decide how to handle stale/disconnected PIR modules—the current PIR driver cannot detect disconnection.

## Wokwi simulation

The DevKit V1 circuit uses four independently controlled instances of the shared `pir-motion-sensor` custom chip. The automation scenario turns each zone on and off and overlaps active zones, asserting the event's zone, the LCD status-write diagnostic, and each ESP32 LED GPIO. These assertions validate digital-level routing and accepted I²C writes; they do not prove infrared detection, display legibility, physical LED behavior, or electrical safety.

Build the shared chip and firmware from the repository root:

```sh
wokwi-cli chip compile examples/common/chips/pir-motion-sensor/pir-motion-sensor.chip.c \
  -o examples/common/chips/pir-motion-sensor/pir-motion-sensor.chip.wasm
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-path examples/PerimeterMonitor/build/wokwi \
  examples/PerimeterMonitor/PerimeterMonitor.ino
```

Run the scenario from the repository root:

```sh
wokwi-cli examples/PerimeterMonitor --scenario scenario.yaml
```

The custom chip drives only a HIGH/LOW output from its control. It does not model PIR optics, range, warm-up, hold time, retrigger behavior, or wiring faults. Scenario assertions are simulator evidence only.

## Physical ESP32 wiring

Use a classic ESP32 DevKit/WROOM board with compatible 3.3 V logic, and connect all grounds together. The sketch uses GPIO4, GPIO18, GPIO26, and GPIO32 for the North, East, South, and West PIR outputs; GPIO25, GPIO19, GPIO27, and GPIO33 drive the corresponding LEDs. I²C uses the board-default GPIO21 (SDA) and GPIO22 (SCL), with LCD address `0x27`.

| Device | ESP32 connection |
|---|---|
| North PIR OUT | GPIO4 |
| East PIR OUT | GPIO18 |
| South PIR OUT | GPIO26 |
| West PIR OUT | GPIO32 |
| PIR module VCC/GND | Module-rated supply / common GND |
| North/East/South/West LED driver inputs | GPIO25 / GPIO19 / GPIO27 / GPIO33 |
| Each indicator LED | GPIO driver output through a suitable series resistor |
| I²C LCD SDA / SCL / VCC / GND | GPIO21 / GPIO22 / rated supply / common GND |

Check each PIR module's signal level and power requirements; level-shift outputs if the module can exceed ESP32 GPIO limits. Use a current-limiting resistor for each test LED, or a suitably rated driver for a larger indicator. Do not connect a mains or high-current load directly to an ESP32 pin. The North indicator uses GPIO25 rather than the former GPIO5 strapping pin. No physical ESP32, PIR, or display test has been performed.
