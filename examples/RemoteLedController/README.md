# RemoteLedController

This example receives JSON commands over MQTT, queues them through `Device::enqueueCommand()`, and applies them to an RGB LED in the sampler task. It requires a broker for normal operation; the Wokwi integration test uses a dedicated test broker and does not use production topics or credentials.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `MqttGatewayClient` subscribes to an inbound command topic, parses command identifiers and payloads, and hands commands across tasks through the bounded `Device` command queue. The device maps those commands to `RgbLed` color, brightness, and on/off operations. The example also reports a stable marker only after the broker accepts the command subscription.

**Applying these patterns:** Give each device a unique identity and narrowly scoped command topics, validate command identifiers and payload ranges for the application, and define a safe local output state for disconnects and rejected commands. This demonstration does not add authentication or encrypted MQTT transport; those must be designed before adapting the pattern to a real deployment.

## Wokwi broker-backed scenario

The scenario exercises the production command path: an external publisher sends commands to the configured MQTT topic, `MqttGatewayClient` receives them, `Device::enqueueCommand()` hands them to the sampler, and `RgbLed` updates the three PWM outputs. The publisher waits for the firmware's confirmed-subscription marker; it does not rely on a guessed startup delay or use a simulator-only command path.

### Broker and local configuration

1. Create a dedicated, temporary MQTT test broker that is reachable from both the developer machine and Wokwi's public gateway. Do not use a shared public broker or a production broker/topic. The example's MQTT connection is plaintext on port 1883 and does not configure broker authentication, so restrict the test broker's network exposure and shut it down when testing is finished. Do not send sensitive data through it.
2. Copy `secrets.h.example` to `secrets.h`. Keep this local file uncommitted; it is ignored by Git. For Wokwi, keep `WIFI_SSID` as `Wokwi-GUEST` and `WIFI_PASSWORD` empty. Set `MQTT_BROKER_ADDRESS` and `MQTT_BROKER_PORT` to the test broker and choose a unique `MQTT_TEST_RUN_IDENTIFIER` containing only letters, digits, hyphens, or underscores.
3. Keep the same run identifier for the firmware and publisher. The firmware derives unique command/telemetry topics and an MQTT client ID from it. The publisher reads the identifier and broker port from `secrets.h`; `--publisher-host` can override the address used by the local `mosquitto_pub` process.

The automated CLI scenario uses Wokwi's public gateway, so the broker must be reachable from the internet-facing simulator. A broker available only on a developer's LAN is not reachable through that gateway. Wokwi's Private Gateway can be used for a local-broker browser/VS Code demonstration, but the CLI publisher workflow below requires a broker endpoint reachable by the CLI simulation.

### Build and run

Install the ESP32 Arduino core, the framework, MQTT library 2.6.0, `wokwi-cli`, and the Mosquitto `mosquitto_pub` client. Make `WOKWI_CLI_TOKEN` available through the local process environment without placing it in source control or printing it in logs. From the repository root:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/RemoteLedController/build/wokwi examples/RemoteLedController/RemoteLedController.ino
python3 examples/RemoteLedController/run_wokwi_scenario.py
```

If the publisher host differs from `MQTT_BROKER_ADDRESS` (for example, when a local publisher reaches a broker through a different network address), pass it explicitly:

```sh
python3 examples/RemoteLedController/run_wokwi_scenario.py --publisher-host test-broker.example.invalid
```

The helper starts Wokwi with `scenario.yaml`, waits for the exact run-specific `MQTT_COMMAND_SUBSCRIPTION_READY` serial marker, and then publishes color, brightness, turn-on, and turn-off JSON commands with QoS 1. The scenario asserts stable command/output diagnostics and the corresponding full-on/off RGB GPIO states. If subscription readiness is not reported, the helper sends no commands and the run fails rather than guessing that startup succeeded.

### Physical ESP32 wiring

For a classic ESP32 DevKit/WROOM board, connect a low-current common-cathode RGB LED using a separate current-limiting resistor for each color channel:

| RGB LED connection | ESP32 connection |
|---|---|
| Red anode | GPIO25 through a resistor sized for the LED and GPIO current limits |
| Green anode | GPIO26 through a resistor sized for the LED and GPIO current limits |
| Blue anode | GPIO27 through a resistor sized for the LED and GPIO current limits |
| Common cathode | GND |

Use the LED datasheet and ESP32 electrical limits to select the resistors; the 220 Ω values in the simulator diagram are illustrative, not a physical design guarantee. Verify the LED pinout and common-cathode type before wiring. Do not drive a high-current lamp or other load directly from these GPIOs; use a properly designed driver stage and suitable power supply.

## Scope and limitations

The Wokwi scenario validates simulated MQTT subscription, inbound command parsing/handoff, and firmware output-state changes. It does not establish secure MQTT transport, authenticated access, production broker availability, physical LED brightness/color accuracy, GPIO electrical safety, or operation of a real lamp. The example uses plaintext MQTT without broker authentication and is for isolated test networks only; do not use it as-is on untrusted networks or with production control topics.
