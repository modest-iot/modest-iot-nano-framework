# Native ESP-IDF workspace

This directory is the isolated workspace for the experimental native ESP-IDF implementation. The supported product remains the Arduino-ESP32 library; files here do not imply native support or hardware qualification.

Keep native runtime code and its tests and examples here. Do not move or rename the existing Arduino `src/`, `examples/`, or package metadata as part of this work. Share a contract with Arduino only after its platform independence and dependency behavior are demonstrated.

The current layout is:

```text
platform/idf/
├── components/
│   └── modest_iot/         # Self-contained ESP-IDF component
│       ├── include/        # Public API and Event/Command value types
│       └── src/            # ESP-IDF runtime and hardware bindings
├── main/                   # Consumer application using modest_iot
├── examples/               # Focused native application examples
└── tests/                  # Native unit and integration tests
```

Use the established naming by context: refer to the product as **Modest IoT Nano Framework** in prose, expose the umbrella as `<ModestIoT.h>`, use `modest-iot/` for native public-header paths, use `ModestIoT` as the C++ namespace, use lower camelCase for C++ variables (for example, `gpioPin`), prefix Kconfig options with `MODEST_IOT_`, and spell out units in identifiers (for example, `EVENT_INTERVAL_IN_MILLISECONDS`). The `modest_iot_idf` CMake project name is an internal build identifier, not the public package or API name.

`CMakeLists.txt` defines an ESP-IDF application whose `main` component consumes the local `modest_iot` component through its declared dependency and public `<ModestIoT.h>` header. The component owns its `Event` and `Command` value-type headers so its build does not reach into the Arduino package's `src/` directory; their definitions currently mirror the Arduino types. A periodic FreeRTOS task emits an event, calls `Device::on(Event)`, and applies the returned LED command; `Device::stop()` waits for the task to finish before driving the LED low and resetting the GPIO. Derived devices must call `stop()` before tearing down state used by `on()`.

Run the host-side native runtime lifecycle and error-path tests with `bash platform/idf/tests/native-runtime.sh`. The suite compiles the actual component sources against test-only FreeRTOS and GPIO fakes, covering startup validation and rollback, LED command/GPIO errors, periodic event delivery, task-creation failure, runtime error propagation, restart, and synchronized shutdown; it requires a C++17 compiler but no ESP-IDF environment or board.

The application build is a local clean-consumer proof: the sample compiles only against the ESP-IDF component and its declared ESP-IDF dependencies, without Arduino source paths. `tests/package-consumer.sh` additionally packs the component with `compote`, extracts that archive, and builds an isolated consumer against the extracted package using a local Component Manager dependency. Run it after activating the ESP-IDF environment with `bash platform/idf/tests/package-consumer.sh`. This validates the package contents and local package consumption, but not publishing to or downloading from the ESP Component Registry.

### Registry publication prerequisite

Before publishing, confirm that the intended registry has approved and provisioned the `modest-iot` namespace and that the publishing account is authorized to upload components there. Namespace approval and permissions are registry-specific: approval on staging does not authorize publication on production. Do not publish until approval and upload access have been verified for the target registry; local packaging and consumer tests do not satisfy this release prerequisite.

### Native API and versioning policy

The native ESP-IDF component is experimental at version `0.1.0`. Its public API is the interface exposed by the component's public headers, including `<ModestIoT.h>`; before `1.0.0`, neither source/API compatibility nor behavior compatibility is guaranteed. Applications should pin the component version they have tested and review release notes when upgrading.

The native component follows Semantic Versioning independently of the Arduino library version. Before `1.0.0`, increment the patch number for fixes that do not intentionally change the public API, and increment the minor number for additive API changes or incompatible API changes; treat any `0.x` release as potentially incompatible with earlier `0.x` releases. Starting at `1.0.0`, use patch releases for backward-compatible fixes, minor releases for backward-compatible additions, and major releases for incompatible public API or behavior changes. Do not reuse a version that has been published. Keep the component manifest version and the package-consumer test's requested version synchronized for each release.

### Recorded hardware smoke-test configuration

| Item | Tested value |
| --- | --- |
| ESP-IDF | v5.3.2 |
| ESP-IDF target | `esp32` (classic ESP32) |
| Smoke-test date / firmware revision | Not recorded |
| Serial port used | `/dev/cu.usbserial-0001` (machine-specific) |
| Module marking (user-reported) / detected chip | ESP32-WROOM-32 / ESP32-D0WD-V3 |
| ESP32 silicon manufacturer | Espressif Systems |
| Factory MAC OUI (first three octets) | `F0:24:F9` (Espressif-registered; identifies MAC address allocation, not carrier-board manufacturer) |
| SPI flash | Boya/BoHong (JEDEC manufacturer ID `0x68`); 4 MB detected / 4 MB configured (`sdkconfig.defaults`) |
| LED GPIO / event interval | GPIO 2 / 1,000 ms |
| Result | Serial logs showed GPIO 2 configured and periodic events at roughly one-second intervals; user visually confirmed the onboard LED blinked steadily |
| Development-board marking (user-reported); manufacturer and revision | “ESP32 DEVKIT V1”; manufacturer and revision not recorded |
| Board schematic | Not recorded; board identity/revision unavailable for source verification |
| Board pinout and onboard LED wiring/polarity | Not recorded or verified |

This records one successful smoke test, not a selected or qualified board profile. The reported “ESP32 DEVKIT V1” marking does not establish the manufacturer or exact revision, nor confirm the carrier board’s LED wiring or GPIO safety. Before reusing this setting, identify the exact board and revision, check its authoritative schematic and pinout for GPIO 2 and the onboard LED (including polarity), and verify its flash capacity. Configure `MODEST_IOT_LED_GPIO` in `idf.py menuconfig` for that board and change the 4 MB `sdkconfig.defaults` setting when its flash capacity differs. Do not connect hardware or assume GPIO 2 is safe based only on this smoke test.

To repeat the test after activating the matching ESP-IDF environment, build and flash the firmware, substituting the serial port for the board under test:

```sh
idf.py -C platform/idf set-target esp32
idf.py -C platform/idf build
idf.py -C platform/idf -p SERIAL_PORT flash monitor
```

Accept the smoke test only when the boot log reports the expected flash size, the application logs periodic events at roughly one-second intervals, and the board’s documented onboard LED visibly blinks. Record the board model/revision, selected GPIO, flash size, ESP-IDF version, serial observations, and visual result; until the board identity and pinout are recorded, this remains a module-level smoke-test record rather than a reusable hardware profile. The package manifest currently constrains ESP-IDF to `>=5.3,<5.4`; registry namespace approval remains a separate release prerequisite. Expand features and support claims only after implementation and testing.
