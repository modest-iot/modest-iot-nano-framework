# Native ESP-IDF workspace

This directory is the isolated workspace for the experimental native ESP-IDF implementation. The supported product remains the Arduino-ESP32 library; files here do not imply native support or hardware qualification.

Keep native runtime code and its tests and examples here. Do not move or rename the existing Arduino `src/`, `examples/`, or package metadata as part of this work. Share a contract with Arduino only after its platform independence and dependency behavior are demonstrated.

The current layout is:

```text
platform/idf/
├── main/                   # Minimal ESP-IDF application entry point
├── include/modest_iot/     # Native public API
├── src/                    # ESP-IDF runtime and hardware bindings
├── examples/               # Focused native application examples
└── tests/                  # Native unit and integration tests
```

`CMakeLists.txt` defines a standalone ESP-IDF application. The `main` component is only a no-op entry point to validate configuration and linking; it does not implement native runtime behavior. The project does not select a target or board profile. Classic ESP32 is a candidate, not an approved or hardware-qualified board. The ESP-IDF version, C++ baseline, and registry packaging path remain open decisions; do not add a component manifest or publish support claims until they are validated. Keep the first implementation limited to the approved vertical slice; expand the feature set only as it is implemented and tested.
