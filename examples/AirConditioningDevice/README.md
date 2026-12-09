# AirConditioningDevice

This example targets an ESP32 DevKit with the Arduino ESP32 core. It reads a DHT22, displays measurements on a 16×2 I²C LCD, adjusts the target with two buttons, and moves a servo when a valid temperature reading is available.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Device` schedules sensor reads and routes DHT22 and button events to the application handler. The handler updates an I²C display and issues checked servo commands only after valid temperature data is available.

**Applying these patterns:** Replace the DHT22 and buttons with the inputs used by your device, then keep threshold decisions and actuator updates in event handling rather than a continuously polling `loop()`. Add suitable hysteresis, fault handling, and equipment-specific interlocks before controlling real climate equipment.

## Wokwi

The circuit in `diagram.json` uses Wokwi's DHT22, LCD, pushbutton, and servo parts. Change the DHT22 values in the simulator to exercise updates; press `U` or `D` (or click the buttons) to change the target.

Run the automated scenario from this directory after compiling the firmware. It asserts the initial and updated LCD text, DHT22 readings above and below the target, the corresponding servo PWM endpoint commands, and the target-up button:

```sh
wokwi-cli . --scenario scenario.yaml
```

The LCD assertions confirm successful I²C writes of the expected text, not visual legibility. The servo assertions confirm the ESP32 PWM driver accepted the requested angle; they do not prove physical movement.

From the repository root, compile the simulator firmware:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/AirConditioningDevice/build/wokwi examples/AirConditioningDevice/AirConditioningDevice.ino
```

Then start Wokwi from the example directory with `wokwi-cli .` (or open that directory in the Wokwi IDE).

## Physical ESP32 wiring

Use the following pins on a classic ESP32 DevKit; the I²C display uses the board's default SDA/SCL pins (GPIO21/GPIO22).

| Device | ESP32 connection |
|---|---|
| DHT22 DATA | GPIO27 |
| DHT22 VCC / GND | 3.3V / GND |
| Target-up button | GPIO25 to GND |
| Target-down button | GPIO26 to GND |
| LCD SDA / SCL | GPIO21 / GPIO22; address `0x27` |
| Servo signal | GPIO13 |

For a bare DHT22, add a 4.7–10 kΩ pull-up from DATA to 3.3V; many breakout boards include one. The buttons use the ESP32's internal pull-ups. Power the servo from a separate regulated 5V supply sized for its stall current, and join that supply's ground to ESP32 ground. Do not power the servo from the ESP32 3.3V pin. If the LCD backpack is powered at 5V, ensure its I²C pull-ups do not put 5V on ESP32 pins; use a 3.3V-compatible backpack or a bidirectional I²C level shifter.

The servo only demonstrates vent position; it is not an HVAC-rated control. Use an appropriately isolated actuator and safety interlocks for real climate equipment. GPIO25/26 are used for buttons, avoiding boot-strapping GPIO12.