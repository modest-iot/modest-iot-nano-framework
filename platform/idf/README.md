# Native ESP-IDF workspace

This directory is the isolated workspace for the experimental native ESP-IDF implementation. The supported product remains the Arduino-ESP32 library; files here do not imply native support or hardware qualification.

Keep native runtime code and its tests and examples here. Do not move or rename the existing Arduino `src/`, `examples/`, or package metadata as part of this work. Share a contract with Arduino only after its platform independence and dependency behavior are demonstrated.

The current layout is:

```text
platform/idf/
├── main/                   # Minimal ESP-IDF application entry point
├── include/modest-iot/     # Native public API
├── src/                    # ESP-IDF runtime and hardware bindings
├── examples/               # Focused native application examples
└── tests/                  # Native unit and integration tests
```

Use the established naming by context: refer to the product as **Modest IoT Nano Framework** in prose, expose the umbrella as `<ModestIoT.h>`, use `modest-iot/` for native public-header paths, use `ModestIoT` as the C++ namespace, use lower camelCase for C++ variables (for example, `gpioPin`), prefix Kconfig options with `MODEST_IOT_`, and spell out units in identifiers (for example, `EVENT_INTERVAL_IN_MILLISECONDS`). The `modest_iot_idf` CMake project name is an internal build identifier, not the public package or API name.

`CMakeLists.txt` defines a standalone ESP-IDF application. The initial native runtime uses the platform-independent `Event` and `Command` value types from the Arduino package, while its FreeRTOS `Device` and GPIO `Led` implementations remain isolated here. A periodic FreeRTOS task emits an event, calls `Device::on(Event)`, and applies the returned LED command; `Device::stop()` waits for the task to finish before driving the LED low and resetting the GPIO. Derived devices must call `stop()` before tearing down state used by `on()`.

The example defaults to GPIO 2 and a one-second interval. Configure `MODEST_IOT_LED_GPIO` in `idf.py menuconfig` for the selected board, and verify that pin is available and safe before connecting hardware. `sdkconfig.defaults` selects a 4 MB SPI flash size for the connected ESP32-WROOM module; update it for boards with a different flash capacity. This workspace has not selected or qualified a board profile; the current local ESP-IDF configuration targeting classic ESP32 is only a build target. The ESP-IDF version, C++ baseline, and registry packaging path remain open decisions. This vertical slice does not establish hardware support; expand features and claims only after implementation and testing.
