# Security Policy

## Supported Versions

| Version | Supported          |
|---------|------------------|
| 1.3.0   | :white_check_mark: |
| < 1.3.0 | :x:               |

## Reporting a Vulnerability

We take the security of the Modest IoT Nano Framework seriously. If you discover a security vulnerability, please report it responsibly so we can address it before affected devices are compromised.

### How to Report

1. **Use GitHub's private vulnerability reporting** at [Report a vulnerability](https://github.com/modest-iot/modest-iot-nano-framework/security/advisories/new). Do not open a public issue, discussion, or pull request for an unpatched vulnerability. If private reporting is unavailable, contact the maintainers through a private contact channel listed on the repository profile; maintainers should enable GitHub private vulnerability reporting for this repository.

2. **Include the following information** in your report:
   - A clear description of the vulnerability
   - Steps to reproduce the issue
   - The affected version(s) of the framework
   - The ESP32 board model and Arduino core version used
   - Any potential impact on deployed devices
   - Suggested fixes if you have them

### What to Expect

This project is maintained by a single developer. Response times may vary, but we commit to the following:

- **Acknowledgment**: We will acknowledge receipt of your report as soon as possible, typically within **1 week**.
- **Assessment**: We will assess the report and determine the severity within **2 weeks**.
- **Resolution**: We will work on a fix and aim to release a patch in the next scheduled release. Critical vulnerabilities may trigger an out-of-band patch release.
- **Disclosure**: We will coordinate with you on public disclosure timing. The vulnerability will be disclosed after a fix is available and users have had reasonable time to update.

### Security Scope

The following areas are considered in scope for security reporting:

- **OTA update handling** (`OtaUpdateHandler`) — authentication, integrity, and update process
- **TLS/SSL connectivity** — certificate validation, secure socket creation
- **MQTT/HTTP gateway clients** — authentication headers, token handling
- **BLE connectivity** — pairing, encryption, and data transmission
- **ConfigurationStore** — persistent storage of sensitive data (credentials, tokens)
- **Memory safety** — buffer overflows, use-after-free, or other memory corruption issues

### Security Exclusions

The following are out of scope for security reporting:

- **Denial of service** on the Arduino IDE or Library Manager
- **Social engineering** attacks
- **Physical access** to the ESP32 device
- **Third-party library vulnerabilities** (report these to the respective library maintainers)

### Security Best Practices

When using the Modest IoT Nano Framework in production, follow these security best practices:

- **Use OTA password protection**: Configure a unique password of at least `OtaUpdateHandler::MINIMUM_PASSWORD_LENGTH_IN_BYTES` bytes before `OtaUpdateHandler::begin()`; the handler refuses to start with a shorter value. ArduinoOTA password protection does not provide signed-image verification, transport confidentiality, or rollback/health guarantees, so restrict OTA to a trusted network and use a platform with secure boot and signed updates for production.
- **Enable TLS/SSL**: Configure certificate validation with `WiFiConnectivityDriver::configureSecureSocket()` and pass its `SecureNetworkSocket` handle to `HttpGatewayClient` for HTTPS. HTTPS requests without the driver-issued TLS handle are rejected; do not use `configureInsecureSocket()` in production.
- **Protect HTTP credentials**: `HttpGatewayClient` rejects Authorization headers unless the request uses HTTPS with certificate validation. Do not send tokens or passwords over plain HTTP.
- **Secure credentials at rest**: `ConfigurationStore` provides persistence and namespace separation, not encryption. Do not treat NVS namespace separation as secret protection; configure and verify the target's supported NVS/flash encryption and secure-boot protections before persisting credentials.
- **Restrict plaintext MQTT examples**: `HomeSecurityDevice`, `RemoteLedController`, `SmartBandMqtt`, `AirQualityMonitor`, `CropMonitoringStation`, and `SmartFactoryAlarm` use unauthenticated plaintext MQTT on port 1883 as demonstrations. Run them only on isolated trusted networks; production deployments need broker authentication and validated TLS.
- **Keep example credentials local**: Copy each example's `secrets.h.example` to `secrets.h`; the latter is ignored by Git. Never commit credentials or paste them into logs, and rotate any credentials that were previously committed if they were real.
- **Keep dependencies updated**: Regularly update the MQTT library dependency to its latest version. The framework monitors dependencies automatically via Dependabot (GitHub Actions) and weekly version checks (MQTT, ESP32 core) with shields.io status badges.

## Acknowledgments

We appreciate the security research community's help in keeping the Modest IoT Nano Framework secure. If you contribute to identifying and fixing vulnerabilities, we are happy to acknowledge your contribution in the release notes (with your permission).
