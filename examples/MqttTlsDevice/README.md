# MqttTlsDevice

This example publishes BME280 telemetry to `test.mosquitto.org` over MQTT/TLS. `WiFiConnectivityDriver` owns the TLS socket and validates the broker certificate chain; the sketch uses the driver's generic network-socket interface and deliberately has no insecure-TLS fallback.

## Local configuration

Copy `secrets.h.example` to `secrets.h` in this directory and set the Wi-Fi SSID/password and the trusted CA certificate for the broker's current certificate chain. The local `secrets.h` is ignored by Git; do not commit it. The example fails closed and does not connect while those values are missing.

The CA certificate is public trust material, not a secret. Obtain it from a trusted source, confirm that it chains to the broker certificate, and update it when the broker changes its issuer. Do not replace certificate validation with `setInsecure()`.

Wi-Fi credentials and the CA string are embedded in the compiled firmware. Use a dedicated test network/account, protect firmware artifacts and physical access, and do not treat an ignored header as protection against firmware extraction.
