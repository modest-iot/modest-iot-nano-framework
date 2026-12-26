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

The example defaults to GPIO 2 and a one-second interval. Configure `MODEST_IOT_LED_GPIO` in `idf.py menuconfig` for the selected board, and verify that pin is available and safe before connecting hardware. `sdkconfig.defaults` selects a 4 MB SPI flash size for the connected ESP32-WROOM module; update it for boards with a different flash capacity. A local hardware smoke test using ESP-IDF v5.3.2 on an ESP32-WROOM (ESP32-D0WD-V3) confirmed the onboard LED blinked steadily at roughly one-second intervals on GPIO 2. This is a single-board smoke test, not a selected or qualified board profile or a claim of broader hardware support; the current local ESP-IDF configuration targeting classic ESP32 remains only a build target. The package manifest currently constrains ESP-IDF to `>=5.3,<5.4`; public versioning and registry namespace decisions remain open. Expand features and support claims only after implementation and testing.
