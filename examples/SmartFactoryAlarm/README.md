# SmartFactoryAlarm

This example combines a digital water-leak sensor and a door/window contact. When both a leak-detected event and a door-opened event occur within 10 seconds, `EventAggregator` emits a composite event and `RulesEngine` commands the buzzer and emergency-ventilation relay.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `EventAggregator` correlates independent sensor events within a time window, then `RulesEngine` maps the composite event to multiple actuator actions. The example also configures patterns, rules, and the buzzer before starting asynchronous event processing.

**Applying these patterns:** Use event aggregation when a response depends on a combination or sequence of conditions, and keep the resulting actions in explicit rules. Choose windows and safe actuator states for the real process, and ensure local protection does not depend on broker or cloud availability.

## Wokwi simulation

The circuit uses two controllable pushbuttons as deterministic GPIO signal sources, an ESP32 DevKit V1, a buzzer, and a relay module. The door button drives GPIO26 HIGH when pressed; a 10 kΩ pull-down holds it LOW when released. The leak button connects GPIO25 to ground when pressed, matching `WaterLeakSensor`'s active-low `INPUT_PULLUP` behavior. The scenario first exercises door-only and leak-only events without activating the relay, waits beyond the aggregator's 10-second window to expire the first door event, then asserts the combined event, buzzer state, and relay GPIO output.

Compile from the repository root and run the scenario:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/SmartFactoryAlarm/build/wokwi examples/SmartFactoryAlarm/SmartFactoryAlarm.ino
wokwi-cli examples/SmartFactoryAlarm --scenario scenario.yaml
```

The serial assertions confirm that the example reached its local event and rule paths; `expect-pin` confirms the relay-control GPIO state. The buzzer-active message reflects the framework actuator state, not acoustic level or sound quality. This scenario does not validate physical sensors, wiring, electrical safety, relay contacts, ventilation equipment, or network/cloud delivery.

## Physical ESP32 wiring

Use a classic ESP32 DevKit and connect all grounds together. Configure the leak sensor so its output is LOW when a leak is detected; the framework enables the GPIO pull-up. The door signal must be LOW when closed and HIGH when open, with a 10 kΩ pull-down to ground. Select a contact/module or signal-conditioning circuit that provides this polarity; do not connect a sensor output above 3.3 V directly to an ESP32 GPIO.

| Device | ESP32 connection |
|---|---|
| Water-leak sensor output | GPIO25; LOW means leak, HIGH means dry |
| Door/window contact or module output | GPIO26; LOW means closed, HIGH means open; 10 kΩ pull-down to GND |
| Buzzer signal / ground | GPIO18 / GND |
| Ventilation relay input | GPIO19 |
| Relay-module supply and ground | Supply required by the module / common GND |

Use a properly rated relay module and an appropriate driver for the intended ventilation load. Do not connect mains equipment directly to the ESP32 or treat the Wokwi relay state as evidence of electrical or mechanical safety.
