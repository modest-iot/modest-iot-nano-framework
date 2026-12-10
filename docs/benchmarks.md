# Modest IoT Nano Framework — Benchmark Table

**Historical resource-estimate baseline**: v1.3.0<br>
**Releases compared**: v2.0.0 and v2.1.0<br>
**Baseline date**: 2026-11-27<br>
**v2.0.0 release validation record**: 2026-12-01<br>
**v2.1.0 release-branch validation record**: 2026-12-09<br>
**Platform**: ESP32 (Arduino core 4.0.0)  
**Methodology**: Source/configuration analysis, current example-source counts, compiler-reported v2.0.0 and v2.1.0 builds for three reference sketches, and host-test/example-build results. Runtime performance, free heap after startup, and power were not measured on target hardware.

> **Note**: This table combines source-derived configuration values, compiler-reported sketch build sizes, and documented validation evidence; it is not a physical-device performance benchmark. Host tests validate functional behavior but do not measure ESP32 timing or runtime heap. Historical v1.3.0 estimates are retained for context and are not controlled release comparisons. The v2.0.0 and v2.1.0 build figures are whole-sketch results; physical latency, runtime heap, boot, and power measurements remain unavailable.

---

## 1. Resource Usage

### Flash Memory

| Metric | Traditional `loop()` | Modest IoT v1.1.2 | Modest IoT v1.2.0 | Modest IoT v1.3.0 | Modest IoT v2.0.0 | Modest IoT v2.1.0 | Notes |
|--------|---------------------|-------------------|-------------------|-------------------|-------------------|-------------------|-------|
| **Framework code in isolation** | ~0 KB (no framework) | ~250 KB | ~220-230 KB | ~220-230 KB | Not isolated | Not isolated | Compiled sketch images include linked framework code, sketch, core, and dependencies |
| **ArduinoJson dependency** | N/A | ~30-40 KB | **0 KB** | **0 KB** | **0 KB** | **0 KB** | Removed in v1.2.0 (W46) and remains absent |
| **External Arduino library dependencies** | Board package only | MQTT + ArduinoJson | MQTT 2.5.3 | MQTT 2.5.3 | MQTT ≥2.6.0 | MQTT ≥2.6.0 | ESP32 Arduino core is a platform package; v2.0.0 build measurements used MQTT 2.5.3 |
| **ESP32 Arduino core** | 3.x | 3.x | 3.x | **3.x and 4.x** | **3.x and 4.x build matrix** | **3.x and 4.x build matrix** | Build-matrix evidence, not a size measurement |
| **Reference sketch flash use** | N/A | ~680 KB | ~650-660 KB | ~650-660 KB | **1,056,793–1,656,812 B** | **1,094,044–1,662,248 B** | Three whole-sketch builds per release; exact results below; not framework-only size |
| **ESP-IDF variant** | N/A | N/A | ~180 KB (projection) | ~180 KB (projection) | Not supported | Not supported | Native ESP-IDF support is outside both release scopes |

**Key finding**: v1.2.0 eliminated ArduinoJson (historically estimated ~30-40 KB savings), and it remains absent. The v2.0.0 and v2.1.0 reference builds provide application-specific ESP32 flash figures, not framework-only or controlled release-to-release comparisons. The projected ESP-IDF Flash reduction remains unmeasured, and native ESP-IDF is not supported.

### Static RAM

| Metric | Traditional `loop()` | Modest IoT v1.1.2 | Modest IoT v1.2.0 | Modest IoT v1.3.0 | Modest IoT v2.0.0 | Modest IoT v2.1.0 | Notes |
|--------|---------------------|-------------------|-------------------|-------------------|-------------------|-------------------|-------|
| **Framework static data in isolation** | ~0 KB | ~45-55 KB | ~40-50 KB | ~40-50 KB | Not isolated | Not isolated | Compiler figures cover linked globals for whole sketches, not framework-only data |
| **Telemetry serialization buffer** | N/A | 512 bytes | 512 bytes | 512 bytes | 512 bytes per `JsonTelemetryWriter` object | 512 bytes per `JsonTelemetryWriter` object | Fixed capacity, not a total-RAM measurement |
| **MQTT serialization buffer** | N/A | 512 bytes | 512 bytes | 512 bytes | 512 bytes per gateway instance | 512 bytes per gateway instance | Fixed-capacity member buffer |
| **MQTT subscribe buffer** | N/A | 256 bytes | 256 bytes | 256 bytes | 256 bytes per subscribing gateway instance | 256 bytes per subscribing gateway instance | Fixed-capacity member buffer |
| **Reference sketch global data** | N/A | Not measured | Not measured | Not measured | **49,872–66,888 B** | **50,668–66,904 B** | Compiler-reported whole-sketch globals; exact per-sketch results below |
| **Free heap after Wi-Fi** | ~280 KB | ~230 KB | ~230-240 KB | ~230-240 KB | Not measured | Not measured | Link-time dynamic-memory headroom is not runtime free heap after Wi-Fi |

**Key finding**: The ~40-60 KB framework RAM figure is a historical v1.3.0 estimate, not a v2.0.0 or v2.1.0 measurement. Both releases' global-data numbers include each sketch and linked libraries; they do not represent framework-only RAM or runtime free heap. Buffer capacities are source configuration values, not total memory consumption.

### v2.0.0 and v2.1.0 Reference Sketch Build Measurements

The v2.0.0 values were compiled on 2026-12-01; the v2.1.0 values were recompiled on 2026-12-09. The v2.1.0 verification used Arduino CLI 1.6.0, ESP32 Arduino core 4.0.0, MQTT 2.6.0, FQBN `esp32:esp32:esp32`, `build.partitions=huge_app`, and `upload.maximum_size=3145728`. The flash and global-data figures are compiler-reported program-storage and global-variable usage; remaining dynamic memory is the compile-time difference from the 327,680-byte ESP32 DRAM limit, not free heap after startup. The percentage is the compiler-reported value and may be truncated rather than rounded.

The same compile command was run for each sketch (substitute its name for `<Sketch>`):

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --library . \
  --build-property build.partitions=huge_app \
  --build-property upload.maximum_size=3145728 \
  examples/<Sketch>/<Sketch>.ino
```

| Release | Sketch | Program storage used | Compiler-reported globals | Link-time DRAM budget remaining |
|---------|--------|---------------------:|--------------------------:|---------------------------------:|
| v2.0.0 | `StatusIndicator` | 1,092,172 B (34%) | 50,660 B (15%) | 277,020 B |
| v2.0.0 | `HomeSecurityDevice` | 1,056,793 B (33%) | 49,872 B (15%) | 277,808 B |
| v2.0.0 | `CropMonitoringStation` | 1,656,812 B (52%) | 66,888 B (20%) | 260,792 B |
| v2.1.0 | `StatusIndicator` | 1,094,044 B (34%) | 50,668 B (15%) | 277,012 B |
| v2.1.0 | `HomeSecurityDevice` | 1,107,994 B (35%) | 50,872 B (16%) | 276,808 B |
| v2.1.0 | `CropMonitoringStation` | 1,662,248 B (52%) | 66,904 B (20%) | 260,776 B |

Relative to the recorded v2.0.0 builds, the v2.1.0 builds differ by `+1,872 B` flash / `+8 B` globals for `StatusIndicator`, `+51,201 B` / `+1,000 B` for `HomeSecurityDevice`, and `+5,436 B` / `+16 B` for `CropMonitoringStation`. These are arithmetic differences between whole-sketch builds, not controlled framework-only comparisons; the v2.0.0 measurements used MQTT 2.5.3 while v2.1.0 uses MQTT 2.6.0, and the sketches' linked features also differ.

### Task Stack Configuration

| Task | Stack Size | Priority | Core | Purpose |
|------|-----------|----------|------|---------|
| **Sampler** | 4,096 bytes | 3 | Core 1 | Sensor polling, event handling |
| **Network** | 8,192 bytes | 1 | Core 1 | MQTT/HTTP/BLE telemetry dispatch |
| **Total task stacks** | **12,288 bytes** | — | — | Configurable via `EngineConfiguration` |

**Key finding**: Stack sizes are configurable at startup. The `DiagnosticsSnapshot` reports `samplerStackFreeWords` and `networkStackFreeWords` for runtime monitoring via `uxTaskGetStackHighWaterMark`.

---

## 2. Latency

### Event Processing Latency

| Metric | Traditional `loop()` | Modest IoT v1.1.2 | Modest IoT v1.2.0 | Modest IoT v1.3.0 | Modest IoT v2.0.0 | Modest IoT v2.1.0 | Notes |
|--------|---------------------|-------------------|-------------------|-------------------|-------------------|-------------------|-------|
| **Sensor-to-event** | Variable (loop-dependent) | ~10-100 μs | ~10-100 μs | ~10-100 μs | Not measured | Not measured | Synchronous event propagation; host tests do not instrument ESP32 latency |
| **Event-to-command** | Variable (loop-dependent) | ~5-50 μs | ~5-50 μs | ~5-50 μs | Not measured | Not measured | Direct function calls; no target timing result |
| **Button edge-to-action** | ~1-10 ms (polling) | ~100-500 μs | ~100-500 μs | ~100-500 μs | Not measured | Not measured | Requires measuring the physical GPIO-to-actuator path on target hardware |
| **PIR edge-to-action** | ~1-10 ms (polling) | ~100-500 μs | ~100-500 μs | ~100-500 μs | Not measured | Not measured | Requires measuring the physical GPIO-to-actuator path on target hardware |
| **Synchronous sampler work** | Unbounded | Not measured | Not measured | Maximum observed work reported by `worstCaseWakeMicros` | Application-dependent; runtime diagnostic | Application-dependent; runtime diagnostic | `worstCaseWakeMicros` is an observation, not an execution bound or a single source-derived estimate |

**Key finding**: Sensor handlers and rule actions execute synchronously on the sampler path. `worstCaseWakeMicros` records observed handler/rule work duration, while `missedTicks` reports coalesced timer ticks; neither establishes a hard latency guarantee. Physical latency claims require board measurements.

### Telemetry Pipeline Latency

| Metric | Traditional `loop()` | Modest IoT v1.1.2 | Modest IoT v1.2.0 | Modest IoT v1.3.0 | Modest IoT v2.0.0 | Modest IoT v2.1.0 | Notes |
|--------|---------------------|-------------------|-------------------|-------------------|-------------------|-------------------|-------|
| **Serialization time** | Variable | ~50-200 μs | ~50-200 μs | ~50-200 μs | Not measured | Not measured | `snprintf`-based serialization; tests verify output and overflow behavior, not target execution time |
| **Queue handoff** | N/A | ~10-50 μs | ~10-50 μs | ~10-50 μs | Not measured | Not measured | FreeRTOS queue behavior is functionally tested; target timing was not measured |
| **Network dispatch** | Blocking | Non-blocking | Non-blocking | Non-blocking | Separate network task | Separate network task | Current architecture; not a measured latency comparison |
| **High-priority bypass** | N/A | N/A | **~10-50 μs** | **~10-50 μs** | Not measured | Not measured | Priority queue is checked first; target dispatch timing was not measured |

**Key finding**: W32 (High-Priority Lane) gives critical alerts a separate 4-slot queue that the network task checks first. This describes the dispatch policy, not a measured v2.0.0 latency.

### Boot Time

| Metric | Traditional `loop()` | Modest IoT v1.1.2 | Modest IoT v1.2.0 | Modest IoT v1.3.0 | Modest IoT v2.0.0 | Modest IoT v2.1.0 | Notes |
|--------|---------------------|-------------------|-------------------|-------------------|-------------------|-------------------|-------|
| **Boot to `setup()`** | ~200 ms | ~320 ms | ~320 ms | ~320 ms | Not measured | Not measured | Requires target-side boot timing; ESP-IDF figure is a historical projection |
| **Engine start overhead** | N/A | ~50-100 ms | ~50-100 ms | ~50-100 ms | Not measured | Not measured | Task creation, queue initialization, and scheduler setup were not timed on target |

**Key finding**: No v2.0.0 boot-time figure was measured. The ~120 ms boot overhead and ~180 ms ESP-IDF figure remain historical estimates/projections, and the ESP-IDF variant is not supported.

---

## 3. Throughput

### Queue Throughput

| Metric | Standard Queue | High-Priority Queue | Notes |
|--------|---------------|---------------------|-------|
| **Queue depth** | 10 slots | 4 slots | Configurable via `EngineConfiguration` |
| **Drop/admission policy** | Drop oldest to admit the newest packet | Keep existing urgent packets; reject incoming packet if full | Standard and high-priority queue policies differ |
| **Enqueue/publish throughput** | Not measured | Not measured | Queue depth bounds pending work, not the producer or transport rate; throughput needs a defined workload and target/broker measurement |
| **Drop tracking** | `packetsDropped`, `packetsDroppedOldest` | `highPriorityDropped` | All visible in `DiagnosticsSnapshot` |

**Key finding**: Queue depths are configurable. Standard-queue admission drops its oldest packet to make room; high-priority admission does not evict an existing urgent packet and can reject the incoming item. Queue counters and warnings make these loss/rejection outcomes observable, but cannot ensure delivery.

### Serialization Throughput

| Metric | Value | Notes |
|--------|-------|-------|
| **Buffer size** | 512 bytes | Fixed-size stack buffer |
| **Typical payload** | ~100-200 bytes | 3-5 scalar fields |
| **Max fields per payload** | ~10-15 | Depends on field name/value length |
| **Overflow detection** | `hasOverflow()` | Returns true if buffer exceeded |

**Key finding**: 512-byte buffer handles typical 3-5 field payloads (~200 bytes). Overflow is detected and reported, not silently truncated.

### Network Throughput

| Metric | Value | Notes |
|--------|-------|-------|
| **Send tracking** | `sendsSucceeded`, `sendsFailed` | Cumulative counters |
| **Publish throughput** | Not measured | Requires a specified broker, payload, network, and target workload |
| **Queue poll timeout** | 100 ms | Non-blocking receive |
| **Reconnect interval** | Configurable | `reconnectIntervalInMilliseconds` |
| **Offline buffering** | Up to 50 packets | LittleFS persistence, ~25-50 KB |

**Key finding**: TelemetryBuffer persists up to 50 packets during network outages and replays them in FIFO order when connectivity is restored.

---

## 4. Queue Depth & Pressure

### Standard Telemetry Queue

| Metric | Default | Configurable | Diagnostics Field |
|--------|---------|-------------|-------------------|
| **Depth** | 10 slots | Yes (`EngineConfiguration.queueLength`) | `queueHighWaterMark` |
| **Enqueued** | — | — | `packetsEnqueued` |
| **Dropped** | — | — | `packetsDropped` |
| **Dropped (oldest)** | — | — | `packetsDroppedOldest` |

### High-Priority Queue (W32)

| Metric | Default | Configurable | Diagnostics Field |
|--------|---------|-------------|-------------------|
| **Depth** | 4 slots | No (fixed) | `highPriorityQueueHighWaterMark` |
| **Enqueued** | — | — | `highPriorityEnqueued` |
| **Dropped** | — | — | `highPriorityDropped` |

**Key finding**: All queue metrics are exposed via `DiagnosticsSnapshot` for remote monitoring. The high-priority queue is fixed at 4 slots to ensure bounded memory usage.

---

## 5. Stack Usage

### Task Stack Configuration

| Task | Stack Size (bytes) | Stack Size (words) | Priority | Core |
|------|-------------------|-------------------|----------|------|
| **Sampler** | 4,096 | 1,024 words | 3 | Core 1 |
| **Network** | 8,192 | 2,048 words | 1 | Core 1 |
| **Total** | **12,288** | **3,072 words** | — | — |

### Runtime Stack Monitoring

| Metric | Diagnostics Field | Unit | Method |
|--------|-----------------|------|--------|
| **Sampler free stack** | `samplerStackFreeWords` | Words (4 bytes each) | `uxTaskGetStackHighWaterMark` |
| **Network free stack** | `networkStackFreeWords` | Words (4 bytes each) | `uxTaskGetStackHighWaterMark` |

**Key finding**: Stack high-water marks are reported in FreeRTOS words (4 bytes on ESP32). The `DiagnosticsSnapshot` provides real-time stack utilization without external tools.

---

## 6. Heap Usage

### Heap Metrics

| Metric | Diagnostics Field | Notes |
|--------|-----------------|-------|
| **Current free heap** | `freeHeapBytes` | Bytes |
| **Minimum free heap** | `minFreeHeapBytes` | Lowest since boot |
| **Framework allocation behavior** | Not measured as one total | Serialization uses fixed-capacity buffers; other paths allocate |

### Heap-Safe Design

| Component | Allocation | Buffer Type |
|-----------|-----------|-------------|
| **JsonTelemetryWriter** | Fixed-capacity writer storage | 512-byte buffer |
| **MqttGatewayClient** | Fixed-capacity gateway storage | 512-byte member buffer |
| **TelemetryBuffer** | LittleFS | File-per-packet, monotonic indices |
| **EventAggregator** | Fixed-capacity storage | 32-event circular buffer, 4 pattern slots |
| **Device queues** | FreeRTOS runtime resources | Queues/tasks are created during engine initialization |

**Key finding**: Fixed-capacity buffers avoid unbounded allocation in selected serialization and aggregation paths, but the framework is not heap-allocation-free. Telemetry packages use dynamic ownership, `toJsonString()` returns an Arduino `String`, and engine startup creates queues and tasks. No target heap profile is available for v2.1.0.

---

## 7. Serialization Time

### JSON Serialization

| Metric | Value | Notes |
|--------|-------|-------|
| **Method** | `snprintf` | Native C library, no dependencies |
| **Buffer size** | 512 bytes | Fixed-size member buffer; storage follows the writer object's lifetime |
| **Typical payload** | ~100-200 bytes | 3-5 scalar fields |
| **Estimated time** | Not measured for v2.0.0 or v2.1.0 | Host tests verify serialization correctness and overflow handling, not ESP32 execution time |
| **Overflow handling** | `hasOverflow()` | Detects and reports buffer overflow |

### Historical Comparison: ArduinoJson Removal (v1.1.2 → v1.2.0)

| Metric | ArduinoJson (v1.1.2) | snprintf (v1.2.0) | Savings |
|--------|---------------------|-------------------|---------|
| **Flash usage** | ~30-40 KB | **0 KB** | **~30-40 KB** |
| **RAM usage** | Dynamic allocation | **512-byte fixed buffer** | Removes serializer-internal allocation; owning-object storage is separate |
| **Serialization time** | ~100-300 μs | ~50-200 μs | **Comparable or faster** |
| **Dependencies** | ArduinoJson library | **None** | **Zero dependencies** |

**Key finding**: The historical W46 comparison estimated ~30-40 KB Flash savings when ArduinoJson was removed in v1.2.0, with comparable or better serialization performance. The fixed-buffer writer itself performs no heap allocation, but that does not make the enclosing package or framework heap-free. These are historical estimates, not v2.0.0 or v2.1.0 performance measurements.

---

## 8. Power Consumption

### Power-Related Features

| Feature | Description | Impact |
|---------|-------------|--------|
| **PowerManager** | Battery voltage sensing via ADC | Configurable voltage divider, low-battery alerts |
| **Deep sleep support** | Example: `WeatherStation` | ESP32 deep sleep ~10-20 μA |
| **Per-sensor scheduling** | Independent polling intervals | Reduces active time |
| **Minimum period enforcement** | SamplingScheduler enforces minimums | Prevents excessive polling |

### Estimated Power Profiles

| Mode | Current Draw | Notes |
|------|-------------|-------|
| **Active (Wi-Fi)** | ~80-120 mA | Typical ESP32 Wi-Fi transmission |
| **Active (BLE)** | ~10-20 mA | BLE advertising/connection |
| **Idle (no Wi-Fi)** | ~10-20 mA | CPU active, peripherals idle |
| **Deep sleep** | ~10-20 μA | ESP32 deep sleep mode |

**Key finding**: Per-sensor scheduling and minimum-period enforcement provide configuration controls that may affect active time; their power impact has not been measured for this framework or these applications.

**Note**: Actual power measurements require hardware testing with a current meter. Wokwi simulations cannot measure current draw.

---

## 9. Lines of Application Code

### Framework Code Metrics

| Metric | Count | Notes |
|--------|-------|-------|
| **Header files** | 65 | Top-level `src/*.h` files in this checkout |
| **Source files** | 49 | Top-level `src/*.cpp` implementation files in this checkout |
| **Test suites** | 54 | CTest cases and entries in both `tests/run_all.sh` and `tests/run_coverage.sh`, including `I2cBus` |
| **Examples** | 28 | Sketch projects in `examples/` |
| **Components** | 25 | 18 concrete sensors + 7 concrete actuators; abstract base classes excluded |

### Current Example Sketch Source Size

Counts were collected on 2026-12-09 from all 28 current example `.ino` files. “Code-bearing lines” are physical lines containing code after excluding blank lines and lines containing only C/C++ `//` or `/* ... */` comments; preprocessor directives count, and a line with code plus an inline comment counts once. Physical lines include comments and blank lines. These are source-size indicators, not complexity, effort, compiled size, or a controlled comparison with older releases. Shared framework code, custom Wokwi chip sources, generated files, and dependencies are excluded.

| Application | Code-bearing lines | Physical lines | UTF-8 source bytes |
|-------------|-------------------:|---------------:|------------------:|
| `AirConditioningDevice` | 182 | 298 | 12,651 |
| `AirQualityMonitor` | 228 | 423 | 18,234 |
| `BleVitalsTransmitter` | 133 | 238 | 9,247 |
| `ClimateDataUploader` | 354 | 562 | 25,620 |
| `ColdChainMonitor` | 231 | 486 | 22,056 |
| `CropMonitoringStation` | 211 | 458 | 18,011 |
| `DriverAssistantDevice` | 154 | 248 | 10,400 |
| `EquipmentHealthMonitor` | 140 | 289 | 12,378 |
| `HomeSecurityDevice` | 177 | 316 | 13,069 |
| `IndoorAirQualityDisplay` | 148 | 297 | 12,194 |
| `IntrusionDetector` | 161 | 343 | 13,619 |
| `MqttTlsDevice` | 178 | 275 | 11,167 |
| `OtaUpdateDevice` | 210 | 353 | 14,632 |
| `OutdoorSecurityLightController` | 132 | 198 | 9,028 |
| `PerimeterMonitor` | 156 | 219 | 9,455 |
| `PharmaceuticalCleanRoom` | 352 | 636 | 27,994 |
| `PipeTemperatureMonitor` | 246 | 374 | 15,714 |
| `RemoteLedController` | 231 | 394 | 16,964 |
| `RfidAccessController` | 116 | 185 | 8,035 |
| `SmartBandMqtt` | 184 | 277 | 10,340 |
| `SmartFactoryAlarm` | 136 | 226 | 9,497 |
| `SmartGreenhouseDevice` | 87 | 155 | 6,527 |
| `SmartScaleDevice` | 158 | 243 | 11,267 |
| `StatusIndicator` | 63 | 199 | 7,772 |
| `TogglableLedDevice` | 54 | 130 | 5,715 |
| `VibrationMonitor` | 110 | 240 | 10,904 |
| `WaterFlowMonitor` | 52 | 107 | 4,044 |
| `WeatherStation` | 223 | 414 | 19,468 |
| **Total** | **4,807** | **8,583** | **366,002** |

**Key finding**: Current sketch sources range from 52 code-bearing lines (`WaterFlowMonitor`) to 354 (`ClimateDataUploader`), averaging about 172 lines across the 28 examples. Older v1.3.0 example line figures remain historical estimates; no matched traditional `loop()` implementations or versioned source snapshots are available for a controlled comparison.

#### Historical v1.3.0 example-line estimates

These estimates are retained as historical context only; they were not recounted from a versioned source snapshot and are not directly comparable to the current source counts above.

| Application | Traditional `loop()` estimate | Modest IoT v1.3.0 estimate |
|-------------|------------------------------:|---------------------------:|
| `StatusIndicator` | ~30 lines | ~40 lines |
| `HomeSecurityDevice` | ~80–100 lines | ~60–80 lines |
| `CropMonitoringStation` | ~120–150 lines | ~80–100 lines |

---

## 10. Validation Methodology

The benchmark tables combine **source code analysis** (values from constants and configuration), current sketch source counts, historical v1.3.0 estimates, v2.0.0/v2.1.0 compiler-reported sketch build sizes, and host-test results. The host tests establish functional behavior, not target performance. No controlled release-to-release performance comparison is available; runtime performance, heap, power, and physical timing require hardware measurements. Wokwi scenario completion and host wall-clock timings are not substitutes for ESP32 latency measurements because simulation and host execution do not reproduce the target's timing. The following methodology is recommended:

### Reference Applications

When physical hardware is available, run the same three reference applications on the same ESP32 board for each comparable variant (plain `loop()`, Modest IoT v1.1.2, v1.2.0, v1.3.0, v2.0.0, and v2.1.0). The earlier figures remain historical estimates; collect matched target measurements before making release-to-release performance claims.

1. **Multi-sensor monitor**: DHT, BH1750, and a button, with a display and Wi-Fi/MQTT telemetry.
2. **Blocking-sensor stress**: The monitor plus an HX711 and an ultrasonic sensor.
3. **Network fault**: The monitor with the broker unreachable for 60 seconds, then restored.

### Measurement Methods

| Metric | Method |
|--------|--------|
| **Sample period jitter** | GPIO toggle per sample on a logic analyzer, or `esp_timer_get_time` deltas |
| **Button and PIR edge-to-action latency** | Logic analyzer: input edge to actuator output edge |
| **Sensing continuity during network fault** | Count missed samples while the broker is down |
| **Reconnect time** | Time from broker restore to first successful publish |
| **Stack use** | `uxTaskGetStackHighWaterMark` for each task |
| **Heap** | `ESP.getFreeHeap()` and `getMinFreeHeap()` after 24 hours |
| **Flash and static RAM** | Size report from the build for each variant |
| **Current draw** | Inline current meter (Wokwi cannot measure it) |
| **Lines of application code** | Count `.ino` source; current release-branch counts are listed above |

### CI Validation

The release checklist (`docs/release.md`) defines the CI matrix. The following separates historical v2.0.0 evidence from v2.1.0 release-branch validation; neither establishes physical-device behavior.

- **v2.0.0 release record**: The 2026-12-01 host run passed 54/54 and its 2026-11-30 filtered report measured 90.9% line / 84.1% function coverage. These are historical release results.
- **v2.1.0 local validation**: `tests/run_all.sh` passed 54/54 with ASan/UBSan on 2026-12-09; `tests/run_coverage.sh` passed all 54 runners and measured 89.2% line / 85.6% function coverage using GCC 16.2.0. The three v2.1.0 sketch sizes above were rebuilt locally with core 4.0.0, and all 28 application sketch source counts were measured from this release-branch checkout.
- **Hosted CI**: On `develop` commit `086d171`, the Host Unit Tests rerun succeeded; Lint and Compile Examples also passed. On current remote `release/v2.1.0` head `8f54e7d`, Host Unit Tests (including Ubuntu, macOS, and Code Coverage), Lint, and Compile Examples all passed. This closes the release-branch CI gate but does not resolve the SemVer compatibility decision or establish physical-device behavior.
- **Runtime/performance**: Host tests, builds, and coverage do not measure ESP32 latency, runtime heap, or physical behavior; those remain unmeasured.

---

## 11. Summary

### Repository Evidence (Not a Comparative Benchmark)

| Claim | Evidence | Status |
|-------|----------|--------|
| **~200-300 KB framework Flash** | Historical estimate; v2.0.0/v2.1.0 whole-sketch build sizes are listed in the reference measurement table | Not isolated/comparable |
| **40-60 KB framework RAM** | Historical estimate; release global data is whole-sketch data | Not isolated/comparable |
| **v2.0.0 and v2.1.0 reference sketch flash/global data** | Three ESP32 core 4.0.0 compiler reports per release | ✓ Build-measured; not hardware runtime data |
| **Zero heap allocation** | Not supported: package objects, engine resources, and Arduino `String` paths can allocate; selected serializers use fixed-capacity buffers | Rejected as a framework-wide claim |
| **~30-40 KB Flash saved** | ArduinoJson removal (W46) | ✓ Verified |
| **~73% Flash reduction** | Projected ESP-IDF variant: ~180 KB vs ~680 KB | Projection only |
| **~40 KB RAM saved** | Projected ESP-IDF variant: ~270 KB vs ~230 KB free heap | Projection only |
| **140 ms faster boot** | Projected ESP-IDF variant: ~180 ms vs ~320 ms | Projection only |
| **54 registered CTest cases / 54 shell runners** | CTest, sanitizer, and coverage entry points include `I2cBus`; current filtered coverage is 89.2% line / 85.6% function | ✓ Local evidence; hosted release CI passed at `8f54e7d` |
| **28 examples** | `examples/` directory count | ✓ Verified |
| **65 framework headers / 49 implementation files** | Top-level `src/*.h` and `src/*.cpp` counts | ✓ Verified in current checkout |
| **4,807 code-bearing lines across example sketches** | Comment-aware count of all 28 `.ino` files; per-example values and rules are listed above | ✓ Measured for the 2026-12-09 release-branch checkout; source-size metric only |
| **ESP32 event/telemetry latency** | No physical target measurement is available; host/Wokwi runs are not target benchmarks | Not measured |
| **89.2% line / 85.6% function coverage** | GCC 16.2.0/gcov/lcov run from 2026-12-09, all 54 runners including `I2cBus` | Recorded filtered local v2.1.0 result; hosted coverage workflow passed |
| **BLE core compatibility** | `BleHal` supports ESP32 Arduino core 3.x and 4.x | ✓ Implemented; release compile matrix passed |

### Release-to-Release Comparison

#### v1.3.0 release baseline

The following statements describe the released v1.3.0 baseline only; v2.0.0 release changes and validation are listed separately below.

- **Zero external dependencies** beyond MQTT (ArduinoJson removed).
- **Historical allocation claim**: the v1.3.0 notes described a zero-heap critical path, but no end-to-end heap profile supports that broad claim. Fixed-buffer serialization avoids allocation in that serialization path; telemetry packages, engine resources, and Arduino `String` paths can allocate.
- **Diagnostics** with 16 fields in `DiagnosticsSnapshot` at the v1.3.0 release baseline.
- **Arduino library packaging metadata** in `library.properties` and `library.json`; this is not a production-readiness certification.
- **28 examples** in the repository at the v1.3.0 baseline.
- **ESP32 Arduino core 3.x and 4.x BLE support** through the core-agnostic `BleHal` adapter.

#### v2.0.0 release record (2026-12-02)

These implementation and validation facts describe the v2.0.0 release and are separate from the v1.3.0 resource-estimate baseline:

- **Diagnostics**: 18 fields in `DiagnosticsSnapshot`.
- **Components**: 18 concrete sensor implementations and 7 concrete actuator implementations; abstract base classes are excluded.
- **Host tests**: 54 registered CTest cases and 54 suites in each shell runner; the recorded run passed all 54.
- **Coverage**: the 2026-11-30 filtered report covered all 54 runners and measured 90.9% line / 84.1% function coverage.
- **Examples**: 28 included in the v2.0.0 release.

#### v2.1.0 release-branch validation record (2026-12-09)

The local software checks and compiler reports are supplemented by successful hosted release-branch CI on `8f54e7d`. No v2.1.0 tag or GitHub Release has been published, and physical qualification remains deferred:

- **Host tests**: 54/54 suites passed with sanitizers.
- **Coverage**: 89.2% line / 85.6% function on the filtered 54-runner report.
- **Reference builds**: Three ESP32 core 4.0.0 whole-sketch builds are recorded above; no runtime resource or performance result is inferred.
- **Examples and scenarios**: 28 example projects remain in the tree. The 27 scenario files across 26 examples describe available automation, not a claim that every external-service fixture was run for the release.

#### Direct release comparison

| Metric | v1.3.0 | v2.0.0 | v2.1.0 | Comparison |
|--------|--------|--------|----------------|------------|
| **Diagnostics fields** | 16 | 18 | 18 | v2.0.0 added 2; no further change |
| **Examples** | 28 | 28 | 28 | No change in example count |
| **Wokwi scenario files** | Not recorded here | 10-example release baseline | 27 files across 26 examples | Expanded scenario inventory; not equivalent release validation coverage |
| **Flash and global-data build sizes** | Historical estimates | Three reference sketch compiler reports | Three reference sketch compiler reports | Not a controlled comparison: prior versions were not rebuilt identically |
| **Latency, runtime heap, power, and boot figures** | Historical estimates | Not measured | Not measured | No physical performance comparison is supported |
| **Example application lines** | Historical estimates | Not measured from a v2.0.0 source snapshot | Current branch counts listed above | Not a controlled comparison; no matching historical source snapshots or traditional-loop implementations |

---

*Hardware sensor recovery, PWM response, power, and timing claims remain open until validated on physical ESP32 hardware.*
