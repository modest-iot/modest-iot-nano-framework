# ClimateDataUploader

The example obtains a bearer token from an API and posts climate telemetry. Both requests use HTTPS through a TLS socket owned and configured by `WiFiConnectivityDriver` with a trusted CA certificate. The HTTPS gateway requires the driver's TLS capability handle and fails closed without it. The authentication endpoint is expected to return a JSON object with a `token` string.

## Local configuration

Copy `secrets.h.example` to `secrets.h` in this directory. Set the Wi-Fi credentials, a CA certificate trusted by both API hosts, and the actual HTTPS endpoint URLs. The local `secrets.h` is ignored by Git. Startup refuses blank credentials, missing CA material, or endpoints that do not begin with `https://`.

The token, raw authentication response, and buffered telemetry payloads are never printed. Tokens are checked for allowed bearer-token characters before being put in the Authorization header, and the gateway's response buffer is cleared after token parsing. Protect the device and firmware artifacts: the Wi-Fi credentials and CA material are compiled into firmware, while the active bearer token must remain in device memory to authenticate requests.

Do not point this example at a plaintext HTTP endpoint or disable certificate validation. Use API tokens with the narrowest permissions and lifetime supported by your service, and rotate any credentials that were previously committed if they were real.
