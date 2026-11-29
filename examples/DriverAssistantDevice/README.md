# DriverAssistantDevice

This example targets an ESP32 DevKit with the Arduino ESP32 core. It reads GPS NMEA data and front/rear HC-SR04 distances, then displays GPS status and distances on a 16×2 I²C LCD.

## Wokwi

The circuit in `diagram.json` uses two HC-SR04 parts, an LCD, and a custom GPS chip. The chip sends sample NMEA sentences over UART2 at 9600 baud, so the sketch uses exactly the same GPS code in Wokwi and on physical hardware. Its simulated fix and speed are static.

From the repository root, compile the normal sketch and the custom GPS chip:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/DriverAssistantDevice/build/wokwi examples/DriverAssistantDevice/DriverAssistantDevice.ino
wokwi-cli chip compile examples/DriverAssistantDevice/chips/gps.chip.c -o examples/DriverAssistantDevice/chips/gps.chip.wasm
```

Then start Wokwi from the example directory with `wokwi-cli .` (or open that directory in the Wokwi IDE). Adjust each HC-SR04 distance in the simulator to test the display.

## Physical ESP32 wiring

Use a classic ESP32 DevKit; the I²C display uses the board's default SDA/SCL pins (GPIO21/GPIO22).

| Device | ESP32 connection |
|---|---|
| GPS UART | GPS TX → ESP32 RX2/GPIO16 (required); GPS RX ← ESP32 TX2/GPIO17 (optional), 9600 baud |
| Front HC-SR04 TRIG / ECHO | GPIO23 / GPIO34 |
| Rear HC-SR04 TRIG / ECHO | GPIO18 / GPIO19 |
| Both HC-SR04 VCC / GND | 5V / common GND |
| LCD SDA / SCL | GPIO21 / GPIO22; address `0x27` |

HC-SR04 ECHO outputs are 5V and must not connect directly to ESP32 GPIOs. Use a divider on each ECHO line (for example, 1 kΩ from ECHO to the ESP32 input and 2 kΩ from that input to GND) to reduce the logic level to about 3.3V. GPIO34 is input-only, which is suitable for the front ECHO signal. Power the GPS module according to its breakout-board specification and ensure its UART output is 3.3V-compatible. Join all device grounds. If the LCD backpack is powered at 5V, ensure its I²C pull-ups do not put 5V on ESP32 pins; use a 3.3V-compatible backpack or a bidirectional I²C level shifter.

Compile/upload the unmodified sketch for physical hardware. The custom GPS chip is only part of the Wokwi circuit; connect a real GPS module to UART2 as listed above.