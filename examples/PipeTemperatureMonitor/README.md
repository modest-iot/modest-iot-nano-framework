# PipeTemperatureMonitor

This example monitors a DS18B20 temperature sensor and updates a common-cathode RGB LED and passive buzzer:

- `>= 4°C`: green LED, buzzer off.
- `2°C` to `< 4°C`: yellow LED, 200 ms warning beeps every 2 seconds.
- `< 2°C`: red LED, continuous buzzer.

Sensor sampling runs in the framework's asynchronous sampler. The Arduino foreground loop only checks the buzzer's nonblocking pulse deadline every 10 ms; it does not wait for the warning pulse to finish.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** A scheduled `OneWireTemperatureSensor` read is routed as an event to a threshold-based application state machine. The example changes LED and buzzer outputs for normal, warning, and critical states, and schedules warning pulses without blocking the sensor/event path.

**Applying these patterns:** Express your device’s operating bands and recovery behavior as explicit states, and keep periodic or pulsed actions nonblocking so they do not delay sensing. Select thresholds, sampling cadence, and safe outputs from the real process requirements rather than copying these demonstration values.

## Wokwi simulation

The diagram uses `wokwi-esp32-devkit-v1`, `wokwi-ds18b20`, a common-cathode RGB LED with current-limiting resistors, and a piezo buzzer. The DS18B20 is wired to GPIO4 with a 4.7 kΩ data-line pull-up. A Wokwi logic analyzer monitors GPIO4's 1-Wire signal for simulator diagnostics; it is not part of the physical wiring. The automation scenario drives the sensor through normal, warning, critical, and recovery temperatures. It checks state/output diagnostics and RGB GPIO levels, and observes repeated warning pulse starts at the configured cadence.

From the repository root, build and run the scenario:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/PipeTemperatureMonitor/build/wokwi examples/PipeTemperatureMonitor/PipeTemperatureMonitor.ino
wokwi-cli examples/PipeTemperatureMonitor --scenario scenario.yaml
```

The scenario verifies simulated control logic and GPIO commands. It does not certify audible volume, physical LED brightness, thermal contact/calibration, wiring quality, power integrity, or a real installation. Wokwi automation is separate from the example compile workflow.

## Physical ESP32 wiring

Use a 3.3 V ESP32-WROOM development board and connect all grounds together:

| Component | ESP32 connection |
|---|---|
| DS18B20 `VCC` | `3V3` |
| DS18B20 `GND` | `GND` |
| DS18B20 `DQ` | `GPIO4`, with a `4.7 kΩ` pull-up from `DQ` to `3V3` |
| Common-cathode RGB LED `COM` | `GND` |
| RGB red channel | `GPIO25` through a current-limiting resistor (typically `220–330 Ω`) |
| RGB green channel | `GPIO26` through a current-limiting resistor (typically `220–330 Ω`) |
| RGB blue channel | `GPIO27` through a current-limiting resistor (typically `220–330 Ω`) |
| Passive piezo buzzer `+` | `GPIO15` |
| Passive piezo buzzer `-` | `GND` |

GPIO15 is an ESP32 strapping pin. Keep the attached buzzer/input from forcing it to an incompatible level during reset; use a different application pin if the selected board or buzzer circuit loads that pin. Do not drive a high-current siren directly from a GPIO; use a suitably rated transistor driver and external supply, with a common ground, for any larger load.

Before relying on freeze-protection behavior, compare the DS18B20 reading with a trusted thermometer at relevant temperatures and verify the actual sensor mounting, safe output state, and physical buzzer/LED operation on the target hardware.