# RfidAccessController

This example scans MFRC522 cards over SPI, compares each UID with the configured example credential, and drives access feedback. An authorized tag commands a servo to the demo's unlocked angle; removing the tag commands it back to the locked angle. An unauthorized tag leaves the lock commanded to its locked angle.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `Device` schedules polling of the SPI-based `RfidSensor` and routes tag-detected/tag-removed events to application logic. The application uses `Led`, `Buzzer`, and checked `ServoMotor` commands to connect an authorization decision with local feedback and a lock-state output.

**Applying these patterns:** Keep credential decisions local so access behavior does not depend on network availability, and replace the example UID list with a credential-management design appropriate to your threat model. Add door-position monitoring, a bounded unlock interval, tamper handling, and a reviewed fail-safe/fail-secure policy before designing a real access-control product. A UID-only allowlist is illustrative and is not secure authentication.

## Wokwi simulation

The circuit uses Wokwi's native MFRC522 board, ESP32 DevKit V1, servo, and buzzer. The Blue Card (preset `0`) is configured with the example UID `DE:AD:BE:EF`; the Green Card (preset `1`) is unauthorized. In the interactive simulator, choose a card and set it present/removed in the MFRC522 control panel. The servo is a visual deadbolt stand-in: it turns to 90° for an accepted tag and returns to 0° after the tag is removed.

Compile from the repository root, then run the automation scenario from this directory:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/RfidAccessController/build/wokwi examples/RfidAccessController/RfidAccessController.ino
cd examples/RfidAccessController
wokwi-cli . --scenario scenario.yaml
```

The scenario asserts the authorized/denied Serial decisions, the accepted servo target angles, and the access LED GPIO. These are simulator-level software/output checks; they do not prove physical servo travel, the position of a door bolt, or that a door can be opened or secured.

## Physical ESP32 wiring

Use an ESP32 DevKit with the MFRC522 powered from 3.3 V. The reader's `SDA` pin is SPI chip-select, not I²C SDA.

| Device signal | ESP32 connection |
|---|---|
| MFRC522 `SDA` / chip select | GPIO5 |
| MFRC522 `SCK` / `MOSI` / `MISO` | GPIO18 / GPIO23 / GPIO19 |
| MFRC522 `RST` | GPIO22 |
| MFRC522 `3.3V` / `GND` | 3.3 V / common ground |
| Access LED | GPIO2 onboard LED, or external LED with a series current-limiting resistor |
| Buzzer signal | GPIO4 |
| Demo servo signal | GPIO13 |

Power a physical hobby servo from a separate regulated supply with adequate stall-current capacity, and connect its ground to ESP32 ground. Do not power it from the ESP32 3.3 V rail. The Wokwi circuit uses `VIN` for the servo's 5 V pin; that connection is not a recommendation to draw a physical servo's load from the board's USB/VIN rail.

The servo in this example is not an electric strike, certified lock, or safe mechanical deadbolt. The sketch relocks on tag removal; it does not enforce a time limit, sense door position, verify passage, or guarantee a state after power loss or actuator failure. Do not connect this demonstration to a real room, safety-critical egress, or a mains-powered lock. Real access control requires a suitably rated driver/lock, protected power, emergency egress and fire-code review, door-state feedback, and a documented hazard/security assessment. RFID UIDs can be copied and must not be treated as strong authentication. No physical access-control installation has been tested.
