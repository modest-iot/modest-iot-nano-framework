#include <time.h>
#include "MqttGatewayClient.h"
#include "Device.h"
#include "WiFiConnectivityDriver.h"
#include "TelemetryPackage.h"
#include "Command.h"
#include "JsonTelemetryWriter.h"
#include "ModestLog.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

std::vector<std::string> capturedLogMessages;

void captureLogMessage(const int, const char*, const char* format, va_list arguments) {
    char message[256];
    std::vsnprintf(message, sizeof(message), format, arguments);
    capturedLogMessages.emplace_back(message);
}

// Mock Transport Driver for testing gateway behavior in isolation
class MockConnectivityDriver : public ConnectivityDriver {
private:
    bool linkConnected = true;

public:
    int connectCalls = 0;

    void setLinkConnected(bool connected) {
        linkConnected = connected;
    }

    void connect() override {
        connectCalls++;
    }

    [[nodiscard]] bool isConnected() override {
        return linkConnected;
    }

    [[nodiscard]] bool canTransmit() override {
        return linkConnected;
    }

    bool transmit(const char* target, const char* data) override {
        (void)target;
        (void)data;
        return linkConnected;
    }
};

// Mock concrete telemetry package for testing serialization and dispatch
class SampleTelemetryPackage : public TelemetryPackage {
private:
    int32_t sensorId;
    float readingValue;

public:
    SampleTelemetryPackage(int id, float value)
        : sensorId(id), readingValue(value) {}

    ~SampleTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field("id", sensorId);
        writer.field("value", readingValue);
    }
};

class OversizedTelemetryPackage : public TelemetryPackage {
private:
    char payload[600];

public:
    OversizedTelemetryPackage() {
        std::memset(payload, 'x', sizeof(payload) - 1);
        payload[sizeof(payload) - 1] = '\0';
    }

    void write(TelemetryWriter& writer) const override {
        writer.field("payload", payload);
    }
};

// Mock Device for testing incoming command delivery via enqueueCommand()
class MockDevice : public Device {
public:
    int lastCommandId = -1;
    int handleCallCount = 0;
    int enqueueCommandCallCount = 0;
    int lastEnqueuedCommandId = -1;
    int32_t lastEnqueuedPayload = 0;
    bool acceptCommands = true;

    MockDevice() : Device(100) {}

    void on(Event event) override {
        (void)event;
        // No-op for tests
    }

    void handle(const Command command) override {
        lastCommandId = command.identifier;
        handleCallCount++;
    }

    // Override enqueueCommand to track calls without FreeRTOS queue
    bool enqueueCommand(CommandHandler* targetHandler, Command command) override {
        (void)targetHandler;
        enqueueCommandCallCount++;
        if (!acceptCommands) {
            return false;
        }

        lastEnqueuedCommandId = command.identifier;
        lastEnqueuedPayload = command.payload;
        return true;
    }

    void reset() {
        lastCommandId = -1;
        handleCallCount = 0;
        enqueueCommandCallCount = 0;
        lastEnqueuedCommandId = -1;
        lastEnqueuedPayload = 0;
        acceptCommands = true;
    }
};

} // anonymous namespace

[[nodiscard]] int main() {
    std::printf("Running MqttGatewayClient & Wi-Fi Reconnection Tests...\n");

    // =========================================================================
    // Test 1: Successful Connection, Publishing, and Keep-Alive Servicing
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883, "telemetry/vitals", "Node-01");

        assert(!gateway.isConnected());
        assert(gateway.getClientState() == MQTT_DISCONNECTED);

        SampleTelemetryPackage package(42, 23.5f);
        bool sent = gateway.sendTelemetryRecord(package);

        assert(sent);
        assert(gateway.isConnected());
        assert(MQTTClient::connectAttemptCount == 1);
        assert(MQTTClient::lastClientId == "Node-01");
        assert(MQTTClient::publishCount == 1);
        assert(MQTTClient::lastTopic == "telemetry/vitals");
        assert(MQTTClient::lastPayload.find("\"id\":42") != std::string::npos);
        assert(MQTTClient::lastPayload.find("\"value\":23.5") != std::string::npos);
        // Verify envelope metadata is present
        assert(MQTTClient::lastPayload.find("\"timestamp\":") != std::string::npos);
        assert(MQTTClient::lastPayload.find("\"sequence\":") != std::string::npos);
        assert(MQTTClient::loopCount == 1);

        // Verify service() / loop() executes keep-alive without publishing new data
        gateway.service();
        assert(MQTTClient::loopCount == 2);
        assert(MQTTClient::publishCount == 1); // No new publish

        gateway.loop();
        assert(MQTTClient::loopCount == 3);
        assert(MQTTClient::publishCount == 1);
    }

    // =========================================================================
    // Test 2: MQTT Reconnect Rate-Limiting & Backoff during Broker Outage
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 10000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883, "telemetry/vitals", "Node-02");
        gateway.setReconnectInterval(5000);
        assert(gateway.getReconnectInterval() == 5000);

        // Simulate broker refusal / timeout
        MQTTClient::simulateConnectFailure = true;

        SampleTelemetryPackage package(1, 10.0f);

        // First attempt at t = 10000ms: Should attempt connect and fail
        bool sent1 = gateway.sendTelemetryRecord(package);
        assert(!sent1);
        assert(MQTTClient::connectAttemptCount == 1);
        assert(!gateway.isConnected());

        // Second attempt at t = 11000ms (+1000ms, cooldown not elapsed): Must NOT attempt connect
        fakeMillis = 11000;
        bool sent2 = gateway.sendTelemetryRecord(package);
        assert(!sent2);
        assert(MQTTClient::connectAttemptCount == 1); // Connect count remains 1

        // Third attempt at t = 14999ms (+4999ms, cooldown not elapsed): Must NOT attempt connect
        fakeMillis = 14999;
        gateway.service();
        assert(MQTTClient::connectAttemptCount == 1);

        // Fourth attempt at t = 15001ms (+5001ms, cooldown elapsed): Should attempt connect
        fakeMillis = 15001;
        gateway.service();
        assert(MQTTClient::connectAttemptCount == 2); // Connect attempted again

        // Broker recovers at t = 20002ms
        fakeMillis = 20002;
        MQTTClient::simulateConnectFailure = false;
        bool sent3 = gateway.sendTelemetryRecord(package);
        assert(sent3);
        assert(MQTTClient::connectAttemptCount == 3);
        assert(gateway.isConnected());
        assert(MQTTClient::publishCount == 1);
    }

    // =========================================================================
    // Test 3: Transport Link Down Gating & Recovery Trigger
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 30000;

        MockConnectivityDriver mockDriver;
        mockDriver.setLinkConnected(false); // Transport is down
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883, "telemetry/status", "Node-03");

        SampleTelemetryPackage package(99, 0.0f);
        bool sent = gateway.sendTelemetryRecord(package);
        assert(!sent);
        assert(mockDriver.connectCalls == 1); // Triggered link recovery
        assert(MQTTClient::connectAttemptCount == 0); // Did not attempt broker connection while transport down

        // Service while transport down
        gateway.service();
        assert(mockDriver.connectCalls == 2);
        assert(MQTTClient::connectAttemptCount == 0);

        // Transport comes back up
        mockDriver.setLinkConnected(true);
        sent = gateway.sendTelemetryRecord(package);
        assert(sent);
        assert(MQTTClient::connectAttemptCount == 1);
        assert(MQTTClient::publishCount == 1);
    }

    // =========================================================================
    // Test 4: WiFiConnectivityDriver Reconnect Backoff & Re-Arming
    // =========================================================================
    {
        WiFiClass::resetMockState();
        fakeMillis = 50000;

        WiFiConnectivityDriver wifiDriver("TestSSID", "TestPassword");
        wifiDriver.setReconnectInterval(10000);
        assert(wifiDriver.getReconnectInterval() == 10000);

        WiFi.setStatus(WL_DISCONNECTED);
        assert(!wifiDriver.isConnected());
        assert(!wifiDriver.canTransmit());

        // First connect attempt at t = 50000ms: Should invoke WiFi.begin()
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 1);
        assert(WiFiClass::lastBeginSsid == "TestSSID");
        assert(WiFiClass::lastBeginPassword == "TestPassword");

        // Immediate subsequent connect calls while disconnected at t = 52000ms: Should be throttled
        fakeMillis = 52000;
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 1);

        fakeMillis = 59999;
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 1);

        // Cooldown expires at t = 60001ms: Should re-trigger WiFi.begin()
        fakeMillis = 60001;
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 2);

        // Wi-Fi successfully connects
        WiFi.setStatus(WL_CONNECTED);
        assert(wifiDriver.isConnected());
        assert(wifiDriver.canTransmit());

        // Subsequent connect() when already connected: No-op
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 2);

        // Wi-Fi disconnects again at t = 80000ms
        WiFi.setStatus(WL_DISCONNECTED);
        assert(!wifiDriver.isConnected());
        fakeMillis = 80000;
        wifiDriver.connect();
        assert(WiFiClass::beginCallCount == 3);
    }

    // =========================================================================
    // Test 5: Gateway Send Statistics Tracking
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883, "telemetry/stats", "Node-04");

        // Initial statistics should be zero
        GatewayStatistics stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 0);

        // Successful send
        SampleTelemetryPackage package(1, 1.0f);
        bool sent = gateway.sendTelemetryRecord(package);
        assert(sent);

        stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 1);
        assert(stats.sendsFailed == 0);

        // Another successful send
        SampleTelemetryPackage package2(2, 2.0f);
        sent = gateway.sendTelemetryRecord(package2);
        assert(sent);

        stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 2);
        assert(stats.sendsFailed == 0);

        // Simulate transport failure
        mockDriver.setLinkConnected(false);
        SampleTelemetryPackage package3(3, 3.0f);
        sent = gateway.sendTelemetryRecord(package3);
        assert(!sent);

        stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 2);
        assert(stats.sendsFailed == 1);

        // Another failure
        SampleTelemetryPackage package4(4, 4.0f);
        sent = gateway.sendTelemetryRecord(package4);
        assert(!sent);

        stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 2);
        assert(stats.sendsFailed == 2);
    }

    // =========================================================================
    // Test 6: Bounded Serialization Buffer - Oversized Payload
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883, "telemetry/buffer", "Node-05");

        // Normal payload should succeed
        SampleTelemetryPackage package(42, 23.5f);
        bool sent = gateway.sendTelemetryRecord(package);
        assert(sent);
        assert(MQTTClient::publishCount == 1);

        GatewayStatistics stats = gateway.getStatistics();
        assert(stats.sendsSucceeded == 1);
        assert(stats.sendsFailed == 0);
    }

    // =========================================================================
    // Test 7: Subscribe topic stored and returned
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-06");

        assert(gateway.getSubscribeTopic() != nullptr);
        assert(std::string(gateway.getSubscribeTopic()) == "commands/in");
    }

    // =========================================================================
    // Test 8: Legacy constructor has no subscribe topic
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "Node-07");

        assert(gateway.getSubscribeTopic() == nullptr);
    }

    // =========================================================================
    // Test 9: Subscribe on successful connection
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-08");

        // Trigger connection via send
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        assert(MQTTClient::subscribeCount == 1);
        assert(MQTTClient::lastSubscribeTopic == "commands/in");
        assert(MQTTClient::lastSubscribeQos == 0);
        assert(gateway.isCommandSubscriptionReady());
    }

    // =========================================================================
    // Test 10: Incoming command JSON parsed and delivered via enqueueCommand
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-09");

        // Connect first
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);
        assert(gateway.isConnected());

        // Simulate incoming command: {"commandId": 5}
        MQTTClient::simulateIncomingMessage("commands/in", "{\"commandId\":5}");

        // Process via service() -> mqttClient.loop() -> callback -> enqueueCommand.
        gateway.service();

        assert(mockDevice.enqueueCommandCallCount == 1);
        assert(mockDevice.handleCallCount == 0);
        assert(mockDevice.lastEnqueuedCommandId == 5);
    }

    // =========================================================================
    // Test 11: Multiple commands delivered sequentially
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-10");

        // Connect
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        // First command
        MQTTClient::simulateIncomingMessage("commands/in", "{\"commandId\":10}");
        gateway.service();
        assert(mockDevice.enqueueCommandCallCount == 1);
        assert(mockDevice.handleCallCount == 0);
        assert(mockDevice.lastEnqueuedCommandId == 10);

        // Second command
        MQTTClient::simulateIncomingMessage("commands/in", "{\"commandId\":20}");
        gateway.service();
        assert(mockDevice.enqueueCommandCallCount == 2);
        assert(mockDevice.handleCallCount == 0);
        assert(mockDevice.lastEnqueuedCommandId == 20);
    }

    // =========================================================================
    // Test 12: Missing commandId field is ignored
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-11");

        // Connect
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        // Send malformed JSON without commandId
        MQTTClient::simulateIncomingMessage("commands/in", "{\"otherField\":\"value\"}");
        gateway.service();

        // Handler should NOT have been called
        assert(mockDevice.enqueueCommandCallCount == 0);
        assert(mockDevice.handleCallCount == 0);
    }

    // =========================================================================
    // Test 13: Invalid JSON is ignored
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-12");

        // Connect
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        // Send invalid JSON
        MQTTClient::simulateIncomingMessage("commands/in", "not json at all");
        gateway.service();

        // Handler should NOT have been called
        assert(mockDevice.enqueueCommandCallCount == 0);
        assert(mockDevice.handleCallCount == 0);
    }

    // =========================================================================
    // Test 14: Publish-only mode does not subscribe
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "Node-13");

        // Connect
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        // Subscribe should NOT have been called
        assert(MQTTClient::subscribeCount == 0);
        assert(!gateway.isCommandSubscriptionReady());
    }

    // =========================================================================
    // Test 15: QoS and retained default values
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "Node-14");

        assert(gateway.getPublishQoSLevel() == 0);
        assert(gateway.getSubscribeQoSLevel() == 0);
        assert(gateway.getRetainedFlag() == false);
    }

    // =========================================================================
    // Test 16: QoS and retained setter/getter round-trip
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "Node-15");

        gateway.setPublishQoSLevel(1);
        gateway.setSubscribeQoSLevel(2);
        gateway.setRetainedFlag(true);

        assert(gateway.getPublishQoSLevel() == 1);
        assert(gateway.getSubscribeQoSLevel() == 2);
        assert(gateway.getRetainedFlag() == true);

        gateway.setPublishQoSLevel(0);
        gateway.setRetainedFlag(false);

        assert(gateway.getPublishQoSLevel() == 0);
        assert(gateway.getRetainedFlag() == false);
    }

    // =========================================================================
    // Test 17: Publish with QoS 1
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", nullptr, nullptr, "Node-16",
                                   1, 0, false);

        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        assert(MQTTClient::publishCount == 1);
        assert(MQTTClient::lastPublishQos == 1);
        assert(MQTTClient::lastPublishRetained == false);
    }

    // =========================================================================
    // Test 18: Publish with retained flag
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", nullptr, nullptr, "Node-17",
                                   0, 0, true);

        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        assert(MQTTClient::publishCount == 1);
        assert(MQTTClient::lastPublishQos == 0);
        assert(MQTTClient::lastPublishRetained == true);
    }

    // =========================================================================
    // Test 19: Subscribe with QoS 1
    // =========================================================================
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                   "telemetry/out", "commands/in", &mockDevice, "Node-18",
                                   0, 1, false);

        // Trigger connection via send
        SampleTelemetryPackage package(1, 1.0f);
        gateway.sendTelemetryRecord(package);

        assert(MQTTClient::subscribeCount == 1);
        assert(MQTTClient::lastSubscribeTopic == "commands/in");
        assert(MQTTClient::lastSubscribeQos == 1);
    }

    // Test 20: Concurrent gateway instances route commands to their own devices
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver firstDriver;
        MockConnectivityDriver secondDriver;
        Client firstSocket;
        Client secondSocket;
        MockDevice firstDevice;
        MockDevice secondDevice;
        MqttGatewayClient firstGateway(firstDriver, firstSocket, "192.168.1.100", 1883,
                                       "telemetry/first", "commands/first", &firstDevice, "Node-20");
        MqttGatewayClient secondGateway(secondDriver, secondSocket, "192.168.1.100", 1883,
                                        "telemetry/second", "commands/second", &secondDevice, "Node-21");

        SampleTelemetryPackage package(1, 1.0f);
        assert(firstGateway.sendTelemetryRecord(package));
        assert(secondGateway.sendTelemetryRecord(package));

        MQTTClient::simulateIncomingMessage("commands/first", "{\"commandId\":31}");
        firstGateway.service();
        assert(firstDevice.enqueueCommandCallCount == 1);
        assert(firstDevice.lastEnqueuedCommandId == 31);
        assert(secondDevice.enqueueCommandCallCount == 0);

        MQTTClient::simulateIncomingMessage("commands/second", "{\"commandId\":32}");
        secondGateway.service();
        assert(firstDevice.enqueueCommandCallCount == 1);
        assert(secondDevice.enqueueCommandCallCount == 1);
        assert(secondDevice.lastEnqueuedCommandId == 32);
        assert(firstDevice.handleCallCount == 0);
        assert(secondDevice.handleCallCount == 0);
    }

    // Test 21: Rejected command admission is visible in gateway statistics
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        mockDevice.acceptCommands = false;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice, "Node-22");

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));
        MQTTClient::simulateIncomingMessage("commands/in", "{\"commandId\":42}");
        gateway.service();

        assert(mockDevice.enqueueCommandCallCount == 1);
        assert(mockDevice.handleCallCount == 0);
        assert(gateway.getStatistics().commandsRejected == 1);
    }

    // Test 22: A telemetry payload too large for serialization is permanent
    {
        MQTTClient::resetMockState();
        capturedLogMessages.clear();
        modest_iot::setLogSink(captureLogMessage);
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", nullptr, nullptr, "Node-23");
        OversizedTelemetryPackage package;
        assert(gateway.sendTelemetryRecordWithDisposition(package) ==
               DeliveryDisposition::PermanentFailure);
        assert(gateway.getStatistics().sendsFailed == 1);
        assert(MQTTClient::publishCount == 0);
        assert(capturedLogMessages.size() == 1);
        assert(capturedLogMessages[0].find("Buffer overflow writing string field: payload") !=
               std::string::npos);
        modest_iot::setLogSink(nullptr);
    }

    // Test 23: A broker connection failure has one specific warning, not a duplicate summary
    {
        MQTTClient::resetMockState();
        capturedLogMessages.clear();
        modest_iot::setLogSink(captureLogMessage);
        MQTTClient::simulateConnectFailure = true;
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", nullptr, nullptr, "Node-24");
        SampleTelemetryPackage package(1, 1.0f);
        assert(!gateway.sendTelemetryRecord(package));
        assert(capturedLogMessages.size() == 1);
        assert(capturedLogMessages[0].find("Failed to connect to MQTT broker") != std::string::npos);
        assert(capturedLogMessages[0].find("broker not connected") == std::string::npos);
        modest_iot::setLogSink(nullptr);
    }

    // Test 24: MQTT protocol and network timeouts are finite and configurable
    {
        MQTTClient::resetMockState();
        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", nullptr, nullptr, "Node-25");
        assert(gateway.getOperationTimeoutMilliseconds() == 5000);
        assert(MQTTClient::lastTimeoutMilliseconds == 5000);
        assert(fakeSocket.getTimeoutMilliseconds() == 5000);
        assert(gateway.setOperationTimeoutMilliseconds(1250));
        assert(gateway.getOperationTimeoutMilliseconds() == 1250);
        assert(MQTTClient::lastTimeoutMilliseconds == 1250);
        assert(fakeSocket.getTimeoutMilliseconds() == 1250);
        assert(!gateway.setOperationTimeoutMilliseconds(0));
        assert(gateway.getOperationTimeoutMilliseconds() == 1250);
    }

    // Test 25: command subscription readiness clears when transport is lost
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice, "Node-26");

        assert(!gateway.isCommandSubscriptionReady());
        gateway.service();
        assert(gateway.isCommandSubscriptionReady());

        mockDriver.setLinkConnected(false);
        gateway.service();
        assert(!gateway.isCommandSubscriptionReady());
    }

    // Test 26: command subscription readiness requires broker acceptance
    {
        MQTTClient::resetMockState();
        MQTTClient::simulateSubscribeFailure = true;
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice, "Node-27");

        assert(!gateway.isCommandSubscriptionReady());
        gateway.service();
        assert(MQTTClient::subscribeCount == 0);
        assert(!gateway.isCommandSubscriptionReady());
    }

    // Test 27: Invalid present command payloads are rejected; omitted payloads default to zero
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice, "Node-28");

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));

        MQTTClient::simulateIncomingMessage(
            "commands/in", "{\"commandId\":50,\"note\":\"payload\"}");
        gateway.service();
        assert(mockDevice.enqueueCommandCallCount == 1);
        assert(mockDevice.lastEnqueuedCommandId == 50);
        assert(mockDevice.lastEnqueuedPayload == 0);

        MQTTClient::simulateIncomingMessage(
            "commands/in", "{\"commandId\":51,\"payload\":-2147483648}");
        gateway.service();
        assert(mockDevice.enqueueCommandCallCount == 2);
        assert(mockDevice.lastEnqueuedPayload == (-2147483647 - 1));

        MQTTClient::simulateIncomingMessage(
            "commands/in", "{\"commandId\":60,\"payload\":2147483647}");
        gateway.service();
        assert(mockDevice.enqueueCommandCallCount == 3);
        assert(mockDevice.lastEnqueuedPayload == 2147483647);

        const char* invalidMessages[] = {
            "{\"commandId\":52,\"payload\":\"not-an-integer\"}",
            "{\"commandId\":53,\"payload\":1.5}",
            "{\"commandId\":54,\"payload\":null}",
            "{\"commandId\":55,\"payload\":2147483648}",
            "{\"commandId\":56,\"payload\":-2147483649}",
            "{\"commandId\":57,\"payload\":1x}",
            "{\"commandId\":58,\"payload\":}",
            "{\"commandId\":59,\"payload\"}"
        };
        for (const char* message : invalidMessages) {
            MQTTClient::simulateIncomingMessage("commands/in", message);
            gateway.service();
            assert(mockDevice.enqueueCommandCallCount == 3);
            assert(mockDevice.handleCallCount == 0);
        }

        assert(gateway.getStatistics().commandsRejected ==
               sizeof(invalidMessages) / sizeof(invalidMessages[0]));
    }

    // Test 28: Invalid constructor QoS values are not accepted
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice,
                                  "Node-invalid-publish-qos", 3, 0);

        assert(!gateway.isQoSConfigurationValid());
        assert(gateway.getPublishQoSLevel() == 0);
        gateway.service();
        assert(MQTTClient::connectAttemptCount == 0);

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecordWithDisposition(package) ==
               DeliveryDisposition::PermanentFailure);
        assert(MQTTClient::publishCount == 0);
        assert(MQTTClient::subscribeCount == 0);

        assert(gateway.trySetPublishQoSLevel(2));
        assert(gateway.isQoSConfigurationValid());
        assert(gateway.sendTelemetryRecordWithDisposition(package) == DeliveryDisposition::Delivered);
        assert(MQTTClient::lastPublishQos == 2);
        assert(MQTTClient::lastSubscribeQos == 0);
    }

    // Test 29: Invalid subscription QoS in the full constructor blocks gateway operations
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "commands/in", &mockDevice,
                                  "Node-invalid-subscribe-qos", 1, 3);

        assert(!gateway.isQoSConfigurationValid());
        assert(gateway.getSubscribeQoSLevel() == 0);
        gateway.service();
        assert(MQTTClient::connectAttemptCount == 0);

        assert(gateway.trySetSubscribeQoSLevel(2));
        assert(gateway.isQoSConfigurationValid());

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecordWithDisposition(package) == DeliveryDisposition::Delivered);
        assert(MQTTClient::lastPublishQos == 1);
        assert(MQTTClient::lastSubscribeQos == 2);
    }

    // Test 30: Invalid QoS updates leave accepted levels unchanged
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "Node-invalid-setter-qos");

        for (uint8_t qosLevel = 0; qosLevel <= 2; ++qosLevel) {
            assert(gateway.trySetPublishQoSLevel(qosLevel));
            assert(gateway.trySetSubscribeQoSLevel(qosLevel));
            assert(gateway.getPublishQoSLevel() == qosLevel);
            assert(gateway.getSubscribeQoSLevel() == qosLevel);
        }

        assert(!gateway.trySetPublishQoSLevel(3));
        gateway.setPublishQoSLevel(255);
        assert(gateway.getPublishQoSLevel() == 2);

        assert(!gateway.trySetSubscribeQoSLevel(255));
        gateway.setSubscribeQoSLevel(3);
        assert(gateway.getSubscribeQoSLevel() == 2);
        assert(gateway.isQoSConfigurationValid());

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));
        assert(MQTTClient::lastPublishQos == 2);
    }

    // Test 31: Invalid QoS in the legacy constructor is observable and blocks publishing
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/out", "Node-invalid-legacy-qos", 255);

        assert(!gateway.isQoSConfigurationValid());
        assert(gateway.getPublishQoSLevel() == 0);
        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecordWithDisposition(package) ==
               DeliveryDisposition::PermanentFailure);
        assert(MQTTClient::connectAttemptCount == 0);
        assert(MQTTClient::publishCount == 0);
    }

    // Test 32: MQTT connection strings are copied and remain stable after caller mutation
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        char brokerHost[40] = "broker.example.test";
        char publishTopic[40] = "telemetry/original";
        char subscribeTopic[40] = "commands/original";
        char clientIdentifier[40] = "Node-original";
        MqttGatewayClient gateway(mockDriver, fakeSocket, brokerHost, 1883,
                                  publishTopic, subscribeTopic, &mockDevice, clientIdentifier);

        std::strcpy(brokerHost, "changed.example.test");
        std::strcpy(publishTopic, "telemetry/changed");
        std::strcpy(subscribeTopic, "commands/changed");
        std::strcpy(clientIdentifier, "Node-changed");

        assert(gateway.isNetworkConfigurationValid());
        assert(MQTTClient::beginCallCount == 1);
        assert(MQTTClient::lastServerHost == "broker.example.test");
        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));
        assert(MQTTClient::lastClientId == "Node-original");
        assert(MQTTClient::lastTopic == "telemetry/original");
        assert(MQTTClient::lastSubscribeTopic == "commands/original");
        assert(std::string(gateway.getSubscribeTopic()) == "commands/original");
    }

    // Test 33: MQTT connection-string capacities and invalid configuration are enforced
    {
        char maximumBroker[MqttGatewayClient::MAX_BROKER_HOST_LENGTH + 1];
        std::memset(maximumBroker, 'b', sizeof(maximumBroker) - 1);
        maximumBroker[sizeof(maximumBroker) - 1] = '\0';
        char maximumTopic[MqttGatewayClient::MAX_TOPIC_LENGTH + 1];
        std::memset(maximumTopic, 't', sizeof(maximumTopic) - 1);
        maximumTopic[sizeof(maximumTopic) - 1] = '\0';
        char maximumClientId[MqttGatewayClient::MAX_CLIENT_IDENTIFIER_LENGTH + 1];
        std::memset(maximumClientId, 'c', sizeof(maximumClientId) - 1);
        maximumClientId[sizeof(maximumClientId) - 1] = '\0';

        MQTTClient::resetMockState();
        fakeMillis = 1000;
        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient boundaryGateway(mockDriver, fakeSocket, maximumBroker, 1883,
                                          maximumTopic, maximumClientId);
        assert(boundaryGateway.isNetworkConfigurationValid());
        assert(MQTTClient::lastServerHost.size() == MqttGatewayClient::MAX_BROKER_HOST_LENGTH);
        SampleTelemetryPackage package(1, 1.0f);
        assert(boundaryGateway.sendTelemetryRecord(package));
        assert(MQTTClient::lastTopic.size() == MqttGatewayClient::MAX_TOPIC_LENGTH);
        assert(MQTTClient::lastClientId.size() == MqttGatewayClient::MAX_CLIENT_IDENTIFIER_LENGTH);

        char oversizedBroker[MqttGatewayClient::MAX_BROKER_HOST_LENGTH + 2];
        std::memset(oversizedBroker, 'b', sizeof(oversizedBroker) - 1);
        oversizedBroker[sizeof(oversizedBroker) - 1] = '\0';
        char oversizedTopic[MqttGatewayClient::MAX_TOPIC_LENGTH + 2];
        std::memset(oversizedTopic, 't', sizeof(oversizedTopic) - 1);
        oversizedTopic[sizeof(oversizedTopic) - 1] = '\0';
        char oversizedClientId[MqttGatewayClient::MAX_CLIENT_IDENTIFIER_LENGTH + 2];
        std::memset(oversizedClientId, 'c', sizeof(oversizedClientId) - 1);
        oversizedClientId[sizeof(oversizedClientId) - 1] = '\0';

        const auto assertInvalidConfiguration = [](const char* broker, const uint16_t port,
                                                    const char* telemetryTopic, const char* commandTopic,
                                                    Device* target, const char* clientId) {
            MQTTClient::resetMockState();
            MockConnectivityDriver driver;
            Client socket;
            MqttGatewayClient gateway(driver, socket, broker, port, telemetryTopic,
                                      commandTopic, target, clientId);
            assert(!gateway.isNetworkConfigurationValid());
            assert(MQTTClient::beginCallCount == 0);
            gateway.service();
            SampleTelemetryPackage invalidPackage(1, 1.0f);
            assert(gateway.sendTelemetryRecordWithDisposition(invalidPackage) ==
                   DeliveryDisposition::PermanentFailure);
            assert(MQTTClient::connectAttemptCount == 0);
            assert(MQTTClient::publishCount == 0);
            assert(MQTTClient::subscribeCount == 0);
        };

        MockDevice targetDevice;
        assertInvalidConfiguration(oversizedBroker, 1883, "telemetry/out", nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, oversizedTopic, nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", nullptr, nullptr,
                                   oversizedClientId);
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", oversizedTopic,
                                   &targetDevice, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", "commands/in",
                                   nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 0, "telemetry/out", nullptr, nullptr, "Node");
        assertInvalidConfiguration("", 1883, "telemetry/out", nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "", nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", "", &targetDevice, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", nullptr, nullptr, "");
        assertInvalidConfiguration(nullptr, 1883, "telemetry/out", nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, nullptr, nullptr, nullptr, "Node");
        assertInvalidConfiguration("broker.example.test", 1883, "telemetry/out", nullptr, nullptr, nullptr);
    }

    // Test 34: runtime configuration cannot change after MQTT service begins
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MockDevice mockDevice;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/configuration", "commands/configuration", &mockDevice,
                                  "Node-configuration-freeze", 0, 0, false);

        assert(gateway.trySetReconnectInterval(2500));
        assert(gateway.trySetPublishQoSLevel(1));
        assert(gateway.trySetSubscribeQoSLevel(1));
        assert(gateway.trySetRetainedFlag(true));
        assert(gateway.setOperationTimeoutMilliseconds(1200));
        assert(fakeSocket.getTimeoutMilliseconds() == 1200);

        gateway.service();
        assert(gateway.isCommandSubscriptionReady());

        assert(!gateway.trySetReconnectInterval(9000));
        gateway.setReconnectInterval(9000);
        assert(!gateway.trySetPublishQoSLevel(2));
        assert(!gateway.trySetSubscribeQoSLevel(2));
        assert(!gateway.trySetRetainedFlag(false));
        gateway.setRetainedFlag(false);
        assert(!gateway.setOperationTimeoutMilliseconds(3500));

        assert(gateway.getReconnectInterval() == 2500);
        assert(gateway.getPublishQoSLevel() == 1);
        assert(gateway.getSubscribeQoSLevel() == 1);
        assert(gateway.getRetainedFlag());
        assert(gateway.getOperationTimeoutMilliseconds() == 1200);
        assert(fakeSocket.getTimeoutMilliseconds() == 1200);
        assert(MQTTClient::lastTimeoutMilliseconds == 1200);

        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));
        assert(MQTTClient::lastPublishQos == 1);
        assert(MQTTClient::lastPublishRetained);
    }

    // Test 35: the first publish also freezes runtime MQTT configuration
    {
        MQTTClient::resetMockState();
        fakeMillis = 1000;

        MockConnectivityDriver mockDriver;
        Client fakeSocket;
        MqttGatewayClient gateway(mockDriver, fakeSocket, "192.168.1.100", 1883,
                                  "telemetry/configuration", "Node-publish-freeze");
        SampleTelemetryPackage package(1, 1.0f);
        assert(gateway.sendTelemetryRecord(package));

        assert(!gateway.trySetReconnectInterval(1000));
        assert(!gateway.trySetRetainedFlag(true));
        gateway.setReconnectInterval(1000);
        gateway.setRetainedFlag(true);
        assert(gateway.getReconnectInterval() == 5000);
        assert(!gateway.getRetainedFlag());
    }

    std::printf("All MqttGatewayClient and WiFi Reconnection tests passed successfully!\n");
    return 0;
}
