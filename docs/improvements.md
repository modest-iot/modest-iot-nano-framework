# Modest IoT Improvements

Comparison tables and future work for the Modest IoT Nano Framework.

> **Disclaimer**: This roadmap reflects current priorities and may change based on community feedback and technical discoveries.
>
> **Internal planning**: A full internal planning document with detailed prioritization, cost/impact analysis, interdependency graphs, and implementation paths is maintained separately for framework maintainers.
>
> **v2.1.0 release preparation** (updated 2026-12-09): This roadmap describes the software-readiness scope; tier completion does not mean all platform-readiness or deployment gates are closed. Physical-board validation is deferred to a later hardware-enabled release.

## Document Map

| Information | Document |
|-------------|----------|
| Quick start guide | [quick-start.md](quick-start.md) |
| Troubleshooting guide | [troubleshooting.md](troubleshooting.md) |
| Migration guide | [migration.md](migration.md) |
| Quick start & components | [README.md](../README.md) |
| Version history | `CHANGELOG.md` — v2.1.0 release preparation and future unreleased entries |
| Architecture decisions | [adrs.md](adrs.md) |
| User stories | [user-stories.md](user-stories.md) |
| Class diagram | [class-diagram.puml](class-diagram.puml) |
| Completed work items through W49 | [evolution.md](evolution.md) |
| Doxygen API reference | [doxygen-mainpage.md](doxygen-mainpage.md) |

## Status Overview

| Work area | Status |
|-----------|--------|
| Tiers 0–5 and pre-release work (scoped items) | **Complete for the recorded scope** |
| v1.3.0 release features (W29, W43, W47 and listed release items) | **Released; historical baseline** |
| v2.0.0 software-readiness scope | **Released; historical baseline** |
| v2.1.0 software-readiness scope | **Prepared for release; physical qualification deferred** |
| Hardware & Platform Readiness | **Split scope** — core Arduino software and selected simulator validation are implemented and host/build tested. The `RemoteLedController` startup rollback, diagnostics race/metadata isolation, and `I2cBus` test-runner gap are closed. A host signing-tool round trip passed and rejected a tampered image; application-specific command/safe-output policies, deployed OTA/trust evidence, and physical-board qualification remain open, with physical checks deferred to a later hardware-enabled release. |
| Other planned improvements below | **Open unless explicitly marked implemented or released** |

## v1.3.0 Release Summary

- **BLE compatibility**: `BleHal` supports ESP32 Arduino core 3.x and 4.x while preserving the `BleConnectivityDriver` NUS interface.
- **W29 automation**: `RulesEngine` maps composite events to fixed-capacity actuator actions.
- **W43 change-only telemetry**: `ChangeFilter<T>` applies per-sensor deadbands without dynamic allocation.
- **W47 on-device ML**: `AiMicroModelController` and the optional `EmlearnController` provide local inference.
- **MPU6050 sensing**: `ImuSensor` supplies calibrated inertial readings and windowed statistics for the `VibrationMonitor` example.

## v2.0.0 Release Scope

- **Framework reliability**: shared I²C/peripheral lifecycle, sensor validity and event delivery, checked actuator outcomes, diagnostics, and network readiness/delivery policies.
- **Security and OTA**: certificate-validated HTTPS, owned authorization data, protected example credentials, signed-image verification requirements, and explicit OTA deployment limits.
- **Validation evidence**: 54 host suites, the configured ESP32/ESP32-S3 build matrix, and ten selective Wokwi scenarios. These do not establish physical wiring, electrical safety, calibration, or hardware behavior.
- **Deferred qualification**: physical ESP32 validation, deployed OTA/rollback evidence, and application-specific command authorization remain open; see [release guidance](release.md).

## v2.1.0 Release Preparation

- **Reliability and example updates**: Includes the post-v2.0.0 fixes and examples recorded under `[2.1.0]` in the changelog, including expanded simulator coverage, safer lifecycle/queue behavior, and sensor/gateway corrections.
- **Validation evidence**: Local host test run passed all 54 suites; the current filtered coverage run measured 89.2% line and 85.6% function coverage. Three reference sketches were rebuilt for current flash/global-data figures in `docs/benchmarks.md`.
- **Open gates**: All observed release-branch workflows passed at remote commit `f3fc5e8` (Host Unit Tests including Ubuntu, macOS, and Code Coverage; Lint; and Compile Examples). `develop` remains at `086d171`, where Host Unit Tests failed while Lint and Compile Examples passed. The local branch is at `5ec5135`, six documentation-only commits ahead of the remote release branch; these commits have not been pushed or covered by hosted CI. Doxygen 1.18.0 generated the current local documentation successfully without warnings or errors. GitHub's latest published release remains v2.0.0. Selected service-backed Wokwi runs depend on isolated fixtures, and public API/extension compatibility needs final SemVer review.
- **Qualification boundary**: Physical ESP32 testing remains deferred; no wiring, electrical safety, calibration, physical actuator, power, or deployed OTA claim is made.

## Planned Improvements

Improvements are grouped by theme. Target versions indicate when each improvement is expected, not a commitment.

### Hardware & Platform Readiness

Improve reliability on physical ESP32 devices while preparing incrementally for a native ESP-IDF component without destabilizing the existing Arduino library. The current software-release scope covers runtime and peripheral lifecycles, bounded I²C failure handling, sensor and actuator behavior, networking and OTA safety, preserved CI support, host tests, Arduino builds, and selected Wokwi scenarios. Physical-only qualification is deferred to a later hardware-enabled release; it remains necessary before claiming hardware readiness or recommending hardware-dependent deployment. Internal implementation gates and acceptance criteria are maintained in `.junie/plans/hardware-platform-readiness.md`.

The shared I²C backend and injected peripheral migration, runtime lifecycle/ISR work, sensor/event/actuator/sampler diagnostics, and network-reliability changes are implemented in the current checkout and recorded under `[Unreleased]` in `CHANGELOG.md`. Network work includes startup/readiness reporting, instance-safe MQTT callback routing and command-rejection reporting, delivery outcomes and retry/overflow policies, bounded operations, owned HTTP authorization data, and an application pending-work policy before sleep. The `RemoteLedController` startup rollback and diagnostics race/metadata isolation fixes are complete; diagnostics counters and metadata are race-safe, although a combined `DiagnosticsSnapshot` is not transactionally consistent. Application-specific command authorization, stale-command handling, and safe-output choices remain product-level decisions. A host signing-tool round trip for a compiled OTA image passed and rejected a tampered image; device upload, deployed trust, and bootloader rollback remain unverified. Recorded validation includes 54/54 CTest cases, 54/54 `tests/run_all.sh` suites, 54/54 coverage runners, and the configured ESP32/ESP32-S3 × Arduino-ESP32 3.3.13/4.0.0 build matrix. Both shell runners include `I2cBus`; the latest complete filtered coverage report measures 90.9% line and 84.1% function coverage. Ten Wokwi scenarios exercise representative behavior in `AirConditioningDevice`, `DriverAssistantDevice`, `ColdChainMonitor`, `SmartGreenhouseDevice`, `WeatherStation`, `PipeTemperatureMonitor`, `VibrationMonitor`, `WaterFlowMonitor`, `SmartScaleDevice`, and `IndoorAirQualityDisplay`; the original six were previously recorded as passing, and the four added sequentially pass their selected inference/actuator, pulse-counting, four-channel aggregation, or BME680 sensor/display assertions. The BME680 custom chip validates register and field handling with synthetic ADC values, not real gas response or IAQ accuracy. ColdChainMonitor's PIR-triggered paths still require manual interaction. These are host, build, and simulator results only. Physical electrical, stuck-line, sensor-recovery, calibration, actuator/load, power-loss, and OTA recovery checks remain deferred to a later hardware-enabled release.

**Current changelog status**: The implementation summary immediately above records its original development status; its reference to `[Unreleased]` is historical. That work is included in the v2.0.0 changelog entry.

### Physical Validation (Deferred to a Later Release)

The current release scope does not claim physical-device qualification. When supported boards and test equipment are available, a later hardware-enabled release must record board-specific evidence for electrical conditions and wiring, calibrated ADC/battery readings, I²C failure and recovery, real sensor/display behavior, actuator response and safe states under representative loads, power/sleep/reset behavior, and sustained operation. Until then, these checks remain open and Wokwi or host results must not be presented as substitutes.

### Sensor, Event, Actuator, and Sampler Readiness (W49)

**✓ Implemented in v2.0.0.** Read-capable sensors expose validity, freshness age, and latched read-fault state while preserving cached readings on failures; fault/recovery notifications are delivered independently of data-event suppression. `EventAggregator` forwards each raw event once and emits a composite only when a newly received event contributes to the match. The additive checked-command path preserves existing `void` handlers, reports `Unknown` when a handler cannot verify acceptance, and exposes rule-action results; `ServoMotor` separates requested targets from LEDC-accepted output and does not claim measured physical movement. Sampler diagnostics now report measured synchronous work duration and coalesced missed ticks without introducing a hard real-time guarantee.

**v2.0.0 release-baseline validation**: All 54 host coverage runners passed; the 2026-11-30 filtered report measured 90.9% line and 84.1% function. The configured Arduino example-build workflows passed for ESP32 and ESP32-S3 on cores 3.3.13 and 4.0.0. This historical evidence does not replace the current v2.1.0 release-preparation results above. No physical sensor recovery, PWM response, load-safe-state, or electrical validation is claimed.

### ArduinoJson Removal (W46) ✓

**✓ Implemented**: ArduinoJson eliminated via `TelemetryWriter` abstraction and native `snprintf`-based JSON serialization. The flash reduction was historically estimated at ~30–40 KB; treat that as an estimate rather than a measured saving across targets. Serialization avoids ArduinoJson's per-serialization allocation, and MQTT (>=2.6.0) is the framework's only required external library dependency. W46 is complete and is not an active prerequisite for the uncommitted candidates below.

### On-Device ML Inference (W47) ✓ Implemented

**✓ Implemented**: `AiMicroModelController` abstract base class defining the ML inference interface with `predict()`, `regress()`, `isModelLoaded()`, and `lastResult()` methods. `EmlearnController` wraps emlearn's C API (`eml_trees_predict`, `eml_net_predict`) behind the uniform interface with forward-declared emlearn types and float-to-int16_t quantization. Supports tree-based models (RandomForest, DecisionTree), neural networks, and emlearn-generated inline C code via `loadGeneratedModel()`. 28 host tests. Demonstrated in VibrationMonitor example.

**Released**: v1.3.0

### MPU6050 IMU Sensor

**✓ Implemented**: `ImuSensor` for MPU6050 6-axis inertial measurement unit (accelerometer + gyroscope). I²C communication with factory calibration data, compensation formulas, and cached readings. Circular sample buffer (configurable up to 32 samples, default 10) with automatic per-axis windowed RMS and peak-to-peak statistics. Follows the polling sensor event pattern (`DATA_READ_EVENT`) with change detection suppression. Demonstrated in VibrationMonitor example with EmlearnController for anomaly detection.

**Released**: v1.3.0

### Event Aggregation & Rules Engine (W29, W31; v1.3.0 baseline)

- **Event Aggregator** (W31) ✓ Implemented: `EventAggregator` component for composite event pattern matching with time-windowed detection. Implements `EventHandler` to intercept sensor events. Fixed-size circular buffer (32 captured events) and pattern array (4 patterns) — zero heap allocation. Supports AND/OR logic, source-aware and conditional matching, dynamic pattern management, and nested aggregation. The raw pass-through and contribution-gated matching behavior is included in v2.0.0 as a W49 refinement.
- **Rules Engine** (W29) ✓ Implemented: `RulesEngine` maps composite events to fixed-capacity actuator commands. The additive checked-result observer and `Unknown` outcome for legacy handlers without verifiable results are included in v2.0.0 as W49 refinements. `ServoMotor` driver-accepted PWM reporting likewise does not confirm physical movement.

**Base components released**: v1.3.0. W49 refinements are included in the v2.0.0 changelog section.

### Multi-Device Coordination (W30)

Uncommitted candidate: consider only for a concrete multi-device use case requiring coordinated state or actions beyond message transport. Define device identity/discovery, state ownership, conflict resolution, authorization, stale-message handling, partition/outage behavior, and any clock-accuracy requirements. MQTT can already carry inter-device messages; W30 does not imply peer clock synchronization. ESP-NOW (W36) is an optional transport only if a use case selects it.

**Target**: Future; no release target committed.

### Additional Network Transports (W35–W36)

- **CoAP (W35)**: Uncommitted candidate; consider only when a defined constrained-network workload justifies it against existing transports. Specify UDP usage, security, delivery/acknowledgment and retry semantics, payload/resource bounds, and validate the claimed benefit against a measured alternative.
- **ESP-NOW (W36)**: Uncommitted candidate for a defined device-to-device use case. Specify peer identity/provisioning, channel coexistence, encryption/key management, payload limits, acknowledgment/retry and offline behavior, and resource bounds. It is independent of BLE and is optional—not a prerequisite—for W30.

**Target**: Future; no release target committed.

### Telemetry Enhancements (W32–W34, W41–W43)

- **High-Priority Lane** (W32) ✓ Implemented: Separate bounded queue (4 slots) for critical alerts. Network task checks high-priority queue first (non-blocking), ensuring alerts bypass routine telemetry. Envelope includes `"priority": "high"` for edge-side routing.
- **Schema Registry** (W33) ✓ Implemented: Per-package schema versioning. Each TelemetryPackage subclass declares its own schema version; `setVersionMetadata()` falls back to global `Device::setTelemetrySchemaVersion()` only when the per-package version is not set.
- **MQTT QoS** (W34) ✓ Implemented: Configurable QoS (0/1/2) for publish and subscribe, retained message support for last-known-good telemetry. Backward-compatible defaults (QoS 0, non-retained).
- **Remote Diagnostics** (W41) ✓ Implemented: On-demand diagnostics via MQTT command (commandId = 300). Device responds with `DiagnosticsTelemetryPackage` containing 18 current diagnostics metrics. Framework-internal command handled by `handleInternalCommand()` before developer's `handle()`.
- **Statistical Aggregation** (W42): Uncommitted candidate only if an application needs compact summaries instead of raw samples. Define tumbling or rolling windows and time- or sample-based boundaries, per-sensor state, invalid/missing/empty-sample handling, emit/reset behavior, rollover and numeric limits, fixed memory/CPU bounds, and telemetry schema before implementation. No release target or dependency is committed; W42 is optional to W47, and `TelemetryWriter` is not a feature prerequisite.
- **Change-Only Mode** (W43) ✓ Implemented: `ChangeFilter<T>` template class for per-slot deadband-based telemetry suppression. Configurable deadband threshold per sensor slot (0–7), with first-reading passthrough, NaN/Inf protection, and zero heap allocation. Integrated into `Device` via two new `appendSensorToScheduler()` overloads with deadband parameter. 45 host tests. Demonstrated in WeatherStation example with 0.5°C temperature deadband.

**Status**: W32–W34, W41, and W43 are implemented; W42 remains an uncommitted candidate pending a defined use case and contract.

### Power & Battery (W37–W38)

- **Adaptive Sampling** (W37): Uncommitted candidate for an application-configurable policy, not framework-wide automatic adjustment. Define per-sensor criticality, safe minimum/maximum periods, thresholds and hysteresis, invalid-battery behavior, and restoration behavior; battery percentage alone is not a universal control signal.
- **Sleep Schedule** (W38): Uncommitted candidate only if applications need scheduled wake windows beyond the existing sleep-policy hook. Define UTC/local-time and timezone/DST behavior, clock loss/reset, missed-window policy, timer limits, radio reconnect budget, pending-work disposition, and sampling rearm. Existing NTP/RTC timekeeping does not guarantee peer synchronization or accurate time while unsynchronized.

**Target**: Future; no release target committed.

### Security & Fleet Management (W39)

- **Protected-key operations / client identity (W39)**: Uncommitted candidate; define a threat model and supported hardware/API before selecting protected private-key operations or client-certificate authentication. Specify provisioning, rotation, and TLS integration. Do not treat ESP32 eFuse as general credential storage or imply that a secure element encrypts arbitrary configuration; NVS is not inherently encrypted.

**Target**: Future; no release target committed.

### Developer Experience

- **PlatformIO Registry** (✓ v1.1.2): `library.json` manifest created for PlatformIO Registry compatibility. The framework is installable via `lib_deps` in `platformio.ini`.
- **Quick Start Guide** (✓ v1.1.2): Step-by-step onboarding from installation to first device. See [quick-start.md](quick-start.md).
- **Troubleshooting Guide** (✓ v1.1.2): Common issues and solutions covering serial output, board detection, upload failures, Wi-Fi, BLE, MQTT, memory, sensors, and scheduler. See [troubleshooting.md](troubleshooting.md).
- **Migration Guide** (✓ v1.1.2): Traditional `loop()` migration patterns and v1.3.0-to-v2.0.0 / v2.0.0-to-v2.1.0 release migration guidance. See [migration.md](migration.md).
- **Example Template Generator**: CLI tool to generate skeleton device projects.

**Status**: PlatformIO, Quick Start, Troubleshooting, and Migration are complete; the migration guide covers v1.3.0-to-v2.0.0 and v2.0.0-to-v2.1.0 changes. The example template generator remains planned without a release target.

### Sensor/Actuator Expansion

Candidate components include BMP280, INA219, SGP30/SGP40, BMA4000/LIS2DH12, VL53L0X, CAP1188, DC motors, stepper motors, and multi-channel relays; this is not a committed expansion list. Select a component only for a stated use case, supported board/interface, ownership and calibration contract, tests, and—where applicable—electrical ratings and safe-state requirements. The current README inventory lists 18 concrete sensor implementations and 7 concrete actuator implementations; abstract base classes are excluded.

**Target**: Future; no release target committed.

### Component Enhancements

- **ConfigurationStore**: Candidate schema migration/profiles/backup-restore; define a user need, schema versioning, atomic migration, and recovery behavior before implementation.
- **PowerManager**: Candidate integration with named fuel-gauge/charging hardware. The existing voltage-based estimate is not state-of-charge, current, or charging measurement; define supported ICs, required quantities, and a calibration/validation plan.

**Target**: Future; no release target committed.

### Process & Release

- **✓ Automated Release Workflow**: Release validation and artifact generation are documented in `docs/release.md` and implemented in the release workflows.
- **✓ Code Coverage Reporting**: gcov/lcov reporting is integrated in CI, and all 54 suites including `I2cBus` are in the coverage runner. The v2.0.0 baseline measured 90.9% line / 84.1% function; the v2.1.0 local release-preparation report measures 89.2% line / 85.6% function. Hosted release-branch CI remains a release gate.
- **✓ Dependency Update Monitoring**: GitHub Actions and dependency status workflows are present; the supported Arduino core compile matrix is explicitly pinned.
- **✓ Benchmark Table**: `docs/benchmarks.md` publishes estimates and a validation methodology; physical measurements remain distinct from source/build estimates.

**Status**: Process and reporting infrastructure implemented; both recorded coverage reports include all 54 suites. Physical hardware benchmarks are deferred to a later hardware-enabled release and must not be presented as measured results before then.

---

## Deliberately out of scope

- TLS/SSL protocol implementation remains delegated to the ESP32 Arduino core; examples use `WiFiConnectivityDriver` to manage TLS sockets without a direct `WiFiClientSecure` dependency.
- Targeted (per-instance) commands until a use case appears.
- Switchable sensor power rails and ADC/DMA sampling.
- Non-ESP32 targets remain deferred. The separate Hardware & Platform Readiness initiative explores a native ESP-IDF component for supported ESP32 devices; this is not a commitment to non-ESP32 portability. Re-evaluate additional MCU families if concrete community demand and a support/validation plan emerge.

### Microcontroller Coverage Expansion

**Status**: Deferred — ESP32-only remains the strategic choice.

**Rationale**: The current product scope is ESP32-focused. Native ESP-IDF support for ESP32, if pursued, is a platform-backend change rather than cross-vendor MCU support.

**Re-evaluation trigger**: If community demand for non-ESP32 support emerges (e.g., GitHub issues or forum requests), assess a specific MCU family and its available connectivity, memory, toolchain, and hardware-validation requirements before changing the support scope.

---

## Comparison with traditional development

The tables below preserve the historical comparison between a traditional Arduino `loop()` app, Modest IoT v1.2.1, and v1.3.0. They are not updated measurements for v2.0.0 or v2.1.0; current v2.1.0 release-preparation evidence is summarized above.

> **Note**: The tables below preserve the v1.3.0 comparison as historical context. The v2.0.0 release baseline and v2.1.0 release scope and software validation are summarized above. Hardware resource and performance figures remain estimates until the validation methodology below is run on physical boards.

### Developer experience

| Aspect          | Traditional `loop()`                         | Modest IoT v1.2.1 (previous)                                                | Modest IoT v1.3.0 (historical baseline)                    |
|-----------------|----------------------------------------------|-------------------------------------------------------------------------------|----------------------------------------------------------------------|
| First build     | Works with the board package                 | 27 examples; 1 required external Arduino library (MQTT)                         | 28 examples; CI matrix targets ESP32/ESP32-S3 with core 3.3.13 and 4.0.0 |
| Structure       | One growing `loop()` with `millis()` flags   | Sensors emit events, a `Device` mediates, actuators take commands             | Same, with event aggregation and rules engine for automated actions (W29 + W31)    |
| Adding a sensor | New globals, new timing variable, new branch | Subclass or reuse, register in the scheduler; per-sensor default periods; `PowerManager` for battery-aware sensors | Same, with event aggregation and rules engine for automated actions (W29 + W31)                  |
| Sampling rates  | Hand-written per-sensor timers               | Per-slot periods, minimums enforced, staggering handled                       | Same, with event aggregation and rules engine for automated actions (W29 + W31)                |
| Timing mistakes | Easy: a blocking call stalls everything      | Handler budgets documented; blocking HX711/ultrasonic removed; interrupt-driven sensors; `PowerManager` for configurable sleep modes | Same, with event aggregation and rules engine for automated actions (W29 + W31)          |
| Debugging       | `Serial.println` scattered                   | `MODEST_LOG_*`, stack high-water marks, sensor fault events, diagnostics, `firmwareVersion` in telemetry for fleet tracking | Same, with event aggregation and rules engine for automated actions (W29 + W31)         |
| Configuration   | Hardcoded credentials and intervals          | `ConfigurationStore` with ESP32 NVS, namespace isolation, type-safe access, read-only mode    | Same                                                               |
| Time handling   | `millis()` from boot                         | `TimeSynchronizationDriver` with NTP over Wi-Fi and RTC fallback for absolute time             | Same; W30 does not provide peer clock synchronization                      |
| Networking      | Blocking connect/publish in `loop()`         | Separate network task, reconnect policy, keep-alive, TLS examples, `createSecureSocket()`, TLS/SSL as documented best practice     | Same, with event aggregation and rules engine for automated actions (W29 + W31)                      |
| Cloud-to-device | Hand-rolled callback                         | `Device::enqueueCommand` with `int32_t` payload for parameterized commands                   | Same, with event aggregation and rules engine for automated actions (W29 + W31)   |
| Offline data    | Lost when network unavailable                | `TelemetryBuffer` with LittleFS persistence for offline replay                                      | Same, with event aggregation and rules engine for automated actions (W29 + W31)       |
| Updates         | Manual reflashing required                   | OTA updates via `OtaUpdateHandler` component                                                    | Same                                                     |
| Testing         | Rarely possible off-device                   | 53 host test runners                                                           | v2.0.0 release evidence (not v1.3.0 evidence): 54 registered CTest cases passed 54/54; both shell runners passed all 54 suites; filtered coverage is 90.9% line / 84.1% function |
| Documentation   | README or inline comments                    | 30 ADRs, 19 user stories, PlantUML class diagram, Doxygen API reference, versioned CHANGELOG, and cross-linked docs | v2.0.0 release inventory (not v1.3.0 evidence): 36 ADRs, 55 user stories, PlantUML class diagram, Doxygen API reference, versioned CHANGELOG, and cross-linked docs |
| v1.3.0 additions | N/A                                           | N/A                                                                           | BLE core 3.x/4.x HAL, `RulesEngine`, `ChangeFilter<T>`, `ImuSensor`, and optional on-device ML |

### Performance

| Aspect                     | Traditional `loop()`              | Modest IoT v1.2.1 (previous)                            | Modest IoT v1.3.0 (historical baseline)                 |
|----------------------------|-----------------------------------|-----------------------------------------------------------|--------------------------------------------------------------------|
| Timing model               | Cooperative polling; jitter grows | Timer ISR plus sampler task; per-slot periods; interrupt-driven sensors | Same, with event aggregation and rules engine for automated actions (W29 + W31) |
| Sample period accuracy     | Depends on `loop()` duration      | Per-slot periods independent of slot count                | Same |
| Worst-case stall           | Any blocking call                 | Interrupt-driven HX711/ultrasonic; documented budgets; `PowerManager` handles sleep/wake transitions     | Same, with event aggregation and rules engine for automated actions (W29 + W31)          |
| Edge latency (button, PIR) | Up to one `loop()` pass           | Interrupt mode: task wake-up latency                      | Same, with event aggregation and rules engine for automated actions (W29 + W31)    |
| Network isolation          | A slow publish blocks sensing     | Isolated in the network task; bounded queue policy, `TelemetryBuffer` for offline replay        | Same, with event aggregation and rules engine for automated actions (W29 + W31)        |
| Heap behaviour             | Usually static                    | `unique_ptr` ownership, drop-oldest policy; LittleFS reduces heap pressure via `TelemetryBuffer` | Same; pool if measurement justifies it (W18)   |
| CPU when idle              | Spins in `loop()`                 | Sleeps between ticks; tickless and deep sleep supported; `PowerManager` handles sleep/wake transitions | Same, with event aggregation and rules engine for automated actions (W29 + W31) |
| Energy                     | High unless hand-tuned            | Deep sleep: ~10µA; light sleep via tickless mode; battery monitoring enables adaptive sleep strategies and optimized sleep modes via `PowerManager` | Same, with event aggregation and rules engine for automated actions (W29 + W31)               |
| Time synchronization      | None; boot-relative only          | NTP-synchronized absolute time via `TimeSynchronizationDriver`; RTC fallback for deep-sleep devices | Same; peer clock synchronization is not implemented or implied by W30 |
| Secure communication      | Manual TLS setup if needed        | TLS examples provided; `createSecureSocket()` builder; `WiFiClientSecure` documented; TLS/SSL as standard practice   | Same, with event aggregation and rules engine for automated actions (W29 + W31)       |

### Resource consumption

| Resource                 | Traditional `loop()` | Modest IoT v1.2.1 (previous)                                                              | Modest IoT v1.3.0 (historical baseline)              |
|--------------------------|----------------------|---------------------------------------------------------------------------------------------|----------------------------------------------------------------|
| Task stacks              | `loop()` task only   | 4096 B sampler + 8192 B network, configurable via `EngineConfiguration`; `PowerManager` adds minimal stack for sleep handling | Same defaults                                             |
| Queue and packets        | None                 | Queue of pointers + one heap packet per reading; bounded by queue policy; `TelemetryBuffer` adds LittleFS storage for offline replay | Same, with event aggregation and rules engine for automated actions (W29 + W31) |
| Flash                    | Smallest             | Framework, Wi-Fi, BLE driver; only 1 dependency (MQTT); ~30-40 KB saved by W46; plus `OtaUpdateHandler`, `TelemetryBuffer` | Same                                                                |
| Static RAM               | Small                | Slot table, per-object state; trigger table (4 slots); ConfigurationStore NVS cache; `TelemetryBuffer` adds LittleFS buffer | Same                                             |
| Heap fragmentation       | Low                  | Lower with explicit ownership; `unique_ptr` transfer; LittleFS reduces heap pressure        | Same; pool in Tier 5 if measured (W18)                              |
| Third-party dependencies | As needed            | Only MQTT is required — ArduinoJson removed by W46; emlearn remains optional | Same                                                                |
| Logging overhead         | User-controlled      | Zero when compiled out; UART cost when on                                                  | Same                                                           |
| Persistent storage       | Manual SPIFFS/LittleFS | ConfigurationStore uses ESP32 NVS with namespace isolation; `TelemetryBuffer` uses LittleFS for offline replay | Same, with event aggregation for composite patterns (W29)  |
| Security overhead        | None by default      | TLS examples provided; `NetworkClientSecure` usage guided; no framework-level TLS enforcement                                  | Same, with event aggregation for composite patterns (W29) |

---

## How to validate the comparison

When physical hardware is available, run the same three reference applications on the same ESP32 board for comparable variants (plain `loop()`, Modest IoT v1.2.1, v1.3.0, v2.0.0, and v2.1.0). Preserve the older comparison as historical; do not label carried-forward estimates as measurements for either newer version.

1. **Multi-sensor monitor:** DHT, BH1750 and a button, with a display and Wi-Fi/MQTT telemetry.
2. **Blocking-sensor stress:** the monitor plus an HX711 and an ultrasonic sensor.
3. **Network fault:** the monitor with the broker unreachable for 60 seconds, then restored.

| Metric                                  | Method                                                                     |
|-----------------------------------------|----------------------------------------------------------------------------|
| Sample period jitter                    | GPIO toggle per sample on a logic analyzer, or `esp_timer_get_time` deltas |
| Button and PIR edge-to-action latency   | Logic analyzer: input edge to actuator output edge                         |
| Sensing continuity during network fault | Count missed samples while the broker is down                              |
| Reconnect time                          | Time from broker restore to first successful publish                       |
| Stack use                               | `uxTaskGetStackHighWaterMark` for each task                                |
| Heap                                    | `ESP.getFreeHeap()` and `getMinFreeHeap()` after 24 hours                  |
| Flash and static RAM                    | Size report from the build for each variant                                |
| Current draw                            | Inline current meter (Wokwi cannot measure it)                             |
| Lines of application code               | Count in the reference sketches                                            |
