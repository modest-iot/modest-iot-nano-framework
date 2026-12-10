#include <time.h>
/**
 * @file test.cpp
 * @brief Host tests for BleGatewayClient BLE NUS telemetry gateway.
 * @ingroup gateway_module
 * @date 2026-11-11
 * @version 1.0
 */

#include "BleGatewayClient.h"
#include "BleConnectivityDriver.h"
#include "TelemetryPackage.h"
#include "ModestLog.h"
#include <Arduino.h>
#include <BLE.h>
#include "JsonTelemetryWriter.h"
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

/**
 * @brief Minimal telemetry payload for testing serialization.
 */
class TestTelemetryPayload : public TelemetryPackage {
protected:
    void write(TelemetryWriter& writer) const override {
        writer.field("temperature", 24.5f);
        writer.field("humidity", 65.0f);
    }
};

class OversizedTelemetryPayload : public TelemetryPackage {
protected:
    void write(TelemetryWriter& writer) const override {
        char oversizedValue[600];
        std::memset(oversizedValue, 'x', sizeof(oversizedValue) - 1);
        oversizedValue[sizeof(oversizedValue) - 1] = '\0';
        writer.field("payload", oversizedValue);
    }
};

} // namespace

[[nodiscard]] int main() {
    // 1. Constructor initializes statistics to zero
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        BleGatewayClient gatewayClient(driver);

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 0);
        assert(!gatewayClient.isConnected());
    }

    // 2. sendTelemetryRecord fails when BLE peer is not connected
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        TestTelemetryPayload payload;
        capturedLogMessages.clear();
        modest_iot::setLogSink(captureLogMessage);
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::RetryableFailure);
        assert(capturedLogMessages.size() == 1);
        assert(capturedLogMessages[0] == "BLE peer not connected; send attempt failed");
        assert(capturedLogMessages[0].find("dropped") == std::string::npos);
        modest_iot::setLogSink(nullptr);

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 1);
    }

    // 3. sendTelemetryRecord succeeds when BLE peer is connected
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        // Simulate central peer connection
        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));
        assert(gatewayClient.isConnected());

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::AcceptedUnconfirmed);

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 1);
        assert(stats.sendsFailed == 0);

        // Verify the TX characteristic received the JSON payload with newline
        // service accessed via shared BLEService::characteristics
        // txChar accessed via shared BLECharacteristic::value
        std::string value = *BLECharacteristic::value;
        assert(value.find("\"temperature\"") != std::string::npos);
        assert(value.find("\"humidity\"") != std::string::npos);
        assert(value.back() == '\n'); // JSON lines framing
        assert(*BLECharacteristic::notifyCount == 1);
    }

    // 4. Multiple telemetry records increment statistics correctly
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));

        TestTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecord(payload));
        assert(gatewayClient.sendTelemetryRecord(payload));
        assert(gatewayClient.sendTelemetryRecord(payload));

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 3);
        assert(stats.sendsFailed == 0);
    }

    // 5. service() restarts advertising when peer disconnected and not advertising
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));

        // Simulate disconnection
        (*BLEServer::onDisconnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"), 0x01);
        assert(driver.isAdvertising()); // Auto-restart by BleConnectivityDriver

        // Stop advertising manually to test service() behavior
        driver.stopAdvertising();
        assert(!driver.isAdvertising());

        // service() should restart advertising
        gatewayClient.service();
        assert(driver.isAdvertising());
    }

    // 6. loop() delegates to service()
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));
        (*BLEServer::onDisconnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"), 0x01);

        driver.stopAdvertising();
        gatewayClient.loop();
        assert(driver.isAdvertising());
    }

    // 7. isConnected() reflects BLE driver connection state
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        assert(!gatewayClient.isConnected());

        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));
        assert(gatewayClient.isConnected());

        (*BLEServer::onDisconnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"), 0x01);
        assert(!gatewayClient.isConnected());
    }

    // 8. getStatistics() returns accurate counters after mixed success/failure
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);

        TestTelemetryPayload payload;

        // First send fails (not connected)
        assert(!gatewayClient.sendTelemetryRecord(payload));

        // Connect peer
        // service accessed via shared BLEService::characteristics
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));

        // Next two sends succeed
        assert(gatewayClient.sendTelemetryRecord(payload));
        assert(gatewayClient.sendTelemetryRecord(payload));

        // Disconnect peer
        (*BLEServer::onDisconnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"), 0x01);

        // Next send fails (not connected)
        assert(!gatewayClient.sendTelemetryRecord(payload));

        auto stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 2);
        assert(stats.sendsFailed == 2);
    }

    // 9. Oversized telemetry is rejected permanently instead of retrying forever
    BLE_reset();
    {
        BleConnectivityDriver driver("TestBleDevice");
        driver.connect();
        BleGatewayClient gatewayClient(driver);
        (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));

        OversizedTelemetryPayload payload;
        assert(gatewayClient.sendTelemetryRecordWithDisposition(payload) ==
               DeliveryDisposition::PermanentFailure);
        assert(*BLECharacteristic::notifyCount == 0);

        const GatewayStatistics stats = gatewayClient.getStatistics();
        assert(stats.sendsSucceeded == 0);
        assert(stats.sendsFailed == 1);
    }

    return 0;
}
