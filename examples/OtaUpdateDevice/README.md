# OtaUpdateDevice

This example accepts only RSA-PSS/SHA-256 signed ArduinoOTA firmware images. It enables the ESP32 Arduino Update library's signature verification with `build_opt.h`; the listener refuses to start unless a public-key verifier and a unique, device-specific OTA password are configured.

## Signing key setup

Use the ESP32 Arduino core's `tools/bin_signing.py` (Python `cryptography` package required). Set `ESP32_ARDUINO_CORE` to your installed core directory; the path below uses version `4.0.0` as an example. Keep the private key outside the repository and protected; anyone who obtains it can create firmware accepted by devices using the corresponding public key.

```sh
ESP32_ARDUINO_CORE="$HOME/Library/Arduino15/packages/esp32/hardware/esp32/4.0.0"
mkdir -p ~/ota-signing
python3 "$ESP32_ARDUINO_CORE/tools/bin_signing.py" --generate-key rsa-2048 --out ~/ota-signing/private_key.pem
python3 "$ESP32_ARDUINO_CORE/tools/bin_signing.py" --extract-pubkey ~/ota-signing/private_key.pem --out examples/OtaUpdateDevice/public_key.pem
```

The second command also generates `examples/OtaUpdateDevice/public_key.h`, which the sketch embeds. The public key is not secret and can be committed after review; never commit or distribute `private_key.pem`. Copy `secrets.h.example` to `secrets.h` in this directory and configure Wi-Fi credentials and a unique, unpredictable OTA password of at least 16 characters. The local `secrets.h` is Git-ignored.

## Build, provision, and update

Compile and flash the initial firmware over USB so the device receives its verifier key. For each later update, sign the compiled application binary and upload the signed output with the ESP32 core's `espota.py`:

```sh
ESP32_ARDUINO_CORE="$HOME/Library/Arduino15/packages/esp32/hardware/esp32/4.0.0"
arduino-cli compile --fqbn esp32:esp32:esp32 --library . --build-path build/ota-device examples/OtaUpdateDevice/OtaUpdateDevice.ino
python3 "$ESP32_ARDUINO_CORE/tools/bin_signing.py" --bin build/ota-device/OtaUpdateDevice.ino.bin --key ~/ota-signing/private_key.pem --out build/ota-device/OtaUpdateDevice.ino.bin.signed --hash sha256
python3 "$ESP32_ARDUINO_CORE/tools/bin_signing.py" --verify build/ota-device/OtaUpdateDevice.ino.bin.signed --pubkey examples/OtaUpdateDevice/public_key.pem --hash sha256
python3 "$ESP32_ARDUINO_CORE/tools/espota.py" -i 192.168.1.50 -a 'replace-with-configured-OTA-password' -f build/ota-device/OtaUpdateDevice.ino.bin.signed
```

The final command uses the password configured in `secrets.h`. Do not use the normal IDE network-upload action for subsequent updates because it sends the unsigned build artifact. The device rejects unsigned images and signatures that do not match its embedded public key. The example uses an RSA-2048 key; key rotation requires first installing firmware that trusts the replacement key.

## Runtime health and security limits

The example checks startup readiness and asks ESP-IDF to confirm a new image only after Wi-Fi connects, the DHT22 produces a valid initial reading, and signed OTA initialization succeeds. If startup fails while the running image is pending verification, it requests rollback and reboot. This requires application rollback enabled in the ESP-IDF bootloader configuration and an OTA partition table with `otadata` and at least two OTA app slots; application code alone cannot add rollback to an already-flashed bootloader. The DHT22 check is only an example-level health signal; production firmware should include all application-specific health checks before confirmation.

Signature verification authenticates OTA images but does not encrypt ArduinoOTA traffic or enable hardware Secure Boot, flash encryption, or anti-rollback. Physical access can still be used to replace firmware and its embedded verification key unless Secure Boot is provisioned. Keep OTA on a trusted, isolated network; for production, protect the signing key, plan a key-rotation/recovery policy, consider Secure Boot V2 and anti-rollback, and use a confidential transport such as a VPN or authenticated HTTPS updater. ESP32 eFuse provisioning can be irreversible; validate manufacturing and recovery before enabling it. The OTA password and public key are compiled into firmware.
