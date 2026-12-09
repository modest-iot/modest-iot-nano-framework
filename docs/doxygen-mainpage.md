# Modest IoT Nano Framework (C++ Edition)

This API reference documents the public abstractions and built-in components in
`Modest-IoT-Nano-Framework` (v2.1.0 release candidate).

> **Release scope**: v2.1.0 continues the software-readiness scope. Host tests, example builds, and selected simulator scenarios do not establish physical-device qualification; hardware validation remains deferred.

> **Note**: The repository and directory names use hyphens (`Modest-IoT-Nano-Framework`) as a file system convention. The display name is "Modest IoT Nano Framework" (with spaces).

## Architecture Overview

The framework follows an event-driven, CQRS-inspired model adapted for resource-constrained
ESP32 microcontrollers:

- **Sensors** emit `Event` objects through `EventHandler`.
- **Actuators** consume `Command` objects through `CommandHandler`.
- `Device` orchestrates asynchronous sampling, scheduling, and telemetry dispatch
  across two FreeRTOS tasks (sampler and network).
- `TelemetryPackage` provides a serialization contract for transport clients.
- `SamplingScheduler` manages per-slot countdown-based scheduling with tickless sleep support.
- Successful-read-reporting sensors expose validity, freshness age, and read-fault state; recovery notifications are independent of change-filtered data events.
- `ModestLog` provides zero-overhead compile-time logging with tag and level filtering.
- `EventAggregator` forwards raw events once and emits composites only when a new matching event contributes; `RulesEngine` maps matches to actuator commands and can observe checked outcomes.
- Existing `void` command handlers remain compatible; checked execution reports driver-confirmed success/failure or `Unknown` when the implementation cannot confirm acceptance.
- `ChangeFilter<T>` suppresses insignificant per-sensor telemetry changes without dynamic allocation.
- `AiMicroModelController` and `EmlearnController` provide optional on-device inference; `ImuSensor` supports MPU6050 vibration sensing.

## Main API Entry Point

For sketch-level use, include:

```cpp
#include <ModestIoT.h>
```

This umbrella header currently imports 55 framework headers covering core engine contracts,
connectivity adapters, gateway clients, and built-in hardware components. The API includes
18 concrete sensor implementations and 7 concrete actuator implementations; abstract base
classes are excluded from these component counts.

## Module Navigation

- @ref core_module — Device, Sensor, Actuator, Event, Command, scheduling, rules, filtering, inference, persistence, power, OTA, and time services
- @ref hardware_io_module — Shared `I2cBus` contract and Arduino-ESP32 `ArduinoI2cBus` backend
- @ref sensors_module — 18 concrete sensor implementations (environmental, security, biometric, etc.)
- @ref actuators_module — 7 concrete actuator implementations (LED, display, servo, buzzer, etc.)
- @ref connectivity_module — Wi-Fi and BLE transport drivers
- @ref gateway_module — MQTT, HTTP, and BLE NUS telemetry gateways

The architecture diagram is `docs/class-diagram.puml`. It depicts the v2.1.0 release candidate API and relationships.

## Key Features

- **Asynchronous engine**: Two FreeRTOS tasks isolate hardware I/O from network operations.
- **Per-slot scheduler**: Each sensor declares its own sampling period; tickless sleep supports low-power operation, but power savings are not measured here.
- **Interrupt-driven sensors**: GPIO triggers are marshaled to the sampler task for safe execution.
- **Cross-task commands**: `Device::enqueueCommand()` enables cloud-to-device control via MQTT subscribe.
- **Fault detection**: Configurable consecutive-failure threshold per sensor instance.
- **Diagnostics**: `Device::collectDiagnostics()` reports 18 stack, heap, queue, send, and timing metrics, including missed/coalesced ticks and the highest observed synchronous sampler-work duration. This observation is not a hard execution bound.
- **Automation and filtering**: Time-windowed event aggregation, fixed-capacity rules, and per-slot deadband-based telemetry suppression.
- **On-device sensing and inference**: MPU6050 accelerometer/gyroscope statistics with an optional emlearn-backed inference adapter.
- **Host testing**: Platform-independent core compiles natively for unit testing (54 registered CTest cases); `tests/run_all.sh` and `tests/run_coverage.sh` both enumerate all 54 suites, including `I2cBus`.

## Behavioral Validation

Compilation and host tests are complemented by selective Wokwi automation scenarios for `AirConditioningDevice`, `DriverAssistantDevice`, `ColdChainMonitor`, `SmartGreenhouseDevice`, `WeatherStation`, `PipeTemperatureMonitor`, `VibrationMonitor`, `WaterFlowMonitor`, `SmartScaleDevice`, and `IndoorAirQualityDisplay`. These scenarios exercise selected, controllable integration paths and keep the sketches' runtime logic the same for simulation and physical hardware. Some paths require manual interaction or are not modeled; scenario results are simulator evidence only and do not certify wiring, electrical safety, calibration, load-cell accuracy or mounting, physical display readability, actuator movement, vibration fidelity, BME680 gas response, real flow accuracy, or network-service behavior. See each example's `README.md` and `scenario.yaml` for coverage and run instructions.

This list is the **v2.0.0 release-validation baseline**. The [examples and learning guide](examples-guide.md) describes the current checkout's expanded inventory of 27 scenario files across 26 examples and maps capabilities to example projects. Service-backed scenarios still depend on their isolated test fixtures.

## Documentation Conventions

- Header files are the source of truth for API contracts and extension points.
- `@brief`, `@param`, and `@return` are used for stable public behavior.
- `@runs_on` tags document the FreeRTOS task context for each method.
- Internal constants are documented only when they affect integration behavior.

## User and Release Guides

- [Quick start](quick-start.md) — run the `StatusIndicator` example in Wokwi or on an ESP32.
- [Examples and learning guide](examples-guide.md) — find examples by framework capability, prerequisites, and current simulation coverage.
- [Troubleshooting](troubleshooting.md) — diagnose common setup, connectivity, and runtime issues.
- [Migration guide](migration.md) — review the `v1.3.0` to `v2.0.0` and `v2.0.0` to `v2.1.0` API and setup changes.
- [Dependencies](dependencies.md) — review external libraries, platform packages, and dependency-update policy.
- [Release process](release.md) — follow the validation and documentation checklist for a release.

## Generating The Docs

Run from the repository root:

```sh
doxygen docs/Doxyfile
```

Generated output is written to `docs/build/html/index.html`.
