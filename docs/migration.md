# Migration Guide: From `loop()` to Modest IoT

This guide shows how to convert a traditional Arduino sketch that uses `loop()`, `millis()`, and blocking calls into an event-driven Modest IoT Nano Framework application.

Each section covers one migration pattern with a **before** (traditional `loop()`) and **after** (framework) code example.

---

## Migrating from v1.2.1 to v1.3.0

Existing `Device`, sensor, and gateway usage can continue as before. The release adds the following opt-in capabilities:

- **BLE compatibility**: `BleHal` supports ESP32 Arduino core 3.x and 4.x; core 4.0.0 is no longer required solely for BLE.
- **Change-only telemetry**: Configure a per-sensor deadband through the `appendSensorToScheduler()` overloads to suppress insignificant measurement changes.
- **Composite-event automation**: Connect `EventAggregator` to `RulesEngine` to dispatch one or more actuator commands for a matching composite event.
- **On-device inference**: Use `AiMicroModelController` and `EmlearnController` for local prediction or regression. Generated C models do not require the emlearn package; other emlearn model APIs are optional.
- **MPU6050 sensing**: Use `ImuSensor` for calibrated inertial readings and windowed vibration statistics; it requires an MPU6050 on the device's I²C bus.

MQTT remains the only required external Arduino library dependency.

---

## Migrating from v1.3.0 to v2.0.0

v2.0.0 is a major release because it changes public networking and device-composition contracts and tightens OTA startup requirements. Update and rebuild applications before deployment; do not assume binaries or code written for v1.3.0 remain source-compatible.

### Breaking API and setup changes

#### TLS socket ownership and HTTPS construction

Replace the previous caller-owned `WiFiClientSecure`/`createSecureSocket(...)` setup with driver-owned transport configuration. Configure the CA-validated socket before constructing gateways, and keep the `WiFiConnectivityDriver` alive longer than any gateway that uses it:

```cpp
WiFiConnectivityDriver wifiDriver(WIRELESS_SSID, WIRELESS_PASSWORD);
if (!wifiDriver.configureSecureSocket(caCertificate)) {
    return;
}

const SecureNetworkSocket* secureSocket = wifiDriver.getSecureNetworkSocket();
if (secureSocket == nullptr) {
    return;
}

HttpGatewayClient gateway(
    wifiDriver,
    *secureSocket,
    "https://api.example.com/telemetry"
);
```

For MQTT, pass `wifiDriver.getNetworkSocket()` to `MqttGatewayClient`; it returns the driver's currently selected plain or configured TLS transport. A validated HTTPS request requires the driver's secure capability handle. `configureInsecureSocket()` disables server identity validation and is only suitable for isolated development/testing; do not use it for production credentials or traffic.

#### Device telemetry gateway registration

The `Device::telemetryGateway` field is now private. Register and retrieve the non-owning pointer through accessors instead of assigning or reading the field directly:

```cpp
device.setTelemetryGateway(&gateway);  // before starting the asynchronous engine
GatewayClient* registeredGateway = device.getTelemetryGateway();
```

The application still owns the gateway. Keep it alive until the device engine is stopped and no network-service or diagnostics calls can access it.

#### Signed OTA is required before the listener starts

On ESP32, `OtaUpdateHandler::begin()` now fails closed unless the build enables `UPDATE_SIGN`, a public-key verifier has been registered with `configureSignatureVerification()`, and a device-specific password of at least `OtaUpdateHandler::MINIMUM_PASSWORD_LENGTH_IN_BYTES` (16 bytes) has been configured. Keep the verifier alive for the lifetime of the listener; register callbacks before `begin()` so the first update cannot arrive before handlers are installed. See the [OtaUpdateDevice example guide](https://github.com/modest-iot/modest-iot-nano-framework/blob/v2.0.0/examples/OtaUpdateDevice/README.md) for key generation, signing, and upload instructions.

Signed-image verification does not encrypt ArduinoOTA traffic or provide Secure Boot. Confirmation/rollback also depends on the deployed ESP-IDF bootloader and OTA partition configuration; the software release does not claim that these target conditions have been validated.

### Delivery and HTTP behavior to review

- `GatewayClient::sendTelemetryRecord()` remains available. Its default disposition maps `true` to delivered and `false` to retryable failure; transient retries use capped backoff. If a remote acknowledgment is ambiguous, a retry may create a duplicate. Override `sendTelemetryRecordWithDisposition()` only when a gateway can reliably report retained or permanent-failure outcomes.
- `HttpGatewayClient::setAuthorizationHeader()` copies accepted credentials into bounded owned storage. Invalid/oversized values are rejected, and authorization is not permitted over plain HTTP. Use a CA-validated HTTPS transport for tokens.
- Network operations now have finite timeouts. Review the configured limits against application needs; they bound transport operations, not all scheduler, callback, or mutex wait time.
- Before deep sleep, use the pending-work snapshot with an application policy: persist pending work, defer/rearm sleep, or explicitly accept loss. The sampler sleep hook is nonblocking and does not flush the network or persist data for the application.

### Additive APIs and preserved paths

- Existing legacy I²C constructors remain available. The injected `I2cBus` path is recommended when a composed device needs ordered startup and a shared bus.
- Existing `GatewayClient::sendTelemetryRecord()` implementations remain supported; the explicit `DeliveryDisposition` API allows new gateways to report confirmed delivery, durable retention, retryable failure, or permanent failure.
- Sensor validity/fault recovery, checked actuator outcomes, and the added diagnostics are additive contracts; they do not prove physical actuator movement or hard real-time behavior.

### v2.0.0 migration checklist

- [ ] Replace removed TLS socket-factory usage with `configureSecureSocket()` and the driver-owned socket accessors.
- [ ] Replace direct `Device::telemetryGateway` access with `setTelemetryGateway()` / `getTelemetryGateway()` and verify object lifetimes.
- [ ] Configure signed OTA verification and a unique password of at least 16 bytes before calling `OtaUpdateHandler::begin()`, or remove OTA startup where signed support is unavailable.
- [ ] Review retry, duplicate-delivery, HTTP authorization, and pending-work/deep-sleep policies.
- [ ] Rebuild and run host/build validation; validate wiring, calibration, electrical safety, and physical actuator behavior separately on supported hardware.

---

## Migrating from v2.0.0 to v2.1.0

This section describes post-v2.0.0 behavior and API changes in the v2.1.0 release. Review the compatibility notes before upgrading. Release preparation identified extension/API changes that may require compatibility aliases or a major-version decision before publication.

### BME sensor subclass constants

Protected `BmeEnvironmentalSensor` constants were renamed to describe their register or formula roles. Custom subclasses that refer to these protected members must update their source; common replacements include:

| v2.0.0 identifier | v2.1.0 identifier |
|---|---|
| `PROPAGATION_SUPPRESSION_IDENTIFIER` | `PROPAGATION_SUPPRESSION_EVENT_IDENTIFIER` |
| `BME_REGISTER_TEMP_PRESS_X4` | `BME_REGISTER_CONTROL_MEASUREMENT` |
| `BME_OSRS_TEMP_16` | `BME_TEMPERATURE_OVERSAMPLING_X16` |
| `BME_OSRS_PRESS_16` | `BME_PRESSURE_OVERSAMPLING_X16` |
| `BME_OSRS_HUMID_16` | `BME_HUMIDITY_OVERSAMPLING_X16` |
| `BME_FILTER_COEFF_16` | `BME_FILTER_COEFFICIENT_X16` |

Temperature, pressure, and humidity compensation constants were also replaced with formula-role names. Check `src/BmeEnvironmentalSensor.h` for the current names and values rather than mechanically retaining numeric suffixes. Because these are protected extension points, removal is source-incompatible for downstream subclasses.

### Gateway delivery outcomes

`DeliveryDisposition::AcceptedUnconfirmed` represents a transport handoff that the local driver accepts but cannot confirm at the peer. BLE NUS notifications use this outcome: the in-memory queue item completes, but this does not prove central receipt. Temporary transport failures remain retryable; fixed-buffer serialization overflow is permanent. Do not interpret `GatewayStatistics::sendsSucceeded` as confirmed remote delivery for BLE.

The new enum member is inserted before existing values in the current branch, so the underlying integer values for `Retained`, `RetryableFailure`, and `PermanentFailure` differ from v2.0.0. Applications that persist, transmit, or otherwise depend on enum ordinals must migrate or use named values. Before a v2.1.0 release, preserve the old ordinals or explicitly choose a major version if numeric compatibility is part of the supported contract.

### Other behavior and lifecycle updates

- `WiFiConnectivityDriver` is non-copyable and non-movable because it owns socket resources; keep one stable driver instance and pass references to gateways.
- MQTT settings are accepted before the first network operation and then frozen. Configure endpoint, topics, QoS, reconnect behavior, retained mode, and timeouts before starting network service; checked setters reject post-freeze changes.
- `BleVitalsTransmitter` now uses a 20 ms sampler tick and throttles queued telemetry snapshots to five-second intervals. The DHT22 keeps its two-second minimum interval; this sampling rate does not establish medical accuracy.
- DHT22 negative-temperature readings now preserve the sign. Applications should still treat physical sensor calibration and operating range as hardware-specific.
- Offline RTC fallback advances by the programmed timer-sleep interval only for timer wake and remains an approximate estimate subject to RTC drift and wake overhead.

### v2.1.0 migration checklist

- [ ] Update custom BME-derived classes that reference renamed protected constants, or verify compatibility aliases are present in the release build.
- [ ] Check whether application code stores or transmits `DeliveryDisposition` numeric values; do not rely on changed ordinals.
- [ ] Keep `WiFiConnectivityDriver` as a stable non-copyable instance for the lifetime of gateways using it.
- [ ] Apply MQTT configuration before first network use and handle checked-setter rejection after configuration freeze.
- [ ] Review BLE notification statistics as local handoff results, not peer acknowledgments.
- [ ] Rebuild and run host/build validation; physical sensor, wiring, electrical safety, actuator, power, and OTA behavior remain separately unqualified.

---

## Why Migrate?

Traditional Arduino sketches have several limitations:

| Problem | Traditional `loop()` | Modest IoT Framework |
|---|---|---|
| **Blocking calls** | `delay()` freezes the entire sketch | Hardware timers + FreeRTOS tasks |
| **Spaghetti logic** | All code in one `loop()` function | Separated into Sensors, Device, Actuators |
| **Timing bugs** | Hand-written `millis()` flags are error-prone | Framework scheduler handles all timing |
| **Scalability** | Adding sensors means more `loop()` code | Register sensor → done |
| **Testing** | Hard to test without hardware | Host tests via pure C++ interfaces |
| **Maintainability** | Global state scattered everywhere | Encapsulated in `Device` mediator |

---

## Pattern 1: From `delay()` to Event-Driven Timing

### Before: Blocking LED Blink

The classic Arduino blink example blocks the entire sketch for 1 second per toggle:

```cpp
const int ledPin = 2;

void setup() {
    pinMode(ledPin, OUTPUT);
}

void loop() {
    digitalWrite(ledPin, HIGH);
    delay(500);  // Blocks everything for 500ms
    digitalWrite(ledPin, LOW);
    delay(500);  // Blocks everything for another 500ms
}
```

**Problems**: Nothing else can happen during `delay()`. No sensor reads, no network, no button handling.

### After: Event-Driven LED Toggle

```cpp
#include <Arduino.h>
#include <ModestIoT.h>

class Blinker : public Device {
    Led led;
    const unsigned long blinkIntervalMs;
public:
    static constexpr int TIMER_EVENT = 300;

    Blinker(int pin, unsigned long intervalMs, uint8_t timerChannel = 0)
    : Device(intervalMs, timerChannel), led(pin, false, this), blinkIntervalMs(intervalMs)
    {}

    bool start() {
        if (!appendSensorToScheduler(this, TIMER_EVENT, blinkIntervalMs, 0)) {
            return false;
        }
        return initializeAsynchronousEngine(5);
    }

    void on(Event event) override {
        if (event.identifier == TIMER_EVENT) {
            led.handle(Led::TOGGLE_LED_COMMAND);
        }
    }
};

static Blinker* app;

void setup() {
    Serial.begin(115200);
    app = new Blinker(27, 500);
    if (!app->start()) {
        Serial.println("Blinker startup failed");
        delete app;
        app = nullptr;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(60000));  // Yield to FreeRTOS
}
```

**Benefits**:
- `loop()` yields to FreeRTOS while event work runs in framework tasks.
- The LED timer is registered before the asynchronous engine starts.
- Scheduler intervals are targets, not hard real-time guarantees; other sampler work can delay an event.

---

## Pattern 2: From `millis()` Timers to Scheduler

### Before: Non-Blocking millis() Timer

A common pattern to avoid `delay()` is hand-written `millis()` timing:

```cpp
const int ledPin = 2;
const int sensorPin = 4;
unsigned long lastBlink = 0;
unsigned long lastRead = 0;
bool ledState = false;

void setup() {
    pinMode(ledPin, OUTPUT);
    pinMode(sensorPin, INPUT);
    Serial.begin(115200);
}

void loop() {
    // LED blink every 500ms
    if (millis() - lastBlink >= 500) {
        lastBlink = millis();
        ledState = !ledState;
        digitalWrite(ledPin, ledState ? HIGH : LOW);
    }

    // Sensor read every 1000ms
    if (millis() - lastRead >= 1000) {
        lastRead = millis();
        int value = analogRead(sensorPin);
        Serial.println(value);
    }

    // More timing flags for other tasks...
}
```

**Problems**: Each new timer adds more `millis()` checks, more global state, and more chances for timing bugs (overflow, drift, missed readings).

### After: Scheduler-Managed Timing

```cpp
#include <Arduino.h>
#include <ModestIoT.h>

class SensorDevice : public Device {
    Led led;
    SoilMoistureSensor sensor;
public:
    static constexpr int BLINK_EVENT = 300;

    SensorDevice(int ledPin, int sensorPin)
    : Device(500, 0), led(ledPin, false, this), sensor(sensorPin, nullptr)
    {
        sensor.setHandler(this);
    }

    bool start() {
        const bool timerRegistered = appendSensorToScheduler(this, BLINK_EVENT, 500, 0);
        const bool sensorRegistered = timerRegistered && appendSensorToScheduler(
            &sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        if (!sensorRegistered) {
            if (!rollbackSensorRegistrations()) {
                Serial.println("Sensor registration rollback failed");
            }
            return false;
        }
        return initializeAsynchronousEngine(5);
    }

    void on(Event event) override {
        if (event.identifier == BLINK_EVENT) {
            led.handle(Led::TOGGLE_LED_COMMAND);
        }
        else if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            Serial.println(sensor.getMoistureLevel());
        }
    }
};

static SensorDevice* app;

void setup() {
    Serial.begin(115200);
    app = new SensorDevice(27, 34);
    if (!app->start()) {
        Serial.println("Sensor device startup failed");
        delete app;
        app = nullptr;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(60000));
}
```

**Benefits**:
- No application `millis()` variables or timing flags.
- Each sensor and timer is registered independently.
- Scheduler intervals are targets, not hard real-time guarantees; synchronous sampler work can delay later events.

---

## Pattern 3: From Blocking Sensor Reads to Scheduled Sampling

### Before: Blocking Sensor Read

```cpp
#include <DHT.h>

DHT dht(4, DHT22);

void setup() {
    dht.begin();
    Serial.begin(115200);
}

void loop() {
    // This blocks for ~250ms while the sensor reads
    float temp = dht.readTemperature();
    float humidity = dht.readHumidity();
    Serial.printf("Temp: %.1f, Humidity: %.1f\n", temp, humidity);
    delay(2000);  // Wait before next read
}
```

**Problems**: `dht.readTemperature()` blocks the Arduino `loop()` for about 250 ms, delaying any other work performed there.

### After: Scheduler-Driven Sensor Handler

```cpp
#include <Arduino.h>
#include <ModestIoT.h>

class ClimateDevice : public Device {
    DhtSensor climateSensor;
public:
    ClimateDevice(int pin)
    : Device(2000, 0), climateSensor(pin, DhtSensor::SENSOR_MODEL_DHT22, nullptr)
    {
        climateSensor.setHandler(this);
    }

    bool start() {
        if (!appendSensorToScheduler(
                &climateSensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            return false;
        }
        return initializeAsynchronousEngine(5);
    }

    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            Serial.printf("Temp: %.1f, Humidity: %.1f\n",
                climateSensor.getTemperatureInCelsius(),
                climateSensor.getRelativeHumidityInPercentage());
        }
    }
};

static ClimateDevice* app;

void setup() {
    Serial.begin(115200);
    app = new ClimateDevice(4);
    if (!app->start()) {
        Serial.println("Climate device startup failed");
        delete app;
        app = nullptr;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(60000));
}
```

**Behavior and limits**:
- Sensor sampling and event handling run on the framework sampler task, so the Arduino `loop()` stays free.
- DHT reads execute synchronously on that sampler task and can delay other sampler-side work; the separate network task can continue.
- The framework's `DhtSensor` implements the single-wire protocol natively — no external library needed.

---

## Pattern 4: From Globals to Device-Mediated Architecture

### Before: Scattered Global State

```cpp
const int ledPin = 2;
const int sensorPin = 4;
const int buttonPin = 14;

bool ledState = false;
int sensorValue = 0;
bool buttonPressed = false;
unsigned long lastAction = 0;

void setup() {
    pinMode(ledPin, OUTPUT);
    pinMode(sensorPin, INPUT);
    pinMode(buttonPin, INPUT_PULLUP);
    Serial.begin(115200);
}

void loop() {
    // LED logic
    if (millis() - lastAction >= 500) {
        lastAction = millis();
        ledState = !ledState;
        digitalWrite(ledPin, ledState ? HIGH : LOW);
    }

    // Sensor logic
    sensorValue = analogRead(sensorPin);

    // Button logic
    if (digitalRead(buttonPin) == LOW) {
        buttonPressed = true;
        Serial.println("Button pressed!");
    }

    // More scattered logic...
}
```

**Problems**: All state is global, all logic is in `loop()`, no encapsulation, hard to test or reuse.

### After: Device as Application Mediator

```cpp
#include <Arduino.h>
#include <ModestIoT.h>

class MyDevice : public Device {
    Led led;
    SoilMoistureSensor sensor;
    Button button;
public:
    static constexpr int BLINK_EVENT = 300;

    MyDevice(int ledPin, int sensorPin, int buttonPin)
    : Device(500, 0),
    led(ledPin, false, this),
    sensor(sensorPin, nullptr),
    button(buttonPin, 50, nullptr)  // 50ms debounce
    {
        sensor.setHandler(this);
        button.setHandler(this);
    }

    bool start() {
        const bool timerRegistered = appendSensorToScheduler(this, BLINK_EVENT, 500, 0);
        const bool sensorRegistered = timerRegistered && appendSensorToScheduler(
            &sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER);
        const uint32_t buttonTriggerHandle = sensorRegistered
            ? appendSensorToTriggeringScheduler(
                &button, Button::BUTTON_PRESSED_EVENT_IDENTIFIER, FALLING)
            : 0;
        if (buttonTriggerHandle == 0) {
            if (!rollbackSensorRegistrations()) {
                Serial.println("Sensor registration rollback failed");
            }
            return false;
        }
        return initializeAsynchronousEngine(5);
    }

    void on(Event event) override {
        if (event.identifier == BLINK_EVENT) {
            led.handle(Led::TOGGLE_LED_COMMAND);
        }
        else if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            // Sensor reading available via sensor.getLatestValue()
        }
        else if (event.identifier == Button::BUTTON_PRESSED_EVENT_IDENTIFIER) {
            Serial.println("Button pressed!");
        }
    }
};

static MyDevice* app;

void setup() {
    Serial.begin(115200);
    app = new MyDevice(27, 34, 14);
    if (!app->start()) {
        Serial.println("Device startup failed");
        delete app;
        app = nullptr;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(60000));
}
```

**Benefits**:
- All state is encapsulated in `MyDevice` — no globals.
- Each component (LED, sensor, button) is a framework class with clear responsibilities.
- The `on(Event)` handler cleanly separates different event types.
- Easy to test: mock the sensors and actuators, call `on()` directly.

---

## Pattern 5: From Monolithic `loop()` to Separated Concerns

### Before: Everything in `loop()`

```cpp
#include <WiFi.h>
#include <PubSubClient.h>

const char* ssid = "MyNetwork";
const char* password = "MyPassword";
const char* mqtt_server = "192.168.1.100";

WiFiClient espClient;
PubSubClient mqttClient(espClient);

const int sensorPin = 4;
unsigned long lastRead = 0;

void setup() {
    Serial.begin(115200);
    pinMode(sensorPin, INPUT);

    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) {  // Blocks until connected!
        delay(500);
    }

    mqttClient.setServer(mqtt_server, 1883);
    while (!mqttClient.connected()) {        // Blocks until connected!
        mqttClient.connect("device-1");
        delay(500);
    }
}

void loop() {
    // Keep MQTT alive
    if (!mqttClient.connected()) {
        mqttClient.connect("device-1");
    }
    mqttClient.loop();

    // Read sensor and publish
    if (millis() - lastRead >= 2000) {
        lastRead = millis();
        int value = analogRead(sensorPin);
        char buf[50];
        snprintf(buf, sizeof(buf), "{\"value\":%d}", value);
        mqttClient.publish("sensor/data", buf);
    }
}
```

**Problems**:
- `setup()` blocks waiting for Wi-Fi and MQTT — if the network is down, the device never starts.
- `loop()` mixes MQTT keep-alive, sensor reading, and JSON serialization.
- Uses an application-level `PubSubClient` directly instead of the framework gateway abstraction.

### After: Framework-Managed Concerns

```cpp
#include <Arduino.h>
#include <ModestIoT.h>

class SensorTelemetryPackage : public TelemetryPackage {
    int32_t value;
public:
    SensorTelemetryPackage(int32_t v) : value(v) {}
    void write(TelemetryWriter& writer) const override {
        writer.field("value", value);
    }
};

class SensorDevice : public Device {
    SoilMoistureSensor sensor;
    MqttGatewayClient& gatewayClient;

    void packageAndQueueTelemetrySnapshot() {
        auto packet = std::make_unique<SensorTelemetryPackage>(
            sensor.getMoistureLevel());
        enqueueTelemetryPayload(std::move(packet));
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(
        const TelemetryPackage* payload) const override {
        if (payload == nullptr) {
            return DeliveryDisposition::PermanentFailure;
        }
        return gatewayClient.sendTelemetryRecordWithDisposition(*payload);
    }

    void maintainNetworkServices() const override {
        gatewayClient.service();
    }

public:
    SensorDevice(int sensorPin, MqttGatewayClient& client, unsigned long intervalMs)
    : Device(intervalMs, 0), sensor(sensorPin, nullptr), gatewayClient(client)
    {
        sensor.setHandler(this);
    }

    bool start() {
        if (!appendSensorToScheduler(
                &sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) {
            return false;
        }
        setTelemetryGateway(&gatewayClient);
        return initializeAsynchronousEngine(10);
    }

    void on(Event event) override {
        if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
            packageAndQueueTelemetrySnapshot();
        }
    }
};

static WiFiConnectivityDriver* wifiDriver;
static MqttGatewayClient* mqttClient;
static SensorDevice* app;

void setup() {
    Serial.begin(115200);

    // Wi-Fi connects asynchronously — setup() doesn't block
    wifiDriver = new WiFiConnectivityDriver("MyNetwork", "MyPassword");

    mqttClient = new MqttGatewayClient(
        *wifiDriver,
        wifiDriver->getNetworkSocket(),
        "192.168.1.100", 1883,
        "sensor/data", "device-1"
    );

    app = new SensorDevice(4, *mqttClient, 2000);
    if (!app->start()) {
        Serial.println("Device engine startup failed");
        delete app;
        app = nullptr;
        delete mqttClient;
        mqttClient = nullptr;
        delete wifiDriver;
        wifiDriver = nullptr;
        return;
    }
}

void loop() {
    vTaskDelay(pdMS_TO_TICKS(60000));
}
```

**Benefits**:
- `setup()` returns immediately — Wi-Fi connects in the background.
- MQTT keep-alive is handled by `maintainNetworkServices()` in the network task.
- Telemetry flows through a queue: sensor → package → queue → network task → MQTT.
- The application uses `MqttGatewayClient` and `WiFiConnectivityDriver`; the MQTT gateway itself depends on the Arduino `MQTT` library (minimum version 2.6.0).

---

## Migrating I²C Peripheral Startup

For new I²C compositions, declare one `ArduinoI2cBus` before the peripherals that borrow it, and perform hardware startup explicitly. The injected constructors are configuration-only; start the bus, start every required peripheral, register sensors, and start the asynchronous engine last:

```cpp
// Members of a concrete Device subclass, in declaration order:
ArduinoI2cBus i2cBus;
EnvironmentalGasSensor airQualitySensor;
OledDisplay statusDisplay;

// In the Device constructor initializer list:
// i2cBus(),
// airQualitySensor(i2cBus, sensorSourceId,
//     EnvironmentalGasSensor::DEFAULT_I2C_ADDRESS, this),
// statusDisplay(i2cBus, displayAddress, this)

bool start() {
    const I2cBusConfiguration busConfiguration{-1, -1, 100000};
    if (i2cBus.start(busConfiguration) != I2cStatus::Ok) return false;
    if (!airQualitySensor.start() || !statusDisplay.start()) return false;

    if (!appendSensorToScheduler(&airQualitySensor,
                                 Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER)) return false;
    if (!initializeAsynchronousEngine(10)) return false;
    return true;
}
```

Propagate startup failure to the application and do not start the engine after a failed bus or peripheral. Legacy Arduino constructors remain available for existing sketches; see `IndoorAirQualityDisplay` for a complete shared-bus composition.

## Migration Checklist

Use this checklist when migrating a sketch:

- [ ] **Remove all `delay()` calls** — replace with hardware timers via `appendSensorToScheduler()`.
- [ ] **Remove all `millis()` timing flags** — the framework scheduler handles all timing.
- [ ] **Encapsulate state in a `Device` subclass** — no more globals.
- [ ] **Replace sensor libraries** with framework sensors (`DhtSensor`, `SoilMoistureSensor`, `PulseSensor`, etc.).
- [ ] **Replace actuator code** with framework actuators (`Led`, `ServoMotor`, `CharacterLcdDisplay`, etc.).
- [ ] **Replace blocking network code** with `WiFiConnectivityDriver` and `MqttGatewayClient`.
- [ ] **Move all logic out of `loop()`** — `loop()` should only contain `vTaskDelay()`.
- [ ] **Handle events in `on(Event)`** — one handler per event type.
- [ ] **Use `TelemetryPackage`** for sensor data sent to the cloud.
- [ ] **Test with Serial Monitor** — verify event flow matches expectations.

---

## Key Concepts Mapping

| Traditional Arduino | Modest IoT Framework |
|---|---|
| `delay(ms)` | Hardware timer + `appendSensorToScheduler()` |
| `millis()` timing flags | `Device` scheduler with event identifiers |
| Global variables | Fields in `Device` subclass |
| `loop()` body | `on(Event)` handler |
| `digitalWrite()` | `Led` actuator with commands |
| `analogRead()` | `SoilMoistureSensor` with scheduled reads |
| DHT library | `DhtSensor` (native implementation) |
| Servo library | `ServoMotor` (native LEDC PWM) |
| LCD I2C library | `CharacterLcdDisplay` (native I²C protocol) |
| `PubSubClient` | `MqttGatewayClient` |
| Blocking Wi-Fi connect | `WiFiConnectivityDriver` (async) |
| Manual JSON serialization | `TelemetryPackage` + `write(TelemetryWriter&)` |

---

## Next Steps

After migrating your sketch:

1. **Review the [Quick Start Guide](./quick-start.md)** for the complete onboarding flow.
2. **Check the [examples](../examples/) directory** for reference implementations of common patterns.
3. **Read the [Troubleshooting Guide](./troubleshooting.md)** if you encounter issues during migration.
4. **Explore the [full README](../README.md)** for architecture overview and component documentation.
