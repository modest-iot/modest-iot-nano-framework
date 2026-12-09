# Changelog

All notable changes to the Modest IoT Nano Framework will be documented in this file.

## [Unreleased]

## [2.1.0] - 2026-12-09

> Release-candidate record; v2.1.0 has not been published. Finalize this entry only after the release gates in `docs/release.md` pass.

### Documentation
- **Example learning resources**: Add a capability-to-example guide, document BLE NUS setup and Wokwi limits, and correct the `StatusIndicator` quick-start wiring to match its external GPIO 27 LED. Keep the ten-scenario v2.0.0 release baseline distinct from the current checkout's 27 scenarios across 26 examples.

### Fixed
- **Grouped sensor-registration rollback**: Clear periodic slots, deadband state, and interrupt registrations when a required example startup registration fails, allowing a clean retry without stale or duplicate sensor paths.
- **Example scheduler startup checks**: Keep asynchronous workers inactive when required sensor, interrupt, or hybrid scheduler registration fails in affected examples.
- **AirQualityMonitor hardware pin**: Move the MQ-2 digital threshold input from classic ESP32 strapping GPIO2 to GPIO25 and align the Wokwi circuit and wiring guide.
- **DHT22 negative-temperature support**: Decode the signed temperature value so below-zero DHT22 readings used by `ColdChainMonitor` are not reported as large positive temperatures.
- **BLE device-name ownership**: Copy the configured local BLE name into driver-owned storage so caller-buffer mutation or release cannot change the later advertised name.
- **Wi-Fi driver ownership**: Make `WiFiConnectivityDriver` non-copyable and non-movable because it owns network sockets and gateways may retain references to those transports.
- **BLE telemetry disposition and diagnostics**: Treat a locally accepted NUS notification as unconfirmed best-effort handoff rather than peer-confirmed delivery; retain temporary transport failures for retry, discard permanent serialization overflows instead of retrying, and report local send-attempt counters periodically.
- **EventAggregator pattern registration**: Reject null event-identifier arrays for positive pattern sizes instead of dereferencing them; null source filters remain valid and match any source.
- **Asynchronous engine lifecycle race**: Serialize engine startup with stop requests so a stop cannot be lost while queues, timer, and workers are being created. Timed stop waits also retain their deadline when startup holds the lifecycle lock.
- **JsonTelemetryWriter finalization**: Make finalization idempotent and ignore field writes after the JSON object is finalized, preserving the completed payload and preventing invalid trailing data.
- **ESP32 wake-cause lookup**: RTC restoration now checks the timer bit from `esp_sleep_get_wakeup_causes()` instead of calling the deprecated single-cause API; the host deep-sleep fake also models simultaneous wake sources.
- **RTC fallback after deep sleep**: Framework-managed deep sleep now saves the current usable clock and programmed timer interval; a timer wake advances the restored offline timestamp by the requested whole seconds, while non-timer wakes do not guess elapsed time. RTC restoration no longer overwrites a clock that has already synchronized with NTP; the estimate remains subject to timer resolution and RTC drift.
- **Asynchronous engine shutdown observability**: Add a nonblocking stop request and timed completion wait that never release worker-owned resources on timeout. Keep `stopAsynchronousEngine()` as the blocking compatibility API, reject queue admissions after shutdown begins, and report telemetry/command work discarded during final cleanup.
- **MQTT runtime configuration concurrency**: Synchronize configuration setters with the first valid network operation, then reject updates to reconnect timing, QoS, retained mode, and operation timeout so the network worker cannot race configuration changes or mutate an active MQTT/socket client.
- **Network configuration string ownership**: `WiFiConnectivityDriver` now copies and validates SSID/password values, gateways own bounded endpoint and MQTT broker/topic/client-ID strings, and invalid required settings fail closed. Wi-Fi accepts 1–32-byte SSIDs, empty passwords, 1–63-byte passphrases, and 64-character hexadecimal PSKs; endpoint and MQTT capacity limits are documented, and HTTP endpoint updates now have an additive checked setter.
- **MQTT QoS configuration validation**: Reject QoS levels outside `0`–`2`, preserve accepted values after invalid updates, and keep the gateway from connecting or sending until invalid constructor configuration is corrected. Added checked setters and a validity query while preserving existing setter signatures.
- **MQTT command payload validation**: Reject present command payloads that are malformed, non-integer, or outside the `int32_t` range instead of silently enqueueing them as zero; an omitted optional payload continues to default to zero.
- **HttpGatewayClient bounded response buffering**: Stream response bodies directly into the fixed response buffer instead of materializing an unbounded Arduino `String`; retain the same truncated-prefix API while HTTPClient consumes the full response through its bounded read buffer.
- **JsonTelemetryWriter non-finite floats**: Reject NaN and positive/negative infinity instead of emitting the invalid JSON tokens `nan` or `inf`; serialization now reports failure and returns an empty payload for those values.
- **SamplingScheduler large-period arithmetic**: Use overflow-safe ceiling division for millisecond-to-tick conversion and return exact effective periods as `uint64_t`, including rounded durations beyond the 32-bit millisecond range.
- **JsonParser string decoding**: Decode JSON quote, slash, backslash, control, and Unicode escapes into bounded UTF-8 output; validate surrogate pairs and reject malformed escapes, raw control bytes, and embedded U+0000 that the null-terminated API cannot represent. Truncation does not split a decoded UTF-8 code point.
- **JsonParser scalar validation**: Accept JSON whitespace around object separators and reject malformed numeric/boolean prefixes, invalid number grammar, trailing token characters, and out-of-range conversions. Numeric and boolean output values remain unchanged on parse failure.
- **TimeSynchronizationDriver restored and asynchronous time state**: Timestamps now use an RTC-restored system clock before NTP completes, and delayed SNTP completion updates synchronization status. Shared timestamp and status state are atomic to honor the thread-safety contract.
- **BME280/BME680 compensation**: Corrected the pressure-first register frame, temperature `tFine`, pressure coefficient scaling, and `digP7` term against Bosch reference formulas. The BME280 reference sample now reports approximately 25.08°C and 1006.53 hPa; WeatherStation's bright- and dark-light scenarios assert approximately 1006.5 hPa.
- **GasSensor digital RawMode events**: Detect digital threshold transitions during measurement processing and include the configured digital GPIO as the event source, rather than consuming the pin change before the sensor can emit its event.
- **EquipmentHealthMonitor startup and logging**: Complete HX711 tare before asynchronous startup attaches its data-ready trigger, avoiding overlap between zeroing and worker reads. Remove a warning-log call to a nonexistent HX711 pin accessor that became visible when ESP32 INFO logging was enabled, and avoid presenting invalid or stale DHT22 data as a current sample.
- **HomeSecurityDevice event handling and alert serialization**: Register sensor interrupts as measurement requests so PIR falling edges emit motion-stopped events; door-open alerts now serialize their state as `doorOpen` rather than `waterLeak`. Tone configuration and optional network setup occur before asynchronous processing starts, and missing Wi-Fi credentials no longer disable local alarm behavior.
- **PulseSensor event source**: Successful heart-rate data events now include the sensor's configured GPIO, allowing a `Device` to distinguish pulse readings from other sensor events.
- **PulseSensor startup BPM**: Treat the first detected beat as the interval baseline rather than calculating heart rate from device uptime, preventing a misleading initial reading before two beats have been observed.

### Added
- **PharmaceuticalCleanRoom Wokwi validation**: Added controllable BME280 pressure and gas-threshold inputs with a DHT22/door scenario for normal readings, anomaly filtering, nested aggregation, and quarantine outputs. The example now emits explicit pressure-change and temperature-range events instead of treating every sensor read as an anomaly. Simulator evidence does not establish physical sensor accuracy, wiring safety, or HVAC behavior.
- **Configurable gas digital-input polarity**: Added `GasSensor::DigitalInputPolarity` so active-low MQ-series comparator outputs can report detection without external signal inversion; existing callers retain active-high behavior by default. `PharmaceuticalCleanRoom` and its Wokwi signal model now exercise active-low detection, with host regression coverage for recovery. Its README includes staged physical MQ-2 bench-test guidance; no physical test is claimed.
- **SmartFactoryAlarm reliability and Wokwi validation**: Configured alarm outputs, tone, event-aggregation patterns, and rules before asynchronous processing starts. Added deterministic door/leak scenario coverage for individual and composite events, rule execution, and actuator commands; local alarm behavior does not require broker availability.
- **OutdoorSecurityLightController Wokwi validation**: Added deterministic light/motion state coverage and BH1750 fault/recovery checks, reusing the shared BH1750 model from `examples/common/chips/`. The PIR signal model exercises GPIO state transitions only; PIR disconnection faults and physical light behavior are not validated.
- **RfidAccessController room-access Wokwi simulation**: Added native MFRC522 card-control coverage and a servo deadbolt demonstration for authorized unlock, tag-removal relock, and denied-card behavior. The simulated servo is not a secure or safety-qualified physical door lock.
- **AirQualityMonitor Wokwi validation**: Added a controllable MQ-2-style analog signal model and local calibration, detection/recovery, LCD I²C, backlight, and buzzer assertions. The scenario does not require MQTT delivery and does not model gas chemistry, heater warm-up, or calibrated PPM accuracy.
- **PerimeterMonitor Wokwi validation**: Added four independently controlled PIR inputs and scenario coverage for per-zone motion events, overlapping zones, independent LED outputs, and LCD status writes. Fixed the shared PIR signal model to keep pin, control, and timer state per instance. GPIO assertions and simulated controls do not establish physical PIR sensing, display legibility, or electrical safety.
- **IntrusionDetector Wokwi validation**: Added deterministic PIR, door, and leak inputs with scenario coverage for individual events, the independent 10-second intrusion and 30-second leak composites, and local buzzer/LED commands. Corrected triggered sensor registrations to request measurements, configured the buzzer before engine startup, and moved the door and alert LED off ESP32 strapping pins; simulator assertions do not qualify physical alarms or wiring.
- **EquipmentHealthMonitor Wokwi validation**: Added native HX711/DHT22 controls and scenario assertions for temperature readings, the configured load warning and zero-load recovery, and periodic diagnostics. Enabled framework and ESP32-core INFO logging and documented that the simulated load is not vibration measurement or physical equipment qualification.
- **HomeSecurityDevice Wokwi validation**: Added deterministic door, leak, and motion inputs with assertions for their local event and buzzer paths, including overlapping door-open and leak conditions. The scenario is independent of MQTT availability; GPIO and actuator-command checks do not qualify physical security, alarm audibility, wiring, or electrical safety.
- **CropMonitoringStation Wokwi validation**: Corrected all three scheduled sensor requests to use the framework measurement event, ensured an initial zero-valued soil ADC reading is emitted, and added local soil, DHT22, and BH1750 diagnostics. Added a controllable-input scenario using Wokwi-only 2/4/8-second periodic sampling; normal physical builds retain 30/60/120-second tickless sampling. The scenario does not require MQTT delivery or claim light-sleep fidelity, power savings, or physical sensor validation.
- **TogglableLedDevice button and Wokwi validation**: Registered both button edges so the `Button` sensor observes release and recognizes repeated presses; report interrupt-registration failure instead of starting without input handling. Added a deterministic scenario for two press/release cycles and LED states, with physical wiring and switch-bounce limitations documented.
- **StatusIndicator Wokwi validation**: Added a timer-to-LED circuit and scenario checking repeated GPIO transitions. Startup now stops if scheduler registration or asynchronous engine initialization fails, and the external LED uses GPIO27 instead of the classic ESP32 GPIO2 strapping pin. Documentation distinguishes simulated state checks from timer-precision and physical-device validation.
- **SmartBandMqtt Wokwi validation**: Added a controllable analog pulse waveform and deterministic scenario coverage for heart-rate sampling, DHT22 readings, and button input. Corrected the scheduler tick to the PulseSensor sampling period, made MQTT optional for local operation, and documented that simulated BPM is not medical or physical-sensor validation.
- **ClimateDataUploader Wokwi validation**: Added a DHT22 scenario and isolated HTTPS API fixture for Bearer-token acquisition, telemetry payload validation, a retryable service failure, and LittleFS-backed replay acknowledgment. Allowed open Wi-Fi configuration for Wokwi-GUEST without weakening HTTPS certificate validation. The test uses synthetic data and a temporary test endpoint; it does not establish production API availability, physical sensor behavior, or exactly-once delivery.
- **MqttTlsDevice TLS publishing validation**: Moved broker, topic, and client identity into ignored local configuration, permits the open Wokwi-GUEST network, and propagates MQTT publish dispositions so transient failures remain retryable. Added a shared-BME280 pressure-control scenario and a synchronized CA-validating subscriber harness for an isolated test broker. The broker has no MQTT client authentication; this does not establish production authorization, broker availability, physical sensor behavior, or exactly-once delivery.

### Changed
- **BME sensor extension constants**: Renamed protected register, oversampling, filter, propagation-suppression, and compensation constants to describe their roles. Custom BME-derived classes using the previous identifiers should update to the new names.
- **BLE vitals sampling cadence**: Sample pulse input on a 20 ms scheduler tick and limit telemetry snapshots to one every five seconds; the DHT22 keeps its independent two-second minimum interval. Simulated or physical BPM remains unvalidated as a medical measurement.

## [2.0.0] - 2026-12-02

> This major release includes public API migrations. Review [the migration guide](docs/migration.md) before upgrading from v1.3.0. This software-readiness release does not claim physical-device qualification; see [the release checklist](docs/release.md).

### Fixed
- **Gateway and network diagnostics**: BLE send failures no longer claim retryable telemetry was dropped; standard telemetry queue eviction is reported at the eviction point; duplicate MQTT/HTTP serialization-failure summaries were removed in favor of the writer's specific overflow diagnostic; `size_t`/`int32_t` format specifiers are type-correct, and HTTP request logs omit endpoint URLs to avoid leaking query credentials.
- **Named protocol and timing constants**: Replaced unnamed Wi-Fi reconnect/polling values, HTTP scheme/status bounds, JSON boolean token lengths, telemetry spool suffix length, and BLE newline buffer reservations with descriptive constants.
- **Host FreeRTOS queue tests**: The fake now models bounded, synchronized FIFO ownership, allowing regressions to verify queued telemetry is destroyed at shutdown and packets are inspected only after dispatch transfers ownership; this closes an AddressSanitizer leak in the host suite.

### Added

#### VibrationMonitor Wokwi Behavioral Coverage
- **examples/VibrationMonitor/**: Added a controllable MPU6050 circuit and automation scenario for normal, anomaly, and recovery inference paths. Converted all six g-force statistics to the model's documented `g × 1000` feature scale before controller quantization; the scenario reproduced the missing anomaly before this correction and passed afterward.
- Documented that steady Wokwi controls verify the software path only, and the example's one-second sampling is not suitable for typical machinery-vibration measurement.

#### WaterFlowMonitor Pulse Capture and Wokwi Validation
- **src/WaterFlowSensor.h/.cpp**: Count YF-S201 rising edges with an instance-owned ISR and cross-context critical section; calculate flow using the nominal 450 pulses/L calibration instead of 7 pulses/mL. Host regression coverage verifies edge capture, calibration, and isolation between two sensor instances.
- **examples/WaterFlowMonitor/**: Added the controllable pulse-generator custom chip, Wokwi circuit, and automation scenario for zero flow, 20 Hz flow, and return to zero. Documented that physical sensors require installation-specific calibration and voltage-safe wiring.

#### SmartScaleDevice Wokwi Behavioral Coverage
- **examples/SmartScaleDevice/**: Added a four-HX711 Wokwi circuit and automation scenario for four-cell aggregation, a changed corner load, and return to zero. The initial scenario exposed the incorrect 1,000,000-count scale (4 kg of simulated load reported as 0.08 kg); aligned the example's default with the Wokwi model's 21,000-count full scale.
- Added total-weight Serial diagnostics only after successful LCD I²C updates, checked all four scheduler registrations, and documented that physical load cells need channel-specific calibration and voltage-safe wiring.

#### IndoorAirQualityDisplay BME680 Validation
- **src/BmeEnvironmentalSensor.h/.cpp** and **src/EnvironmentalGasSensor.h/.cpp**: Added the BME680-specific calibration and 17-byte field-read path, forced-measurement/heater setup, variant and gas/heater-validity checks, P7/P10 pressure terms, and BME680 humidity/gas compensation. BME280/PTH calibration extraction, zero P10/H7 defaults, and raw-data path remain unchanged; shared pressure compensation now applies the required P7 scale.
- **examples/IndoorAirQualityDisplay/**: Added a documented BME680 register-level Wokwi model with raw ADC controls, an OLED circuit, and a scenario asserting changed compensated readings after controls change. Display telemetry logs only after successful OLED I²C writes; the simulator does not model gas chemistry or validate a production IAQ index.

#### Concurrent Diagnostics and Version-Metadata Isolation
- **src/Device.h/.cpp**: Made diagnostic counters, telemetry sequence allocation, and gateway registration safe for concurrent producer, network, and diagnostics access. Direct access to the gateway field is replaced by `setTelemetryGateway()` / `getTelemetryGateway()`; the atomic pointer snapshot does not take ownership or protect object lifetime. Diagnostics use worker-published stack-watermark snapshots rather than querying task handles during shutdown, and report race-free counters without claiming a transactionally consistent multi-counter snapshot.
- **src/TelemetryPackage.h**: Copies schema and firmware version metadata into package-owned storage so caller buffers may be changed or released after assignment.
- **src/Device.h/.cpp**: Added a thread-safe per-device telemetry-version override while retaining static firmware-wide defaults. Version getters now return owned `String` snapshots; callers requiring a C string should keep the returned `String` alive while using its `c_str()`.
- **src/HttpGatewayClient.cpp**, **src/MqttGatewayClient.cpp**, and **src/BleGatewayClient.cpp**: Made gateway send counters safe to read while transmissions update them.

#### Shared I²C Bus Backend
- **src/I2cBus.h** and **src/ArduinoI2cBus.h/.cpp**: Added a shared I²C transaction contract and Arduino `Wire` backend with a configurable per-transfer timeout (50 ms default), whole-transaction serialization, combined register reads, and observable transfer results. The timeout does not bound time waiting for the transaction lock; incomplete reads report `ShortRead`, and the backend does not automatically retry or recover a physically stuck bus.

#### Validated Battery Measurements and Sleep Preparation
- **src/PowerManager.h/.cpp**: Added validity-bearing battery measurements, validation for ADC scale/divider/full-scale inputs and battery thresholds, and configured raw-range rejection. Legacy millivolt/percentage accessors remain; unavailable samples cannot be treated as low battery. Static configuration is startup-only and is not synchronized for concurrent reconfiguration.
- **examples/WeatherStation/**: Explicitly configures 12-bit ADC resolution, 11 dB attenuation, a provisional 3100 mV linear full-scale conversion, battery limits, and low/recovery hysteresis. The ADC scale remains uncalibrated hardware evidence and must be checked against a meter on each deployed board.
- **src/Device.h/.cpp**: Added an overridable sampler-context pre-deep-sleep decision hook. `Defer` rearms sampling for the next cycle; the default proceeds as before. Applications own pending-work disposition; the hook itself does not persist or deliver work and has no framework-enforced execution-time bound.

#### Persistence and Offline Replay Reliability
- **src/ConfigurationStore.cpp**: Typed writes now succeed only when the Preferences backend reports the expected byte count. Empty strings are rejected because a zero-byte return is ambiguous with write failure; failure injection tests preserve known-good values and cover reopen/readback.
- **src/TelemetryBuffer.h/.cpp**: LittleFS mounts without implicit formatting; packet files are enumerated/read as regular files, writes precede capacity eviction, and `claimNext()` retains records until exact-payload `acknowledge()` succeeds. Empty files are discarded with a warning; opaque nonempty payloads remain for retry or explicit clearing. Legacy `retrieveNext()` remains destructive.
- **examples/ClimateDataUploader/**: Configures authentication and the telemetry endpoint before replay, acknowledges only after a successful 2xx response, and retries retained records no more than once per packet per 30-second replay pass. Ambiguous remote acknowledgments may still produce duplicates; bounded local capacity can evict the oldest packet with observable logging/callbacks.
- **Host validation**: Added Preferences failure injection, a filesystem fake, and deep-sleep decision tests. Host tests do not establish ADC accuracy, flash power-loss durability, physical sleep/wake behavior, or delivery across ambiguous remote acknowledgments.

#### Network Telemetry Delivery Outcomes
- **src/GatewayClient.h**: Added `DeliveryDisposition` for delivered, durably retained, retryable, and permanent outcomes, with a legacy boolean-send adapter and capped exponential retry timing (1–30 seconds).
- **src/Device.cpp**: The network worker retains retryable packets separately by priority, retries with bounded backoff, and exposes retry/permanent-failure counts; queue admission remains nonblocking. Existing overflow policy drops the oldest standard-priority packet, while high-priority admission failures are counted and reported without replacing queued urgent packets.
- **src/HttpGatewayClient.cpp** and **src/MqttGatewayClient.cpp**: Report serialization overflow as permanent; treat transport failures as retryable. HTTP client errors are permanent except timeout/too-early/rate-limit responses (`408`, `425`, `429`), while server and connection failures are retryable.
- **examples/ClimateDataUploader/**: Persists transient in-memory send failures before releasing the queue packet, retains buffered claims on retryable replay errors, acknowledges only confirmed 2xx delivery, and explicitly discards permanently rejected records. Remote acknowledgment ambiguity can still result in duplicates.
- **Bounded operations and credential ownership**: HTTP gateways own and validate bounded Authorization header values; both HTTP socket waits and MQTT protocol/stream operations use configurable finite timeouts. DNS resolution and underlying TCP connection establishment are not claimed as hard real-time bounds.
- **Deep-sleep coordination**: `Device::getPendingWorkSnapshot()` provides nonblocking counts of queued and retry-held volatile telemetry. Applications combine it with their durable-store state to persist before sleep, defer and recheck, or explicitly accept loss; the framework does not flush the network from the sampler hook.

#### Sensor Read Validity and Recovery
- **src/Sensor.h/.cpp**: Added additive successful-read validity, age-based `Fresh`/`Stale` classification, and active fault state. Fault and recovery events are delivered independently from mutable or suppressed data events; failed reads retain the last valid cached reading.
- **src/OneWireTemperatureSensor.cpp** and **src/LoadCellAmplifier.cpp**: Missing-device and not-ready conditions no longer refresh sensor validity or replace cached values.
- **src/OneWireTemperatureSensor.cpp**: Uses ESP32 open-drain GPIO edges, complete 1-Wire write slots, and presence-window polling to reliably communicate with DS18B20 devices.

#### Checked Actuator Outcomes
- **src/CommandHandler.h**, **src/Actuator.h/.cpp**, and **src/RulesEngine.h/.cpp**: Added a backward-compatible checked command result path and optional rule-action result observer. Legacy `void` handlers report `Unknown` unless a backend provides verifiable evidence.
- **src/ServoMotor.h/.cpp**: Reports PWM setup and write outcomes, separates requested from driver-accepted angles, and leaves the applied angle unchanged when a write fails. Driver acceptance does not prove physical movement.

#### Wokwi Example Validation
- **examples/AirConditioningDevice/**, **examples/DriverAssistantDevice/**, **examples/ColdChainMonitor/**, **examples/SmartGreenhouseDevice/**, **examples/WeatherStation/**, and **examples/PipeTemperatureMonitor/**: Added Wokwi circuits and automation scenarios to exercise representative sensor, event-routing, display, and actuator behavior. The PipeTemperatureMonitor scenario covers DS18B20 normal/warning/critical/recovery transitions and scheduled warning pulses. Scenarios validate simulated behavior only; physical wiring, calibration, electrical safety, and actual actuator movement still require hardware testing. ColdChainMonitor's PIR-triggered paths require manual interaction in Wokwi.

#### Network Security
- **src/HttpGatewayClient.h/.cpp**: HTTPS gateways require a driver-issued TLS capability handle, preventing accidental plaintext fallback while keeping the concrete TLS socket type private to the connectivity driver.
- **src/WiFiConnectivityDriver.h/.cpp** and **src/SecureNetworkSocket.h**: Replaced caller-owned TLS socket factories with driver-owned plain/TLS sockets, generic transport access, and explicit `configureSecureSocket()` / `configureInsecureSocket()` methods. Certificate-validating configuration requires a non-empty CA; insecure mode remains an explicit development-only choice.
- **src/HttpGatewayClient.cpp** and **src/SecureNetworkSocket.h**: HTTPS now requires a TLS capability configured for peer-certificate validation; Authorization headers are rejected for non-HTTPS endpoints.
- **src/OtaUpdateHandler.h/.cpp** and **examples/OtaUpdateDevice/**: Require an ESP32 Arduino `UPDATE_SIGN` verifier before the OTA listener starts; demonstrate RSA-PSS/SHA-256 verification and signing/uploading the firmware artifact. Password-only or unsigned OTA is rejected; signature verification does not encrypt OTA traffic or replace hardware Secure Boot.
- **src/OtaUpdateHandler.h/.cpp**: The reusable OTA handler now rejects passwords shorter than 16 bytes, matching the example's minimum.
- **src/OtaUpdateHandler.h/.cpp** and **examples/OtaUpdateDevice**: Added first-boot OTA image health validation using ESP-IDF rollback support; the example waits for a valid initial DHT22 reading before enabling OTA and confirming a pending image, registers callbacks before listener startup, and synchronizes handler state shared with the network task. Documented that signed-image verification does not encrypt ArduinoOTA traffic or replace hardware Secure Boot.
- **SECURITY.md** and **src/ConfigurationStore.h**: Replaced public vulnerability-reporting instructions with GitHub private reporting guidance and clarified that NVS namespace separation does not encrypt stored data.
- **Plaintext MQTT demonstrations**: Added explicit isolated-network warnings to AirQualityMonitor, CropMonitoringStation, and SmartFactoryAlarm; six MQTT examples are now identified as plaintext, unauthenticated demonstrations in the security policy.
- **src/OtaUpdateHandler.h/.cpp**: Refuse to start OTA without a configured password of at least 16 bytes; the example credentials now live in ignored local configuration files.
- **examples/MqttTlsDevice/** and **examples/ClimateDataUploader/**: Require certificate validation, use HTTPS for API token and telemetry requests, remove embedded Wi-Fi credentials, and avoid logging bearer-token material or buffered telemetry payloads. The Climate uploader also rejects unsafe token characters before constructing the Authorization header.
- **examples/OtaUpdateDevice/**: Removed embedded credentials, requires a unique 16-character-or-longer OTA password, and now requires RSA-PSS/SHA-256 image verification when built with `UPDATE_SIGN`. ArduinoOTA traffic remains unencrypted; application rollback still depends on ESP-IDF bootloader and partition configuration.
- **examples/HomeSecurityDevice/**, **examples/RemoteLedController/**, and **examples/SmartBandMqtt/**: Moved Wi-Fi credentials to ignored local configuration and fail closed until configured. Their port-1883 MQTT transport remains plaintext and is explicitly limited to trusted, isolated demonstration networks.

### Changed

- **MQTT dependency**: Updated the minimum supported Arduino MQTT library version to 2.6.0 and aligned the ESP32 example-build matrix with that version.

#### Event Delivery and Sampler Diagnostics
- **src/EventAggregator.cpp**: Forwards every input event once before any derived composite and emits a match only when the current source-filtered event contributes to the pattern, preventing unrelated inputs from replaying stale captures.
- **src/Device.h/.cpp**: Reports measured synchronous sampler work duration and coalesced missed ticks while preserving the scheduler’s phase-aligned, one-dispatch-per-due-slot policy.
- **tests/run_coverage.sh**: Added the composed sensor/event/rule/actuator source dependencies so the coverage runner builds the same integration regression as the host test runner.

#### I²C Peripheral Startup and Example Compositions
- **I²C sensor and display drivers**: Added bus-injected, configuration-only construction for the BME-family, BH1750, MPU6050, HD44780, and SSD1306 paths. Hardware initialization now occurs through explicit startup, while legacy Arduino constructor overloads remain available.
- **Example compositions**: Migrated all twelve I²C examples to a device-owned shared bus and ordered startup, initializing the bus and required peripherals before sampling registration and asynchronous-engine startup.
- **I²C failure handling**: Sensor reads reject failed or incomplete transfers without replacing the last completed readings; display operations retain their transfer result for the owning composition to query.

#### JSON Telemetry Serialization
- **src/JsonTelemetryWriter.cpp**: Escape quotes, backslashes, and control characters in JSON field names and string values; escaped output remains bounded by the fixed serialization buffer.
- **tests/TelemetryPackage/test.cpp**: Added regressions for exact escaping and overflow caused by escape expansion.

#### CTest Registration and Runner Inventory
- **CMakeLists.txt**, **tests/run_all.sh**, and **tests/run_coverage.sh**: Added the `I2cBus` suite to both shell runners, aligning their 54 test entries with the 54 CTest registrations. All 54 coverage runners passed; the updated filtered report measures 90.9% line and 84.1% function coverage.

## [1.3.0] - 2026-11-24

### Added

#### BLE Hardware Abstraction Layer Compatibility
- **src/BleHal.h/cpp**: Added a BLE hardware abstraction layer that supports ESP32 Arduino core 3.x and 4.x API differences, including the unified BLE API. BLE adapter implementation details are isolated behind pImpl ownership and cleaned up safely.
- **tests/BleConnectivityDriver/** and **tests/BleGatewayClient/**: Expanded host coverage for the BLE HAL and driver integration.
- **README.md** and **docs/quick-start.md**: Updated BLE core compatibility requirements to reflect support for both core generations.

#### On-Device ML Inference via emlearn (W47)
- **src/AiMicroModelController.h**: New abstract base class defining the ML inference interface with `predict()`, `regress()`, `isModelLoaded()`, and `lastResult()` methods. Includes `InferenceResult` enum for status reporting. Zero resource impact when not used.
- **src/EmlearnController.h**: emlearn-specific implementation wrapping `eml_trees_predict()`, `eml_trees_regress()`, and `eml_net_predict()` behind the uniform AiMicroModelController interface. Forward-declared emlearn types so the header compiles without the library; quantization helper for float-to-int16_t conversion.
- **tests/AiMicroModelController/test.cpp**: 28 host tests covering tree prediction, net prediction, regression, no model loaded, invalid features, model switching, last result tracking, NaN/Inf in features, and build guard verification.
- **src/ModestIoT.h**: Added `AiMicroModelController.h` and `EmlearnController.h` to umbrella header in Core Asynchronous Engine section.

#### MPU6050 IMU Sensor
- **src/ImuSensor.h/cpp**: New MPU6050 6-axis inertial measurement unit sensor (accelerometer + gyroscope). I²C communication with factory calibration data, compensation formulas, and cached readings. Includes circular sample buffer (configurable up to 32 samples) with automatic per-axis windowed RMS and peak-to-peak statistics for vibration analysis.
- **examples/VibrationMonitor/VibrationMonitor.ino**: New example demonstrating the complete sensor → ML → actuator pipeline: ImuSensor collects vibration data, EmlearnController runs anomaly detection inference, and Buzzer sounds an audible alert when an anomaly is detected.
- **src/ModestIoT.h**: Added `ImuSensor.h` to umbrella header in Sensors section.

#### Change-Only Mode (W43)
- **src/ChangeFilter.h**: New template class `ChangeFilter<T>` for per-slot deadband-based telemetry suppression. Configurable deadband threshold per sensor slot (0–7), with first-reading passthrough, NaN/Inf protection, and zero heap allocation. Supports both float (temperature, humidity, pressure) and int (ADC, pulse counts) sensor values.
- **src/Device.h**: Added `ChangeFilter<float>` and `ChangeFilter<int>` mutable members, two `shouldEnqueue()` template methods, and two new `appendSensorToScheduler()` overloads with deadband parameter for `EventHandler*` and `Sensor*` registration.
- **src/Device.cpp**: Implemented deadband-aware `appendSensorToScheduler()` overloads that configure the ChangeFilter slot when registering sensors with a non-zero deadband.
- **tests/ChangeFilter/test.cpp**: 45 host tests covering first reading, deadband boundaries, multi-slot independence, float/int types, NaN/Inf, negative values, and realistic sensor simulations.
- **examples/WeatherStation/WeatherStation.ino**: Demonstrates change-only mode with 0.5°C temperature deadband on DHT22 sensor.

#### Rules Engine (W29)
- **src/RulesEngine.h/cpp**: New component for on-device automation rules. Maps composite events from EventAggregator to automated actions (actuator Commands). Implements EventHandler so EventAggregator calls `RulesEngine::on(Event)` when a pattern matches. Fixed-size rule array (4 rules, 4 actions per rule), zero heap allocation. API: `addRule()` (2 overloads with/without payload), `addActionToRule()` (2 overloads), `removeRule()`, `cleanupRules()`.
- **tests/RulesEngine/test.cpp**: 30 host tests covering basic rule, multiple actions, rule removal, cleanup, full capacity, payload, unknown event, and edge cases.
- **examples/SmartFactoryAlarm/SmartFactoryAlarm.ino**: New example demonstrating the complete pipeline: WaterLeakSensor + DoorWindowSensor → EventAggregator AND pattern → RulesEngine → Buzzer PLAY_TONE command. Factory alarm system with automated rules for water leak and door intrusion detection.
- **src/ModestIoT.h**: Added `RulesEngine.h` to umbrella header in Core Asynchronous Engine section.

### Changed

#### Host Test Runner Alignment
- **CMakeLists.txt**: Registered `JsonParserTest` with CTest and the `run_tests` target, and added `src/BleHal.cpp` to the BLE host-test targets. The CMake/CTest path now covers the same 53 host suites as `tests/run_all.sh` and `tests/run_coverage.sh`.

#### Release Documentation Alignment
- **docs/release.md**: Expanded the pre-release checklist to verify ADR coverage, class-diagram and Doxygen alignment, public API keywords, user-story acceptance criteria, benchmark evidence, and consistent test-runner coverage.

## [1.2.1] - 2026-11-21

### Fixed

#### Compile Examples — ESP32 4.0.0 Restoration
- **.github/workflows/compile-examples.yml**: Restored ESPressif board package index initialization (`arduino-cli config init --additional-urls`), ESP32 4.0.0 version pin (`arduino-cli core install esp32:esp32@4.0.0`), and `huge_app` partition scheme (`--build-property build.partitions=huge_app --build-property upload.maximum_size=3145728`) that were lost during the v1.2.1 release merge conflict resolution. Without these changes, CI compiles against ESP32 3.3.12 which lacks the unified `BLE.h` header required by the ESP32 4.0.0 BLE API migration.

- **tests/run_coverage.sh**: Added `--exclude` patterns to `lcov --capture` to filter out GCC standard library headers (Homebrew GCC, Xcode SDK, Linux system headers) from the coverage report. Previously, system headers compiled with coverage flags appeared in the HTML report, inflating the coverage numbers with irrelevant data.
- **docs/coverage.md**: Updated coverage numbers from 89.6% to 91.5% line coverage and 86.1% to 84.4% function coverage to reflect the GCC header exclusion. Added explanation of the `--exclude` mechanism.
- **docs/quick-start.md**: Updated version references from 1.1.2 to 1.2.0 in three locations: Arduino Library Manager version text, VS Code PlatformIO `lib_deps` + download message, and CLion PlatformIO `lib_deps`.
- **CHANGELOG.md**: Updated Code Coverage Reporting section coverage number from 89.6% to 91.5% line coverage.

### Changed

#### ESP32 4.0.0 BLE API Migration
- **src/BleConnectivityDriver.h/cpp**: Migrated from ESP32 3.x BLE API (`BLEDevice.h`/`BLEServer.h`) to ESP32 4.0.0 unified `BLE.h`. All BLE API calls updated: `BLE::begin()` instead of `BLEDevice::init()`, `BLE::createServer()` returns reference instead of pointer, lambda callbacks instead of callback classes, `BLEProperty::Notify` enum instead of `BLECharacteristic::PROPERTY_NOTIFY`, and `chr.getValue(&length)` replaces `chr.getData()`/`chr.getLength()`. ESP32 4.0.0 is now the minimum supported version for BLE functionality.
- **tests/fakes/BLE.h**: Consolidated all BLE mock types (BLEProperty, BLEPermission, BLEConnInfo, BTStatus, BLECharacteristic, BLEService, BLEServer, BLEAdvertising, BLE namespace) into a single file mirroring the production `BLE.h` structure. Renamed from `BLEDevice.h` to `BLE.h` to match the original header name.
- **tests/BleConnectivityDriver/test.cpp** and **tests/BleGatewayClient/test.cpp**: Updated all BLE API usage to match ESP32 4.0.0 value-based API.
- **README.md**: Added ESP32 4.0.0 requirement note to the BLE section.
- **docs/quick-start.md**: Added ESP32 4.0.0 requirement to the hardware prerequisites.
- **.github/workflows/compile-examples.yml**: Initialized arduino-cli config with ESPressif board package index URL (`https://espressif.github.io/arduino-esp32/package_esp32_index.json`) using `arduino-cli config init --additional-urls` before installing ESP32 core 4.0.0. The default Arduino index does not include ESP32 4.0.0; the ESPressif-specific index is required. Pinned ESP32 Arduino core to version 4.0.0 (`arduino-cli core install esp32:esp32@4.0.0`) to ensure CI compiles all examples against the required BLE API version. Added `--build-property build.partitions=huge_app --build-property upload.maximum_size=3145728` to the compile command (singular `--build-property`, one per property) to use the "Huge APP" partition scheme (3 MB app / 1 MB SPIFFS), as ESP32 4.0.0 changed the default partition scheme from "no_ota" (2 MB app) to "default" (1.2 MB app / 1.5 MB SPIFFS), which caused examples to exceed the Flash limit.

#### Release Process — Documentation Alignment Step
- **docs/release.md**: Added "Documentation Alignment" section to the release protocol. Before finalizing a release, review all documentation for effects of the changes being released (e.g., ADR supersession, class diagram updates, CONTRIBUTING.md changes). Includes a review table of 11 documentation files, common triggers (API migration, dependency removal, new feature, CI changes, coverage changes), and a 5-step review process. Added to the Pre-Release Checklist and Step-by-Step guide.

#### Release Process — Benchmarks Update
- **docs/release.md**: Added `docs/benchmarks.md` to the release process as part of the version bump checklist. The benchmark table (version, date, platform) is now updated alongside the other version-managed files during each release preparation. Included in the Pre-Release Checklist, Documentation version references table, git add command, and Post-Release version bump section.

#### docs/benchmarks.md v1.2.1 Update
- **docs/benchmarks.md**: Updated version to 1.2.1, platform to ESP32 4.0.0, and added v1.2.1 column to all comparison tables. Added ESP32 4.0.0 BLE API migration data, CI-measured sketch sizes, code coverage (91.5%), and GitHub Actions Node.js 24 migration to the Framework Efficiency Claims table. Updated validation methodology to mention ESP32 4.0.0 and `huge_app` partition scheme.

#### Class Diagram — ESP32 4.0.0 BLE API Update
- **docs/class-diagram.puml**: Updated `BleConnectivityDriver` class to reflect ESP32 4.0.0 BLE API changes: member types changed from pointers to values (`BLEServer*` → `BLEServer`, `BLECharacteristic*` → `BLECharacteristic`), added missing members (`bleService`, `initialized`, `onDataReceivedHandler`), and added new methods (`handlePeerConnected`, `handlePeerDisconnected`, `disconnect`, `getSignalStrengthInDbm`, `handleDataReceived`). Title updated to v1.2.1.

#### CONTRIBUTING.md — Dependencies and Version Management Update
- **CONTRIBUTING.md**: Removed stale ArduinoJson dependency reference ("ArduinoJson ≥7.0.0, MQTT ≥2.5.3" → "MQTT ≥2.5.3 (the only external Arduino dependency; ArduinoJson was removed in v1.2.0)"). Added `docs/benchmarks.md` to Version Management section (9 version-managed files total). Updated Bug Reports section to note ESP32 Arduino core 4.0.0+ requirement for BLE support.

#### ADRs — Supersession Notes
- **docs/adrs.md**: Marked ADR-012 (ArduinoJson Retained) and ADR-021 (Golden Host Tests) as Superseded, as both were reversed by W46 (ArduinoJson removal). Added supersession notes explaining the replacement decisions. Updated ADR-016 (Dependency Hygiene) and ADR-017 (Shared Mock Harness) with Notes sections documenting the evolution (ArduinoJson removed, BLE mocks consolidated into BLE.h). Updated table of contents statuses and category summary.

#### GitHub Actions Node.js 24 Migration
- **.github/workflows/compile-examples.yml**: Updated `actions/checkout@v4` → `@v5` and `arduino/setup-arduino-cli@v1` → `@v2` to natively support Node.js 24, eliminating the deprecation warning.
- **.github/workflows/host-tests.yml**: Updated `actions/checkout@v4` → `@v5` (both jobs) and `actions/upload-artifact@v4` → `@v4.6.0` for Node.js 24 compatibility.
- **.github/workflows/lint.yml**: Updated `actions/checkout@v4` → `@v5` and `arduino/arduino-lint-action@v1` → `@v3` for Node.js 24 compatibility. Removed the `ACTIONS_RUNNER_NODE_VERSION: 24` environment variable as v3 natively supports Node.js 24.
- **.github/workflows/release.yml**: Updated `actions/checkout@v4` → `@v5` (both jobs), `actions/upload-artifact@v4` → `@v4.6.0`, `actions/download-artifact@v4` → `@v4.3.0`, and `softprops/action-gh-release@v2` → `@v3` for Node.js 24 compatibility.
- **.github/workflows/dependency-status.yml**: Updated `actions/checkout@v4` → `@v5` for Node.js 24 compatibility.

## [1.2.0] - 2026-11-20

### Fixed

- **.github/workflows/release.yml**: Doxygen logo image now displays correctly in the generated HTML. The README.md logo path (`assets/branding/logo.png`) is relative to the project root, but Doxygen outputs HTML to `docs/build/html/`. The release workflow now copies `assets/branding/logo.png` to `docs/build/html/assets/branding/` after Doxygen generation so the relative path resolves correctly.

### Added

#### Automated Release Workflow
- **.github/workflows/release.yml**: Automated release workflow triggered on version tag push (e.g., `v1.2.0`). Validation (host tests, coverage, compile examples, lint) is performed by the existing CI workflows when the release branch is pushed, ensuring all checks pass before merging to `main` and `develop`. The tag-triggered workflow assumes validation passed and focuses on generating Doxygen HTML API reference and creating a GitHub Release with changelog body and artifacts (library ZIP, Doxygen HTML ZIP). Doxygen generation runs first; the release job depends on Doxygen and uploads both the library source ZIP (following `library.json` export rules) and the Doxygen HTML ZIP as release assets.
- **docs/release.md**: Complete release process documentation covering the Git Flow Helper Plugin process (Release Start, Release Publish, manual merge, Release Finish), two-phase validation (release branch CI via existing workflows, then tag workflow for artifacts), pre-release checklist with CI verification gate, version bump instructions for all 7 version-managed files (4 core + 3 documentation), registry publishing (Arduino Library Manager auto-index, PlatformIO manual/automated), post-release steps, and troubleshooting.
- **CONTRIBUTING.md**: Updated Version Management section to document all 7 version-managed files (4 core + 3 documentation) with a note that other docs/ files contain historical version references that should not be updated during a release.

#### Code Coverage Reporting
- **tests/run_coverage.sh**: Coverage runner script that compiles all 51 test suites with gcov instrumentation (`-fprofile-arcs -ftest-coverage`), runs them, and generates an HTML coverage report using lcov's `genhtml`. Supports configurable minimum coverage threshold (default 80%) via `MIN_COVERAGE` environment variable, and optional enforcement via `ENFORCE_COVERAGE=1`. Runs without sanitizers to avoid gcov interference. Requires GCC (not Clang) and the lcov package. Includes a gcov wrapper that suppresses `.gcov` annotated source files from being written to the project root. Platform-specific files (OneWireTemperatureSensor.cpp, DhtSensor.cpp, UltrasonicSensor.cpp, LoadCellAmplifier.cpp, TelemetryBuffer.cpp, PowerManager.cpp, GatewayClient.h) are excluded from the coverage report and deleted from the build directory before `genhtml` runs, so the HTML report reflects only testable code (91.5% line coverage).
- **src/Device.cpp**: Added `LCOV_EXCL_START/END` markers to exclude FreeRTOS-specific functions from coverage: ISR handler, task creation, queue operations, command marshaling, diagnostics collection, power management, and engine stop. These ~200 lines cannot execute in host tests.
- **.github/workflows/host-tests.yml**: Added `coverage` job that runs on Ubuntu, installs lcov and bc, executes the coverage script, uploads the HTML report as a `coverage-report` artifact (14-day retention), and posts the coverage summary to the GitHub step summary.
- **.gitignore**: Added `*.gcov`, `*.gcda`, `*.gcno` to prevent accidental commits of gcov coverage artifacts.
- **docs/coverage.md**: Documentation covering local execution, CI integration, coverage threshold configuration, tool selection rationale, report interpretation, expected gaps, platform-specific file exclusions, and limitations.

#### Dependency Update Monitoring
- **.github/dependabot.yml**: Dependabot configuration for automated GitHub Actions version monitoring. Checks monthly for updates to `actions/checkout`, `actions/upload-artifact`, `arduino/arduino-lint-action`, and `arduino/setup-arduino-cli`. Opens pull requests with conventional commit prefix (`ci`) and labels (`dependencies`, `ci`) when new versions are available.
- **.github/workflows/dependency-status.yml**: Weekly workflow (Monday 09:00 UTC) that checks MQTT and ESP32 Arduino core versions via the GitHub Releases API. Compares MQTT against the minimum version in `library.properties`, updates `.badges/mqtt.json` and `.badges/esp32.json`, and commits the changes. Badges are displayed in README.md via shields.io endpoint badges. Can also be triggered manually via `workflow_dispatch`.
- **.badges/mqtt.json**: Shields.io endpoint badge JSON for MQTT library version status. Green when up-to-date, orange when a newer release is available.
- **.badges/esp32.json**: Shields.io endpoint badge JSON for ESP32 Arduino core version. Shows the latest release version (informational, since CI always installs latest).
- **README.md**: Added two dynamic shields.io badges for MQTT and ESP32 dependency status.
- **docs/dependencies.md**: Documentation listing all external dependencies (MQTT library, ESP32 Arduino core, GitHub Actions) with update processes. Dependabot handles GitHub Actions automatically; MQTT and ESP32 are monitored via the weekly Dependency Status workflow with shields.io badges.

#### Benchmark Table
- **docs/benchmarks.md**: Performance comparison table with 9 metrics comparing traditional `loop()`, Modest IoT v1.1.2, and v1.2.0. Covers Flash, RAM, latency, throughput, queue depth, stack usage, heap, serialization time, and power consumption. Values derived from source code analysis (exact constants and configuration) with a validation methodology for future hardware-measured measurements. Key findings: ~220-230 KB Flash (v1.2.0), ~40-50 KB RAM, zero heap allocation in critical path, ~30-40 KB Flash saved by ArduinoJson removal (W46), and ESP-IDF variant planned at ~180 KB (~73% reduction).
- **README.md**: Added benchmarks.md to Documentation Map and updated Future Directions to link to the published document.

#### HomeSecurityDevice Example — High-Priority Lane Demonstration
- **examples/HomeSecurityDevice/HomeSecurityDevice.ino**: Extended with MQTT gateway integration and two TelemetryPackage subclasses to demonstrate the high-priority telemetry lane (W32). `SecurityStatusTelemetryPackage` uses `enqueueTelemetryPayload()` for routine status updates (door closed, motion stopped, leak cleared). `SecurityAlertTelemetryPackage` uses `enqueueHighPriorityPayload()` for critical alerts (water leak, door opened), with `"priority": "high"` in the JSON envelope. The `on(Event)` handler clearly shows which events go to which queue.
- **tests/TelemetryPackage/test.cpp**: Added 3 golden tests (tests 16–18) for `SecurityStatusTelemetryPackage` (routine, no priority field), `SecurityAlertTelemetryPackage` with `markAsHighPriority()` (priority field present), and `SecurityAlertTelemetryPackage` without `markAsHighPriority()` (no priority field).

#### Schema Registry (W33)
- **TelemetryPackage per-package schema version**: Each TelemetryPackage subclass can declare its own schema version via `schemaVersionValue`. The `setVersionMetadata()` method now falls back to the global `Device::setTelemetrySchemaVersion()` only when the per-package version is not set, enabling safe telemetry schema evolution.
- **DiagnosticsTelemetryPackage**: Declares `static constexpr const char* SCHEMA_VERSION = "1.0"` and sets `schemaVersionValue` in the constructor.
- **Examples updated**: `SmartBandTelemetryPackage` (SmartBandMqtt), `SecurityStatusTelemetryPackage` and `SecurityAlertTelemetryPackage` (HomeSecurityDevice) now declare per-package schema versions.
- **tests/TelemetryPackage/test.cpp**: Added 2 new tests (tests 20–21): per-package schema version priority over global schema, and fallback to global schema when per-package is not set. Updated DiagnosticsTelemetryPackage golden test (test 19) to include schema version in expected JSON output.

#### Event Aggregator (W31)
- **src/EventAggregator.h/cpp**: New component for composite event pattern matching with time-windowed detection. Implements `EventHandler` to intercept events from sensors. Captures each event with its timestamp and sourceId in a fixed-size circular buffer (32 captured events, zero heap allocation). Supports up to 4 composite patterns with AND logic (all required events must occur within the time window). When a pattern matches, emits a composite event via the output handler.
- **EventAggregator::addAllMatchPattern()**: Three overloads — the original accepts event identifiers only (matches any source), the second accepts per-position source ID arrays, and the third adds a triggering condition function. Use `EventAggregator::ANY_SOURCE` for a position to match any source, or a specific pin number to require that exact source. This is essential when multiple sensors share the same event identifier (e.g., DATA_READ from LoadCellAmplifier vs. DhtSensor). All `addAllMatchPattern()` overloads use AND logic: all required events must occur within the time window.
- **EventAggregator::addAnyMatchPattern()**: Two overloads for OR logic — the first accepts event identifiers only, the second adds per-position source ID filtering. Unlike `addAllMatchPattern()` which requires all events to occur, `addAnyMatchPattern()` emits the composite event when **any one** of the listed events occurs within the time window. For example, "motion OR door opened within 10 seconds" triggers an alert when either event occurs. OR and AND patterns can coexist in the same aggregator, sharing the 4-pattern slot limit.
- **EventAggregator::PatternLogic**: Enum (`And` / `Or`) that determines the matching strategy for each pattern. `addAllMatchPattern()` sets `PatternLogic::And`, `addAnyMatchPattern()` sets `PatternLogic::Or`. The matching logic in `on(Event)` checks the pattern's logic type and applies the appropriate strategy.
- **EventAggregator::PatternCondition**: Function pointer type (`bool (*)(int compositeEventId)`) for triggering conditions. The developer defines a function that receives the composite event ID as context and checks sensor values at the moment a pattern matches (e.g., "is cargo bay empty?"). If the condition returns `false`, the composite event is suppressed even though the event identifiers matched. The compositeEventId allows a single condition function to handle multiple patterns differently. Pass `nullptr` to always emit. The condition runs on the interrupt context, so keep it short.
- **EventAggregator::ANY_SOURCE**: Public constant (value -1) for use in source ID filter arrays. Makes pattern definitions self-documenting and avoids magic numbers.
- **EventAggregator::DEVICE_SOURCE_ID**: Public constant (value 0) that is automatically attached as the `sourceId` of every composite event. Sensors use positive pin numbers as sourceId, so this constant distinguishes composite events from sensor events. Enables source-aware pattern matching in nested aggregators: the second aggregator can filter by `DEVICE_SOURCE_ID` to match only composite events from the first aggregator, not raw sensor events.
- **EventAggregator::removePattern()**: Removes a registered pattern by its composite event ID and frees the slot for reuse. Returns `true` if the pattern was found and removed, `false` if not found. After removal, the freed slot can be reused by a subsequent `addAllMatchPattern()` call. This enables dynamic rule management for the W29 Rules Engine.
- **EventAggregator::cleanupPatterns()**: Removes all registered patterns in one call so developers do not need to track and remove each pattern individually. Typically called from the Device destructor before `stopAsynchronousEngine()`. After this call, no composite events are emitted until new patterns are registered.
- **EventAggregator::setOutputHandler()**: Sets the `EventHandler` that receives composite events when patterns match.
- **examples/IntrusionDetector/IntrusionDetector.ino**: Example focused on **standard patterns** that always emit when event identifiers match within the time window. Demonstrates two composite patterns: intrusion alert (motion AND door opened within 10 seconds triggers buzzer and LED) and leak near entry (water leak AND door opened within 30 seconds triggers buzzer). Uses the basic `addAllMatchPattern()` overload without condition functions. Sensors dispatch events to the EventAggregator instead of directly to the Device, illustrating the event chaining pattern: sensors → EventAggregator → Device::on(Event). Demonstrates proper housekeeping with `cleanupPatterns()` in the destructor to remove registered patterns before stopping the asynchronous engine.
- **examples/ColdChainMonitor/ColdChainMonitor.ino**: IIoT example focused on **conditional patterns** where a triggering condition function determines whether the composite event is emitted. Demonstrates refrigerated truck cargo bay monitoring with three composite patterns: energy save (door opened AND weight change within 30 seconds, **only if** cargo bay is empty — uses `PatternCondition` to check LoadCellAmplifier weight), unauthorized access (door opened AND motion stopped within 60 seconds, standard pattern), and loading/unloading active (weight change AND door opened AND motion detected within 120 seconds, standard pattern). Uses source-aware patterns to distinguish DATA_READ from LoadCellAmplifier (pin 4) from other sensors sharing the same event identifier. Uses DoorWindowSensor, PassiveInfraredSensor, LoadCellAmplifier (hybrid scheduling), DhtSensor, RelayActuator, Buzzer, and Led. Demonstrates proper housekeeping with `cleanupPatterns()` in the destructor to remove registered patterns and clear the static condition function pointer before stopping the asynchronous engine.
- **examples/PharmaceuticalCleanRoom/PharmaceuticalCleanRoom.ino**: IIoT example focused on **nested EventAggregator chains** where composite events from one aggregator feed into another, forming a multi-level pattern detection chain. Demonstrates pharmaceutical clean room monitoring with 3 aggregator levels: Level 1 detects environmental deviations (pressure breach using AND pattern, environmental anomaly using OR pattern via `addAnyMatchPattern()`), Level 2 correlates deviations into contamination risks (pressure breach AND environmental anomaly), and Level 3 triggers batch quarantine. Uses `EventAggregator::DEVICE_SOURCE_ID` for source filtering between levels to match only composite events from upstream aggregators. Uses PthSensor (pressure, I2C), DhtSensor (temperature), GasSensor (VOC/particles), DoorWindowSensor, RelayActuator (HVAC lockdown), Buzzer, and Led. Demonstrates `removePattern()` for dynamic pattern removal and `cleanupPatterns()` on all aggregator levels in the destructor.
- **tests/EventAggregator/test.cpp**: 43 host tests covering single event patterns, two-event AND patterns within/outside time windows, three-event patterns, multiple patterns, captured event cleanup, circular buffer overflow, no patterns registered, pattern array full, invalid parameters, no output handler, reverse event order, time window boundary conditions, duplicate event identifiers, repeated pattern matches, shared events across patterns, source-aware exact match, source-aware wrong source rejection, source-aware wildcard, mixed exact and wildcard sources, two patterns with different sources on the same identifier, backward compatibility with the original API, condition function receives compositeEventId (emits), condition function returns false (suppresses), nullptr condition (always emits), condition-based sensor value check (practical ColdChainMonitor scenario), shared condition function handling multiple patterns via compositeEventId, remove existing pattern (no longer fires), remove non-existent pattern (returns false), remove and re-add pattern (slot reuse), remove middle pattern (array compaction), cleanup all patterns (removes all and allows re-registration), OR pattern single event triggers, OR pattern neither event fires, OR pattern with source filtering, OR pattern time window expiry, mixed AND and OR patterns coexisting, OR pattern array full, OR pattern remove and cleanup (slot reuse with AND pattern), nested aggregators basic chain (two aggregators chained via setOutputHandler), nested aggregators source filtering by DEVICE_SOURCE_ID (second aggregator matches only composite events, rejects sensor-source events), and nested aggregators three-level chain (three aggregators chained sequentially).

#### Remote Diagnostics (W41)
- **src/DiagnosticsTelemetryPackage.h/cpp**: New TelemetryPackage subclass that wraps `DiagnosticsSnapshot` for on-demand diagnostics telemetry. When the cloud sends a diagnostics command (commandId = 300), the device creates this package from `Device::collectDiagnostics()` and enqueues it via the standard telemetry queue. The JSON output contains all 14 health metrics (missedTicks, packetsEnqueued, highPriorityEnqueued, sendsSucceeded, freeHeapBytes, etc.) plus envelope metadata.
- **Device::handleInternalCommand(Command)**: New private method that handles framework-internal commands (diagnostics, commandId = 300) before dispatching to `handle()`. Returns `true` if consumed, `false` otherwise. This keeps `handle()` purely for developer-defined custom commands.
- **Device::handle(Command)**: Restored as a pure no-op override. Derived classes override this for their custom commands. Framework-internal commands are handled separately by `handleInternalCommand()` in `processPendingCommands()`, so the developer's `handle()` receives only custom commands.
- **Device::processPendingCommands()**: Now calls `handleInternalCommand()` first for each command. If not consumed, dispatches to `targetHandler->handle()` for developer-defined custom commands.
- **tests/TelemetryPackage/test.cpp**: Added golden test (test 19) for `DiagnosticsTelemetryPackage` verifying all 14 fields are present with correct values in the JSON output.

#### High-Priority Telemetry Lane (W32)
- **Device::enqueueHighPriorityPayload()**: Pushes a high-priority payload into a separate bounded FreeRTOS queue (4 slots). The network task checks this queue first (non-blocking) before polling the standard telemetry queue, ensuring critical alerts are transmitted before routine telemetry.
- **TelemetryPackage::markAsHighPriority()**: Marks a package as high-priority, adding `"priority": "high"` to the JSON envelope metadata for edge-side routing.
- **TelemetryPackage::isHighPriority()**: Accessor returning whether the high-priority flag is set.
- **DiagnosticsSnapshot extension**: New fields `highPriorityEnqueued`, `highPriorityDropped`, and `highPriorityQueueHighWaterMark` to monitor high-priority queue pressure and dropped alerts.

### Changed

#### Device Queue Management Refactoring
- **Device::assignEnvelopeMetadata()**: Extracted shared helper for timestamp, sequence, and version assignment, used by both `enqueueTelemetryPayload()` and `enqueueHighPriorityPayload()`.
- **Device::drainTelemetryQueue()**: Extracted static helper for queue drain-delete-null pattern in `stopAsynchronousEngine()`. Made `static` since it operates only on its parameter.

#### Examples — Destructor Safety
- **9 Device subclasses** replaced `= default` destructors with proper `stopAsynchronousEngine()` calls: BleVitalsTransmitter, ClimateDataUploader, EquipmentHealthMonitor, IndoorAirQualityDisplay, MqttTlsDevice, OtaUpdateDevice, PipeTemperatureMonitor, RemoteLedController, SmartBandMqtt. Ensures the engine stops before sensor/actuator member destruction.

#### StatusIndicator Example Refinement
- **examples/StatusIndicator/StatusIndicator.ino**: Added `start()` method for post-construction initialization (firmware version), replacing inline `Device::setFirmwareVersion()` in `setup()`. Added proper destructor calling `stopAsynchronousEngine()` before member destruction. Reorganized constants into Doxygen groups (Engine Configuration, Device Configuration, Serial Output Configuration, Hardware Configuration) and extracted firmware version as named constant. Simplified `setup()` to: serial init → construct → `start()` → log.

#### Quick Start Guide Enhancement
- **docs/quick-start.md**: Added `HomeSecurityDevice` to the Recommended Examples list with a description of the high-priority telemetry lane (`enqueueTelemetryPayload()` vs `enqueueHighPriorityPayload()`), directing users ready for advanced features to this example after completing the StatusIndicator onboarding.

#### JsonParser Framework Utility
- **src/JsonParser.h/cpp**: Native JSON parser for flat key-value payloads with zero heap allocation. Five static methods: `parseInt()`, `parseInt32()`, `parseFloat()`, `parseBool()`, and `parseString()`. Private `findJsonValue()` helper eliminates duplicated key-finding logic across all parse methods. Replaces file-scope static functions in MqttGatewayClient with a framework-wide utility accessible to developers building custom devices.
- **tests/JsonParser/test.cpp**: 20 host tests covering all five parse methods, null input handling, missing keys, buffer overflow protection, and the MQTT command format (parseInt + parseInt32).

#### MQTT QoS and Retained Messages (W34)
- **MqttGatewayClient**: Added configurable Quality of Service (QoS 0, 1, or 2) for both publish and subscribe operations, and retained message support for last-known-good telemetry. New constructor parameters `publishQos`, `subscribeQos`, and `retainedFlag` with backward-compatible defaults (QoS 0, non-retained). New setter/getter methods: `setPublishQoS()`, `getPublishQoS()`, `setSubscribeQoS()`, `getSubscribeQoS()`, `setRetained()`, `getRetained()`.
- **MqttGatewayClient**: Migrated from file-scope static JSON parser functions to `JsonParser::parseInt()` and `JsonParser::parseInt32()` for incoming MQTT command parsing.

#### TelemetryWriter Abstraction (W46)
- **src/TelemetryWriter.h**: Abstract interface for telemetry field serialization with pure virtual `field()` overloads for `int32_t`, `float`, `bool`, and `const char*`. Decouples telemetry packages from the JSON serialization format, enabling future format writers (CBOR, MessagePack, binary).
- **src/JsonTelemetryWriter.h/cpp**: Native `snprintf`-based JSON writer implementation using a 512-byte fixed stack buffer. Zero heap allocation per serialization, automatic comma handling, buffer overflow detection, and string escaping for special characters.
- **TelemetryPackage::serializeToBuffer()**: Single-call serialization pipeline that encapsulates envelope metadata, data fields, finalization, overflow check, and memcpy. Replaces the 6-step `JsonTelemetryWriter` manual sequence in each gateway client.

#### GasSensor Enum-to-String Utilities
- **GasSensor::gasTypeName()**: Static method returning human-readable names for all 11 `GasType` enum values (LPG, CH4, CO, Alcohol, Propane, H2, Smoke, NH3, Benzene, Toluene, Acetone).
- **GasSensor::operatingModeName()**: Static method returning display names for all 3 `OperatingMode` enum values (RAW, CALIBRATING, ACCURATE).

#### ArduinoJson Dependency Removed (W46)
- **TelemetryPackage.h**: Replaced `serialize(JsonDocument&)` with `write(TelemetryWriter&)` pure virtual method. Removed `toDocument()` method, simplified `toJsonString()` to use `JsonTelemetryWriter`. Eliminated `JsonDocument` type from the public API.
- **MqttGatewayClient.cpp**: Replaced `JsonDocument` with `serializeToBuffer()` for telemetry serialization. Replaced `deserializeJson()` with `JsonParser::parseInt()`/`JsonParser::parseInt32()` for command extraction. Removed `#include <ArduinoJson.h>`.
- **BleGatewayClient.cpp**: Replaced `JsonDocument` with `serializeToBuffer()` for telemetry serialization. Removed `#include <ArduinoJson.h>`.
- **HttpGatewayClient.cpp**: Replaced `JsonDocument` with `serializeToBuffer()` for telemetry serialization. Removed `#include <ArduinoJson.h>`.
- **library.properties**: Removed `ArduinoJson >=7.0.0` from `depends=`. Only MQTT >=2.5.3 remains as an external dependency.
- **library.json**: Removed `ArduinoJson >=7.0.0` from dependencies. Only MQTT >=2.5.3 remains.

#### API Improvements
- **GatewayClient.h**: Renamed parameter `abstractTelemetryPayload` to `telemetryPackage` in `sendTelemetryRecord()` declaration.
- **MqttGatewayClient.h/cpp**: Fixed `mqttMessageCallback` signature from `const String&` to `String&` to match MQTT Things library callback typedef.
- **TelemetryWriter/JsonTelemetryWriter**: Parameter naming convention `v` → `value` across all `field()` overloads, with "The [description]" Doxygen format.

#### Examples Migrated
- **SmartBandMqtt, BleVitalsTransmitter, AirQualityMonitor, CropMonitoringStation, ClimateDataUploader, MqttTlsDevice**: All 6 examples with TelemetryPackage subclasses migrated from `serialize(JsonDocument&)` to `write(TelemetryWriter&)`. Replaced `doc["key"] = value` with `writer.field("key", value)`.
- **Telemetry field type consistency**: Changed all `int` member variables in TelemetryPackage subclasses to `int32_t` to match `TelemetryWriter::field()` overloads and avoid platform-dependent ambiguity (where `int` differs from `int32_t` on some architectures like x86_64 Linux). Affected examples: **SmartBandMqtt** (`heartBeatsPerMinute`), **BleVitalsTransmitter** (`heartBeatsPerMinute`), **AirQualityMonitor** (`operatingMode`), **CropMonitoringStation** (`soilMoisture`). Developers using these examples as templates should update any custom `int` fields to `int32_t` when upgrading.
- **AirQualityMonitor**: Replaced custom `getGasTypeName()` function with `GasSensor::gasTypeName()`. Replaced hardcoded operating mode strings with `GasSensor::operatingModeName()`.

#### Tests Migrated
- **7 TelemetryPackage test subclasses** across 5 test files migrated to `write(TelemetryWriter&)` API.
- **15 golden tests** rewritten for insertion-order JSON output (envelope metadata fields first, then data fields).
- **tests/fakes/ArduinoJson.h** (253 lines) deleted. Replaced with `tests/fakes/TelemetryWriter.h` simple mock.

### Changed

#### CI Workflow — Coverage Job
- **.github/workflows/host-tests.yml**: Added a separate `coverage` job alongside the existing `host-tests` matrix job. The coverage job runs on Ubuntu only (gcov requires GCC), installs lcov and bc, and generates an HTML coverage report. The existing host-tests job continues to run with sanitizers on both Ubuntu and macOS, unchanged.

### Removed

- **ArduinoJson dependency**: Eliminated ~30-40 KB Flash usage and per-serialization heap allocation. The framework now has only one external dependency (MQTT >=2.5.3).

## [1.1.2] - 2026-11-17

### Added

#### PlatformIO Support
- **library.json**: PlatformIO Registry manifest for `lib_deps` installation. Includes name, version, dependencies (ArduinoJson >=7.0.0, MQTT >=2.5.3), frameworks (`arduino`), platforms (`espressif32`), keywords, author, license, and repository URL. Enables dual registry support alongside Arduino Library Manager.

#### Documentation
- **docs/quick-start.md**: Step-by-step onboarding guide with two parallel routes — Simulation (Wokwi, no hardware required) and Hardware (ESP32 board with three toolchain paths: Arduino IDE, VS Code with PlatformIO, CLion with ESP BSP). Covers prerequisites, installation, first project with StatusIndicator example, wiring, upload, and serial output verification.
- **docs/troubleshooting.md**: Comprehensive troubleshooting reference covering 10 issue categories: serial output, board detection, upload failures, Wi-Fi, BLE, MQTT, memory (stack/heap), sensors, scheduler, and telemetry queue. Each section uses symptom-cause-solution format with diagnostic code examples.
- **docs/migration.md**: Step-by-step migration guide with 5 patterns: `delay()` → events, `millis()` → scheduler, blocking sensors → non-blocking, globals → Device mediator, and monolithic `loop()` → separated concerns. Each pattern includes before/after code examples and a migration checklist.

### Changed

#### Documentation Structure
- **docs/improvements.md**: Pruned from internal planning document to adopter-facing summary (~210 lines). Removed interdependency graph, detailed implementation paths, and priority tables. Kept comparison tables, themed improvement summaries, and "deliberately out of scope" section.
- **docs/evolution.md**: Minor pruning of outdated content — removed W2 dependency inventory table and replaced W18 deferred code snippets with "superseded by W46" cross-reference.
- **docs/vision.md**: Moved to private storage (`.junie/private/`) to protect speculative Edge Framework details and timeline commitments from becoming public liabilities.
- **README.md**: Added Quick Start, Troubleshooting Guide, and Migration Guide rows to the Documentation table. Removed `docs/vision.md` reference.

## [1.1.1] - 2026-11-16

### Changed

#### Examples
- **WeatherStation**: Added adaptive power management — starts in `PowerMode::Periodic` and switches to `PowerMode::DeepSleep` when low battery is detected, with RTC-persisted low-battery state across reboots.
- **ClimateDataUploader**: Added `BearerTokenParser` utility class for isolated token extraction, improved error handling in `start()` method with TelemetryBuffer initialization check and gateway client cleanup on token failure.
- **All examples**: Added `Device::setFirmwareVersion()` with realistic manufacturer-style model numbers and log prefix constants for consistent serial output across all 23 examples.

### Added

#### Community Standards
- **ACCESSIBILITY.md**: Accessibility statement, reporting guidance, and known limitations following W3C and Open Source Guides best practices.
- **CODE_OF_CONDUCT.md**: Contributor Covenant Code of Conduct v2.0 with GitHub issue-based enforcement.
- **SECURITY.md**: Security policy and vulnerability reporting process with realistic response times for a solo-maintained project.
- **.github/ISSUE_TEMPLATE/**: Standardized issue templates — bug report, feature request, and accessibility report.
- **.github/pull-request-template.md**: Standardized PR template with pre-submission checklist from CONTRIBUTING.md.
- **CONTRIBUTING.md**: Updated Code of Conduct link to local `CODE_OF_CONDUCT.md` file.
- **README.md**: Added Project Standards section linking to all community standards files.

#### CI Workflows
- All three workflows (host-tests, compile-examples, lint) now trigger on `feature/*` branches for early error detection on feature branches.

#### Testing — 11 New Test Suites (36 → 47 total)
- **Led test**: Digital LED on/off/toggle commands, state tracking, parent propagation
- **PassiveInfraredSensor test**: PIR motion detection, motion started/stopped events, propagation suppression
- **PulseSensor test**: Heart rate detection from analog signal, moving average filter, threshold events
- **Hd44780Driver test**: HD44780 4-bit I²C protocol, initialization sequence, command/data writes
- **Ssd1306Driver test**: SSD1306 I²C protocol, display initialization, frame buffer commands
- **WiFiConnectivityDriver test**: Wi-Fi STA connection, reconnection retry, status enumeration, signal strength
- **BmeEnvironmentalSensor test**: Bosch BME280/BME680 compensation formulas, calibration data parsing, shared base class
- **UltrasonicSensor test**: HC-SR04 distance measurement, trigger/echo timing, change detection
- **LoadCellAmplifier test**: HX711 load cell amplifier, weight calculation, tare, power down/up cycle
- **GeolocationSensor test**: GPS NMEA parsing, GGA/RMC sentences, coordinate conversion, location change detection
- **Device test**: Device base class, engine initialization, scheduler integration, telemetry pipeline
- Added `HardwareSerial` fake class to `tests/fakes/Arduino.h` with `feed()`, `clear()`, `read()`, `available()`, and `peek()` methods for serial sensor testing
- Added `SERIAL_8N1` constant to `tests/fakes/Arduino.h` for GPS serial configuration
- Created `tests/fakes/HardwareSerial.h` stub for `GeolocationSensor.h` include compatibility

### Fixed

- **GeolocationSensor**: Restored `transmitGpioPin` field and `getTransmitGpioPin()` getter that identify the UART TX GPIO pin for event source identification; previously removed due to `-Wunused-private-field` warning
- **EngineConfig test directory**: Renamed from `tests/EngineConfig/` to `tests/EngineConfiguration/` to match the actual struct name `EngineConfiguration`
- **LoadCellAmplifier test**: Fixed infinite loop in power down/up test by setting `fakeDigitalReadValue = LOW` before `tare()` call to simulate HX711 data-ready state
- **CMakeLists.txt**: Added `CMAKE_RUNTIME_OUTPUT_DIRECTORY`, `CMAKE_ARCHIVE_OUTPUT_DIRECTORY`, and `CMAKE_LIBRARY_OUTPUT_DIRECTORY` settings to organize build artifacts within the build folder structure
- **CMakeLists.txt**: Updated stale references from `test_EngineConfig` to `test_EngineConfiguration` (target name, source path, `add_test` name, `run_tests` DEPENDS list)
- **tests/run_all.sh**: Added missing test suites (PowerManager, TelemetryBuffer, OtaUpdateHandler, GeolocationSensor) that existed as test directories and CMake targets but were never executed by the runner

### Project Structure

- **Build folder consolidation**: Consolidated all build artifacts under single `build/` directory with subdirectories (`build/arduino/`, `build/test/`) instead of separate `cmake-build-*` directories at root level
- **.gitignore cleanup**: Removed redundant `/cmake-build-debug/`, `/cmake-build-arduino/`, `/cmake-build-test/` lines; kept single `/build/` entry covering all build output
- **Logo optimization**: Resized `assets/branding/logo.png` from 756×707 (589 KB) to 214×200 (64 KB), rendered at 100px height in README per Yegor256 "Elegant READMEs" guideline — logo is a subtle branding accent, not the dominant visual
- **README.md**: Updated logo `<img>` tag from `width="400" height="374"` to `height="100"` only, letting browser scale width proportionally

### Documentation

- Updated test count from 36 to 47 in README.md, docs/improvements.md, docs/user-stories.md, docs/vision.md, docs/adrs.md, and docs/doxygen-mainpage.md
- Added all 11 new test suite entries to README.md Testing table
- Verified 51 source headers and 23 examples counts are consistent across all documentation
- Updated README.md Future Directions section to remove outdated v1.1.0 release notes, as the project is now at v1.1.1
- Updated docs/vision.md Current Status section to include v1.1.1 release
- Updated docs/Doxyfile `PROJECT_NUMBER` to 1.1.1 and the version in docs/doxygen-mainpage.md to reflect v1.1.1
- Updated SECURITY.md supported versions table to support only the latest version (1.1.1), dropping 1.0.0 and 1.1.0 — standard practice for solo-maintained projects

## [1.1.0] - 2026-11-15

### Added

#### Core Framework

- **Firmware version in telemetry** (W27): Optional `schemaVersion` and `firmwareVersion` fields in telemetry envelope metadata. Set via `Device::setFirmwareVersion()` and `Device::setTelemetrySchemaVersion()`. Fields are omitted from JSON output when not set (zero overhead).
- **Power manager & battery monitoring** (W26): `PowerManager` singleton for battery voltage sensing via ADC with configurable voltage divider ratio, battery level percentage calculation, and low-battery threshold alerts.
- **Telemetry buffering with LittleFS** (W25): `TelemetryBuffer` for offline persistence when network is unavailable. Failed sends are stored as JSON files in LittleFS with FIFO eviction and replay. Uses monotonic index strategy — no O(n) file shifting, reducing Flash wear and improving performance. Added `onEviction()` callback for monitoring evictions, `getMaxPacketsCount()` getter, and unit-in-name convention for parameters.
- **OTA update support** (W28): `OtaUpdateHandler` for Over-The-Air firmware updates via Wi-Fi. Wraps ArduinoOTA with hostname configuration, password protection, and progress/error callbacks. Added `OtaStartCallback`/`OtaEndCallback` type aliases, `getHostname()` getter, and clarified `setPassword()` timing.

### Testing

- 36 host test suites covering all sensors, actuators, scheduler, MQTT, BLE, HTTP, telemetry, and new v1.1.0 components
- **TelemetryBuffer test**: 22 tests covering initialization, store, retrieve (FIFO), capacity eviction, eviction callback, getMaxPacketsCount(), and constants
- **PowerManager test**: 18 tests covering initialization, voltage calculation, battery level, low-battery detection, custom thresholds, and edge cases
- **OtaUpdateHandler test**: 21 tests covering initialization, status tracking, all callback type aliases (OtaProgressCallback, OtaErrorCallback, OtaStartCallback, OtaEndCallback), getHostname(), re-initialization safety, and edge cases
- **TelemetryPackage firmware version tests**: 5 new tests for optional schemaVersion and firmwareVersion fields in telemetry envelope metadata

### Documentation

- Updated README.md with Arduino Library Manager badge, installation instructions, and new component documentation (PowerManager, TelemetryBuffer, OtaUpdateHandler, firmware version)
- Updated class diagram (PlantUML) to cover all 51 source headers including new v1.1.0 components
- Updated `keywords.txt` with all new component keywords (PowerManager, TelemetryBuffer, OtaUpdateHandler, and related methods and types)
- Updated `docs/improvements.md` with W25–W28 marked Complete and detailed design sections
- Updated `docs/vision.md` with v1.1.0 features listed as released
- **Examples updated**: `WeatherStation` extended with `PowerManager` for battery monitoring. `ClimateDataUploader` extended with `TelemetryBuffer` for offline persistence. New `OtaUpdateDevice` example demonstrates OTA firmware updates with hostname, password, and all callback types.
- Git Flow workflow adopted: `main` holds releases, `develop` is the integration branch, feature branches merge into `develop`

## [1.0.0] - 2026-11-10

### Milestone

- **Arduino Library Manager Approval** (2026-11-14): The Modest IoT Nano Framework has been officially approved by Arduino and is now available in the Arduino Library Manager for easy installation directly from the Arduino IDE.

### Added

#### Core Framework
- Event-driven asynchronous IoT framework for ESP32
- Hardware timer-driven sampling scheduler with round-robin dispatch
- Two-task architecture: HardwareWorker (sampler) and NetworkWorker (network)
- Thread-safe communication via FreeRTOS queues and notification bits
- DiagnosticsSnapshot for runtime monitoring (heap, stack, uptime)
- **ConfigurationStore**: Persistent key-value configuration using ESP32 NVS (`Preferences`) with namespace-based isolation, type-safe getters/setters (string, int, unsigned long, float, bool), default fallbacks, read-only mode, and schema validation (containsKey, removeKey, clearNamespace)

#### Sensors (18 total)
- **DhtSensor**: Native DHT11/DHT22 single-wire protocol implementation
- **UltrasonicSensor**: HC-SR04 with interrupt-driven echo capture (no pulseIn blocking)
- **LoadCellAmplifier**: HX711 with interrupt-driven data-ready detection
- **PulseSensor**: Heart rate monitoring with moving average filter
- **GasSensor**: MQ-series gas sensors with temperature compensation
- **DigitalLightIntensitySensor**: BH1750 I²C light sensor
- **PassiveInfraredSensor**: PIR motion detection with interrupt-driven operation
- **Button**: Interrupt-driven button with debouncing
- **RfidSensor**: MFRC522 RFID reader with SPI interface
- **GeolocationSensor**: GPS/NMEA parsing
- **PthSensor**: BME280 I²C sensor (temperature, humidity, pressure, altitude)
- **SoilMoistureSensor**: Analog soil moisture with epsilon-based change detection
- **WaterFlowSensor**: YF-S201 hybrid sensor (interrupt + periodic)
- **WaterLeakSensor**: YL-83/FR-101 water leak detection
- **DoorWindowSensor**: A313/MY-103LY magnetic reed switch detection
- **OneWireTemperatureSensor**: DS18B20 1-Wire digital temperature sensor
- **EnvironmentalGasSensor**: BME680 I²C sensor (temperature, humidity, pressure, gas resistance)
- **BmeEnvironmentalSensor**: Abstract base class for Bosch BME280/BME680 compensation formulas

#### Actuators (7 total)
- **Led**: Digital output with on/off/toggle commands
- **RgbLed**: RGB LED with color mixing
- **ServoMotor**: Native LEDC PWM servo control (no ESP32Servo dependency)
- **Buzzer**: Tone generation with frequency/duration buffering
- **CharacterLcdDisplay**: HD44780 I²C LCD via native Hd44780Driver
- **RelayActuator**: Digital relay control with on/off/toggle commands
- **OledDisplay**: SSD1306 OLED display (128x64) via native Ssd1306Driver

#### Connectivity
- **MqttGatewayClient**: MQTT client using MQTT Things (256dpi/arduino-mqtt), replaced deprecated PubSubClient
- **HttpGatewayClient**: HTTP telemetry client with authentication, statistics, enum-based HTTP methods (`HttpMethod::Get/Post/Put/Patch/Delete`) and headers (`HTTP_HEADER_CONTENT_TYPE`, `HTTP_HEADER_AUTHORIZATION`), fixed-size buffer, response status code reporting, `sendRequest()` for general HTTP requests, `getResponseBody()` for response body capture, and `setServiceEndpointUrl()` for dynamic endpoint switching
- **GatewayClient**: Added `setServiceEndpointUrl()` method to allow switching the target endpoint URL at runtime
- **BleConnectivityDriver**: BLE NUS connectivity driver with disconnect support; RSSI reporting returns 0 (ESP32 BLE server API does not expose RSSI)
- **BleGatewayClient**: BLE NUS gateway client for serialized telemetry payloads. JSON lines framing, fixed-size 512-byte buffer, statistics tracking, and service/loop for advertising restart.
- **WiFiConnectivityDriver**: Wi-Fi connection management with status enumeration, disconnect, IP address reporting, signal strength (RSSI), connection timeout, and `createSecureSocket()` builder method for TLS/SSL socket creation with optional CA certificate pinning
- **Ssd1306Driver**: Native SSD1306 I²C protocol driver for OLED displays
- **Hd44780Driver**: Native HD44780 I²C protocol driver for LCD displays

#### Power Management
- **Tickless Scheduling**: One-shot timer with `ticksUntilNextDue()` for optimal sleep
- **Light Sleep**: ESP32 light sleep integration via `enterLightSleep()`
- **Deep Sleep**: ESP32 deep sleep with RTC memory survival and wake-reason reporting

#### Command System
- Cloud-to-device MQTT subscribe with JSON command parsing
- Thread-safe command queue for cross-task command delivery
- CommandHandler pattern for actuator command propagation
- **Command payload support** (W23): Added optional `int32_t payload` to `Command` value object for parameterized commands (e.g., angle, brightness, frequency)
- **ServoMotor**: New `DRIVE_TO_ANGLE_COMMAND` (153) drives servo to payload angle directly; `validateOrAdjustPhysicalAngle()` static method centralizes angle clamping (0–180°) used by `executeCommand`, `setTargetAngleBufferInDegrees`, and `writeAngle`
- **RgbLed**: New `ADJUST_BRIGHTNESS_COMMAND` (304) scales active color by payload/255; `adjustColorSetIntensity()` public method scales all channels via `adjustColorChannelIntensity()` static helper
- **Buzzer**: New `PLAY_FREQUENCY_COMMAND` (253) assigns payload as buffered frequency, then plays using buffered duration via `playBufferedTone()` — consistent with the assign-then-play pattern

### Changed

#### Dependency Updates
- **Removed**: PubSubClient (deprecated) → replaced with MQTT Things (>=2.5.3)
- **Removed**: ESP32Servo → native LEDC peripheral in ServoMotor
- **Removed**: LiquidCrystal_I2C → native HD44780 I²C protocol via Hd44780Driver
- **Removed**: DHT sensor library → native single-wire protocol in DhtSensor
- **Removed**: Adafruit Unified Sensor (unused)
- **Retained**: ArduinoJson (>=7.0.0) - no viable embedded alternative

#### Performance Improvements
- LoadCellAmplifier: Eliminated 100ms busy-wait via interrupt-driven data-ready (W14)
- UltrasonicSensor: Eliminated 30ms pulseIn() blocking via interrupt-driven echo (W14)
- Button: Zero-latency press detection via GPIO interrupt (W13)
- PassiveInfraredSensor: Zero-latency motion detection via GPIO interrupt (W13)
- WaterFlowSensor: Hybrid interrupt + periodic scheduling for YF-S201 pulse counting (W13)

#### Refactoring
- BmeEnvironmentalSensor: Extracted shared Bosch BME280/BME680 compensation formulas into abstract base class, eliminating ~200 lines of duplicated code between PthSensor and EnvironmentalGasSensor; moved constructor to protected to enforce abstract class semantics at compile time
- Hd44780Driver: Extracted HD44780 I²C protocol from CharacterLcdDisplay into standalone driver class
- Ssd1306Driver: Extracted SSD1306 I²C protocol from OledDisplay into standalone driver class

#### Examples
- **MqttTlsDevice**: MQTT over TLS example using `WiFiConnectivityDriver::createSecureSocket()` builder method; demonstrates encrypted telemetry with certificate options and memory overhead guidance
- Replaced banner-style comments (`// ---`) with Doxygen `@name` groups across all 22 examples for consistency
- Eliminated magic numbers in all examples: added `SERIAL_BAUD_RATE` (115200) and `MAIN_LOOP_DELAY_IN_MILLISECONDS` (60000) named constants
- Replaced `#define` pin assignments with `static const` variables where appropriate (HomeSecurityDevice, RfidAccessController)
- Added named constants for sampling intervals, queue depths, debounce times, and thresholds (AirConditioningDevice, AirQualityMonitor, HomeSecurityDevice)
- Moved `#define` constants to proper locations with Doxygen comments (ClimateDataUploader)
- RemoteLedController: Updated MQTT callback to parse JSON payloads `{"command": id, "payload": value}` and demonstrate `ADJUST_BRIGHTNESS_COMMAND`
- **Naming convention audit**: Standardized all 22 examples — replaced `_MS` suffix with `_IN_MILLISECONDS` (AirConditioningDevice, AirQualityMonitor, PipeTemperatureMonitor), replaced `#define` with `static const` for numeric constants (8 examples), standardized connectivity driver variable to `transportDriver` (7 examples), gateway client variable to `gatewayClient` (7 examples), and device application variable to `{name}Application` (7 examples)
- **JSON_KEY constants for telemetry**: Added `JSON_KEY_*` constants to all examples with telemetry serialization (AirQualityMonitor, CropMonitoringStation, MqttTlsDevice, SmartBandMqtt) and to `MqttGatewayClient` (`JSON_KEY_COMMAND_IDENTIFIER`, `JSON_KEY_COMMAND_PAYLOAD`) — eliminating magic strings in JSON serialization and parsing
- **Examples onboarding quality improvements**: Added "Modest IoT Nano Framework aspects illustrated" section to all 14 examples that lacked it (TogglableLedDevice, SmartBandMqtt, AirConditioningDevice, AirQualityMonitor, CropMonitoringStation, DriverAssistantDevice, HomeSecurityDevice, OutdoorSecurityLightController, PerimeterMonitor, RfidAccessController, SmartGreenhouseDevice, SmartScaleDevice, WaterFlowMonitor, WeatherStation); standardized Doxygen file headers with grounded real-world device purposes; added `@runs_on{sampler}` tags to all `on()` and `handle()` methods; standardized application instance variable naming to `{name}Application` pattern; fixed ClimateDataUploader JSON_KEY placement (moved inside `@name` group after includes)

#### Documentation
- **ConfigurationStore** documented in CHANGELOG.md Core Framework section with full API description
- **Secure Communication** section in README.md: documents MQTT over TLS (port 8883) and HTTP over TLS with `WiFiClientSecure`, certificate options table, and memory overhead guidance
- Comprehensive documentation audit aligning all docs (README, vision, improvements, CHANGELOG) with actual codebase capabilities
- Added BmeEnvironmentalSensor documentation across all documentation files
- Added Gateway Client Enhancements section documenting BleGatewayClient, HttpGatewayClient, WiFiConnectivityDriver, and BleConnectivityDriver
- Corrected test suite count from 26 to 27, then to 28, and finally to 29 host test suites
- Updated Tier 4 status from "Pending" to "Complete" in improvements tracking
- Removed DHT sensor library from README dependencies (replaced with native implementation)
- Fixed source header count from 47 to 48
- Added Pre-Release Readiness Assessment (W20–W29) to vision.md and improvements.md with blocking and deferred items
- Updated improvements.md comparison table reflecting current capabilities and planned features
- Complete rewrite of keywords.txt (276 → 419 lines) with all 46 source headers, drivers, methods, and nested types
- Enhanced Doxygen documentation: mainpage with key features and architecture overview, 5 new subgroup sections, and wildcard build directory exclusion
- Example enhancement plan: renamed ClassicBlinker → StatusIndicator, HttpTelemetryDemo → ClimateDataUploader; added 5 new examples (BleVitalsTransmitter, RemoteLedController, IndoorAirQualityDisplay, PipeTemperatureMonitor, EquipmentHealthMonitor) with grounded real-world purposes and framework aspects illustrated sections
- Fixed class diagram: marked BmeEnvironmentalSensor as abstract; moved Ssd1306Driver and OledDisplay from Sensors to Actuators package
- Fixed ADR count in adrs.md overview from 29 to 30
- Added new command identifiers to keywords.txt: `DRIVE_TO_ANGLE_COMMAND_IDENTIFIER`, `ADJUST_BRIGHTNESS_COMMAND_IDENTIFIER`, `PLAY_FREQUENCY_COMMAND_IDENTIFIER`
- Updated README.md: Command description now mentions `int32_t` payload, Identifier Registry expanded with payload-based commands, test suites table added `HttpGatewayClient` and `Buzzer`, Future Directions marked W23 complete
- Updated vision.md: Pre-Release tier status shows W20–W24 complete; source header count updated to 48, test suite count updated to 33
- Updated improvements.md: W20–W24 marked complete, comparison table updated, test counts updated to 33
- Updated keywords.txt: Added ConfigurationStore class and all public methods
- Updated README.md: Added ConfigurationStore to Components section, updated Future Directions, updated last updated date
- Updated README.md: Added Secure Communication section with MQTT/HTTP TLS examples, certificate options table, and MqttTlsDevice reference; example count updated to 22; Future Directions marked W22 complete
- Updated README.md: Secure Communication section now shows `createSecureSocket()` as the recommended TLS pattern; MqttTlsDevice example updated to use the builder method
- Updated keywords.txt: Added `createSecureSocket` to connectivity drivers section
- Updated vision.md: W24 marked complete in Pre-Release tier status

### Examples (22 total)
- **MqttTlsDevice**: Secure environmental monitor with encrypted MQTT (TLS) using `createSecureSocket()` builder method
- **SmartGreenhouseDevice**: Updated servo control from two-step `setTargetAngleBufferInDegrees` + `DRIVE_TO_BUFFERED_ANGLE_COMMAND` to single `DRIVE_TO_ANGLE_COMMAND` with payload angle
- **HomeSecurityDevice**: Added missing `#include <Arduino.h>` for consistency with other examples
- StatusIndicator (renamed from ClassicBlinker), TogglableLedDevice, SmartBandMqtt, AirConditioningDevice
- AirQualityMonitor, DriverAssistantDevice, SmartScaleDevice, PerimeterMonitor
- OutdoorSecurityLightController, RfidAccessController, SmartGreenhouseDevice
- WaterFlowMonitor, HomeSecurityDevice, CropMonitoringStation, WeatherStation
- ClimateDataUploader (renamed from HttpTelemetryDemo)
- **BleVitalsTransmitter**: BLE wearable fitness band with heart rate and temperature via BLE NUS
- **RemoteLedController**: MQTT-controlled RGB lamp with cloud-to-device commands via `enqueueCommand()`
- **IndoorAirQualityDisplay**: BME680 air quality monitor with OLED display and VOC bar graph
- **PipeTemperatureMonitor**: DS18B20 pipe freeze alarm with RGB LED and buzzer
- **EquipmentHealthMonitor**: Industrial equipment health dashboard with `ModestLog` and `diagnostics()`

### Testing
- 33 host test suites covering all sensors, actuators, scheduler, MQTT, BLE, HTTP, and telemetry
- **TimeSynchronizationDriver test**: 8 tests covering NTP initialization, timestamp fallback, sync status, RTC save/restore, and full sync cycle simulation
- **GasSensor test**: 32 tests covering constructor, static methods, calibration, all operating modes, PPM estimation, and event handling
- **Button test**: 14 tests covering debounce logic, press detection, timing, and event emission
- **WeatherStation example**: Updated with NTP initialization and RTC time restore for deep-sleep time persistence
- **HttpGatewayClient test**: HTTP methods (GET/POST/PUT/DELETE), auth headers, response body handling, statistics tracking
- **Fake HTTPClient.h**: Mock HTTP client for host testing with configurable responses
- **Command payload tests** (W23): 6 new tests in CommandMarshaling suite for payload construction, equality, CommandEntry carry-through, and negative values
- **ServoMotor payload tests**: 6 tests for `DRIVE_TO_ANGLE_COMMAND` with payload angle and `validateOrAdjustPhysicalAngle()` static method
- **RgbLed payload tests**: 5 tests for `ADJUST_BRIGHTNESS_COMMAND` and `adjustColorSetIntensity()` direct method call
- **Buzzer test**: 10 new tests covering all commands (TURN_ON, TURN_OFF, PLAY_TONE, PLAY_FREQUENCY) with tone/noTone mock
- **ConfigurationStore test**: 84 tests covering namespace isolation, type-safe getters/setters, default fallbacks, read-only mode, schema validation, setValue() overloads, and error handling
- CI workflows: host tests, ESP32 compilation, linting
- AddressSanitizer and UndefinedBehaviorSanitizer enabled in tests

### License
- **MIT → Apache 2.0**: Replaced MIT License with Apache License 2.0 for explicit trademark protection (prevents "Modest IoT" rebranding), explicit patent grant, mandatory change documentation, and NOTICE file requirement
- **NOTICE file**: Created `NOTICE` file with author attribution that must be preserved in all distributions
- **Copyright headers**: Added `@copyright (c) 2025-2026 Angel Velasquez` and `@license Apache-2.0` to all 86 source files (48 headers + 38 implementations)
- **library.properties**: Added `license=Apache-2.0` field for Arduino Library Manager

### Documentation
- 30 Architecture Decision Records (ADRs)
- Doxygen documentation with API navigation tree, key features section, and `@runs_on` threading tags
- Class diagram (PlantUML) covering all 48 source headers
- User stories and improvement tracking with pre-release readiness assessment (W20–W29)
- `keywords.txt` comprehensive rewrite: 468 lines with all 48 source headers, drivers, methods, and nested types

### Technical Details
- ESP32 Arduino core 3.x compatible
- FreeRTOS-based task scheduling
- C++17 standard
- Zero magic numbers in framework source - all constants use full-word suffixes (_IN_HERTZ, _IN_MILLISECONDS, _IN_MICROSECONDS)
- Examples follow the same convention: all serial baud rates, loop delays, and timing values are named constants
