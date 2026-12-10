# MqttTlsDevice

This example samples a BME280 and publishes temperature, humidity, and pressure telemetry through `MqttGatewayClient` over a CA-validated TLS socket owned by `WiFiConnectivityDriver`. The firmware has no insecure-TLS fallback. Its MQTT connection uses a client identifier only; the gateway does not support MQTT username/password client authentication.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** shared I²C startup, `PthSensor` BME280 compensation and data events, `TelemetryPackage` serialization, asynchronous `Device` sampling/network dispatch, `MqttGatewayClient`, certificate-validated TLS, and retryable delivery dispositions.

**Applying these patterns:** configure a private test topic per device/run, verify broker certificates against a trusted CA, and propagate send outcomes so transient transport failures remain eligible for framework retry. Decide separately how production brokers authenticate clients and authorize topics; this example cannot demonstrate those policies. Delivery can be duplicated after an ambiguous acknowledgment, so consumers should be idempotent where that matters.

## Broker-backed Wokwi scenario

The scenario controls the shared BME280 model's raw pressure input, waits for two sensor samples and successful publish diagnostics, and then the companion runner verifies the actual TLS MQTT messages. It checks the three telemetry fields, stable reference temperature/humidity, and a changed pressure value. This validates the configured software path with synthetic data; it does not validate production broker availability or physical BME280 behavior.

### Test broker and local configuration

Use a temporary, internet-reachable TLS MQTT broker that you control, isolated from production and shared public test brokers. Configure it for anonymous test-only access because this gateway does not implement MQTT client credentials. Restrict its lifetime and exposure, and publish only synthetic, non-sensitive telemetry. The broker certificate must be valid for its hostname and chain to the CA placed in local configuration.

1. Copy `secrets.h.example` to `secrets.h` in this directory. The local file is ignored by Git; do not commit it.
2. Set `WIFI_SSID` to `Wokwi-GUEST` and leave `WIFI_PASSWORD` empty for the public Wokwi gateway. For a physical device, use your own network instead.
3. Configure `MQTT_BROKER_HOST`, `MQTT_BROKER_PORT`, and `MQTT_BROKER_CA_CERTIFICATE` for the isolated TLS broker. Do not weaken certificate verification to make a connection succeed.
4. Choose a fresh random run ID for each test. Set `MQTT_PUBLISH_TOPIC` to a topic such as `modest-iot/test/mqtt-tls/run-abc12345` and include that same ID in `MQTT_CLIENT_IDENTIFIER`. The companion harness rejects topics outside this test namespace and run IDs shorter than eight characters.
5. The CA certificate and Wi-Fi settings are compiled into the firmware. Protect the local header and generated firmware, and never use production credentials or data in this test.

The CA is public trust material, not a password. Obtain it from a trusted source and confirm that it validates the broker's certificate and hostname. The broker itself must be configured for TLS on the selected port and must not expose unrelated topics or services.

### Build and run

Install the ESP32 Arduino core, `arduino-cli`, Wokwi CLI, and the Mosquitto client utilities (`mosquitto_sub`). From the repository root, build the firmware configured by `wokwi.toml`:

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path examples/MqttTlsDevice/build/wokwi examples/MqttTlsDevice/MqttTlsDevice.ino
```

Then run the synchronized subscriber/scenario harness:

```sh
python3 examples/MqttTlsDevice/run_wokwi_scenario.py
```

The sketch makes a bounded initial Wi-Fi connection attempt and starts SNTP before asynchronous publishing, so normal certificate validity checks have a current system clock. If Wi-Fi is not immediately available, local sampling still starts and the network worker continues its retry path; TLS remains CA-validated. The harness reads the ignored local `secrets.h`, writes the CA temporarily under the ignored build directory for `mosquitto_sub`, and waits for the broker's subscription acknowledgment before starting Wokwi. It runs `scenario.yaml`, collects published JSON, checks the telemetry fields and pressure variation, and removes the temporary CA file. `WOKWI_CLI_TOKEN` must be available to the process running the harness; do not place it in source control or print it in logs. The test broker and Wokwi public gateway must be reachable for this integration check; unavailable infrastructure is a blocked test, not a firmware pass.

## Physical ESP32 wiring

For a classic ESP32 DevKit/WROOM board, connect BME280 `SDA` to GPIO21, `SCL` to GPIO22, `VCC` to 3.3 V, and `GND` to ground. Use a BME280 module compatible with 3.3 V logic and verify its address strap; this example configures the default address. Keep the ESP32 and sensor grounds common. Check the specific board and module pinouts before powering the circuit.

Configure a physical Wi-Fi network and a broker intended for that device. A deployed broker should use appropriate client authentication and per-device topic authorization; this example lacks both. Validate real sensor accuracy, wiring, electrical safety, TLS trust updates, reconnect behavior, and actuator-free application policy on the actual target before deployment.

## Scope and limitations

The Wokwi scenario and subscriber verify firmware sampling, telemetry serialization, certificate-validated TLS connection, actual test-broker publication, and controlled pressure variation. The test broker is anonymous and temporary; it does not establish MQTT client authentication, authorization, production availability, exactly-once delivery, physical sensor calibration, wiring safety, or hardware qualification. No physical ESP32 or BME280 is tested by this scenario.
