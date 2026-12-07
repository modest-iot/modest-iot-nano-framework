# ClimateDataUploader

This example samples a DHT22 and sends climate telemetry to an HTTPS REST API. It acquires a Bearer token from an authentication endpoint, validates the API certificate through a TLS socket owned by `WiFiConnectivityDriver`, and retains retryable uploads in LittleFS. The authentication response must contain a JSON `token` string.

## Local configuration

Copy `secrets.h.example` to `secrets.h` in this directory. Set the Wi-Fi SSID (the password may be empty for an open network such as Wokwi-GUEST), a CA certificate trusted by the API host, and the actual HTTPS endpoint URLs. The local `secrets.h` is ignored by Git. Startup refuses a blank SSID, missing CA material, or endpoints that do not begin with `https://`.

The token, raw authentication response, and buffered telemetry payloads are never printed. Tokens are checked for allowed bearer-token characters before being put in the Authorization header, and the gateway's response buffer is cleared after token parsing. Protect the device and firmware artifacts: the Wi-Fi credentials and CA material are compiled into firmware, while the active bearer token must remain in device memory to authenticate requests.

Do not point this example at a plaintext HTTP endpoint or disable certificate validation. Use API tokens with the narrowest permissions and lifetime supported by your service, and rotate any credentials that were previously committed if they were real.

## Delivery and timeout behavior

`HttpGatewayClient` owns a bounded copy of the validated Authorization header; the source token buffer may be cleared or reused after configuration. Empty, oversized, or control-character-containing values are rejected, and authorization headers are never sent over plaintext HTTP.

HTTP connect and response-operation timeouts default to 5 seconds each and can be changed with `setOperationTimeouts(connectMs, responseMs)`. These bound the HTTP client's socket waits, but DNS and SDK scheduling are not guaranteed hard real-time. MQTT gateways have a finite 5-second protocol/stream timeout by default as well; TCP connect behavior remains dependent on the underlying client implementation.

Telemetry send results are classified as delivered, retryable, or permanent. Transient ClimateDataUploader failures are persisted before the in-memory packet is released; replay acknowledges only confirmed 2xx responses, retains retryable failures, and explicitly discards permanent client rejections other than `408`, `425`, and `429`. Capacity eviction or an ambiguous remote acknowledgment can still cause loss or duplicates; this is not exactly-once delivery.

## Framework capabilities and adaptation ideas

**Capabilities illustrated:** `DhtSensor` measurement events, a custom `TelemetryPackage` schema, `HttpGatewayClient` with certificate-validated TLS and an owned authorization header, `Device` network dispatch, and `TelemetryBuffer` claim/send/acknowledge replay.

**Applying these patterns:** Keep endpoint trust anchors and service URLs in device-specific configuration, define which HTTP statuses are retryable, and acknowledge persistent records only after confirmed delivery. Treat replay as at-least-once: a lost remote acknowledgment may lead to duplicates, so production APIs should accept an idempotency key such as the telemetry sequence number. Calibrate the DHT22 and decide whether your application can tolerate its sampling interval before adapting this demonstration.

## Wokwi controlled-API scenario

The scenario drives two DHT22 samples through the regular HTTPS path. The companion `test_api.py` fixture returns a random test-only Bearer token, validates the submitted climate fields, responds with one retryable `503`, then accepts subsequent valid requests with `201`. `test_api.py --verify` checks token acquisition, both expected sensor values, the failure, and an accepted upload without printing tokens or telemetry values; the Wokwi serial assertions separately confirm buffered replay acknowledgment.

The Wokwi CLI uses its public gateway, which cannot reach a service bound only to your computer. Expose the local fixture through a temporary HTTPS tunnel or use an isolated test API already reachable from the public gateway. The Wokwi public gateway is a shared service; use only the synthetic values and short-lived test token from this fixture. Do not send personal, production, or otherwise sensitive telemetry.

### Configure and run

1. Copy `secrets.h.example` to `secrets.h`. This file is ignored by Git. Keep `WIFI_SSID` as `Wokwi-GUEST` and `WIFI_PASSWORD` empty for the simulator.
2. Start the fixture from the repository root:

   ```sh
   python3 examples/ClimateDataUploader/test_api.py
   ```

   It listens on `127.0.0.1:8080`, serves `/auth/token`, `/telemetry`, `/health`, and a summary-only `/__test/status` endpoint. It never logs request bodies or authorization values.
3. In a separate terminal, expose the local port using a temporary HTTPS tunnel, for example:

   ```sh
   cloudflared tunnel --url http://127.0.0.1:8080
   ```

   Use the generated HTTPS hostname in `AUTHENTICATION_ENDPOINT_URL` (`/auth/token`) and `TELEMETRY_ENDPOINT_URL` (`/telemetry`) in local `secrets.h`. Configure `API_CA_CERTIFICATE` with a PEM trust anchor that validates the tunnel hostname. Keep certificate validation enabled; do not use an insecure TLS socket or paste the tunnel's leaf certificate as a CA. The fixture's first valid telemetry request intentionally receives `503`; subsequent valid requests receive `201`.
4. Compile with the default ESP32 partition table, which includes the filesystem partition required by `TelemetryBuffer`:

   ```sh
   arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-property build.partitions=default --build-path examples/ClimateDataUploader/build/wokwi examples/ClimateDataUploader/ClimateDataUploader.ino
   ```

   The Wokwi configuration uses the merged image so the simulator boots with the matching partition table. Run the automation scenario:

   ```sh
   wokwi-cli examples/ClimateDataUploader --scenario scenario.yaml --timeout 90000
   ```

5. While the fixture is still running, verify its request summary:

   ```sh
   python3 examples/ClimateDataUploader/test_api.py --verify
   ```

Restart the fixture before each independent scenario run; its in-memory token and request counters reset at process startup.

The scenario expects the authenticated service to start, a simulated upload to be retained after the fixture's `503`, the buffered record to be acknowledged after replay, and the changed DHT22 sample to be accepted. If the endpoint or CA is unavailable, the scenario should fail rather than skip TLS validation or report success.

For browser/VS Code demonstrations, Wokwi's Private Gateway can reach local services at `host.wokwi.internal`; the local API still needs HTTPS and a certificate whose SAN matches that hostname. The CLI automation uses the public gateway and requires a publicly reachable HTTPS test endpoint/tunnel.

## Physical ESP32 wiring

For a classic ESP32 DevKit/WROOM board, connect a DHT22 data line to GPIO4, power the sensor from 3.3 V, and connect ground to ground. Add a data pull-up resistor (typically 4.7–10 kΩ from DATA to 3.3 V) if the sensor module does not include one. Check the specific module's pinout and voltage requirements before powering it. Keep the ESP32 and sensor ground common.

Configure the physical Wi-Fi network, HTTPS endpoint URLs, and trusted CA in the ignored local `secrets.h`. Use a service and credentials intended for the device; never reuse the Wokwi fixture token or tunnel for deployment. Validate the real sensor's accuracy, TLS trust chain, network timeout behavior, LittleFS partition sizing, and power-loss recovery on the target hardware before relying on them.

## Scope and limitations

The scenario validates simulated DHT22 event handling, token parsing, Bearer authorization, telemetry JSON field processing, retryable failure retention, and replay acknowledgment. The fixture is a test service, not a production API. Wokwi does not validate physical sensor calibration, wiring, electrical safety, production service availability, durable flash behavior under power loss, or exactly-once delivery. Telemetry replay is at-least-once where remote acknowledgment may be ambiguous.