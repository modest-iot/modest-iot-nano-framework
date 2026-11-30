# OtaUpdateDevice

This example starts the ArduinoOTA listener only after Wi-Fi credentials and a unique, device-specific OTA password are configured.

## Local configuration and limitations

Copy `secrets.h.example` to `secrets.h` in this directory, then set the Wi-Fi credentials and an unpredictable OTA password of at least 16 characters. The local `secrets.h` is ignored by Git, and the sketch refuses to start OTA if the password is missing or too short. Do not reuse the example password on multiple devices.

ArduinoOTA password protection is not signed-image verification and does not provide transport confidentiality, anti-rollback, or post-update health checks. Keep OTA on a trusted, isolated network; do not expose it to untrusted networks. For production firmware updates, use platform support for secure boot, signed images, rollback, and a health-confirmation policy. Passwords are compiled into firmware and are not protected from someone with physical or firmware-image access.
