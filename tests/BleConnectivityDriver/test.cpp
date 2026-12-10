#include <time.h>
#include "BleConnectivityDriver.h"
#include <Arduino.h>
#include <BLE.h>
#include <cassert>
#include <cstring>
#include <string>

namespace {
std::string lastReceivedPayload;
size_t lastReceivedLen = 0;

void testDataReceivedCallback(const char* data, const size_t length) {
    lastReceivedPayload = std::string(data, length);
    lastReceivedLen = length;
}
} // namespace

[[nodiscard]] int main() {
    // 1. Initial State verification with default device name
    BLE_reset();
    lastReceivedPayload.clear();
    lastReceivedLen = 0;

    {
        BleConnectivityDriver defaultDriver;
        assert(std::strcmp(defaultDriver.getDeviceName(), "Modest-IoT-Device") == 0);
        assert(!defaultDriver.isConnected());
        assert(!defaultDriver.canTransmit());
        assert(!defaultDriver.isAdvertising());

        // Transmit before connect() or connection should fail safely
        assert(!defaultDriver.transmit(nullptr, "test payload"));
        assert(!defaultDriver.transmitBytes(reinterpret_cast<const uint8_t*>("bytes"), 5));
    }

    // 2. Custom device name and connect() initialization sequence
    BLE_reset();
    char customDeviceName[] = "Custom-ESP32-Node";
    BleConnectivityDriver driver(customDeviceName);
    customDeviceName[0] = 'X';
    assert(std::strcmp(driver.getDeviceName(), "Custom-ESP32-Node") == 0);

    driver.setReceivedDataCallback(testDataReceivedCallback);

    // Call connect() to initialize BLE stack and start advertising
    driver.connect();
    assert(BLE.getInitName() == "Custom-ESP32-Node");
    assert(driver.isAdvertising());
    assert(*BLEAdvertising::running);
    assert(!BLEAdvertising::serviceUuids->empty());
    assert((*BLEAdvertising::serviceUuids)[0] == BleConnectivityDriver::NUS_SERVICE_UUID);
    assert(!driver.isConnected());
    assert(!driver.canTransmit());

    // Access server services via shared static vector
    assert(!BLEServer::services->empty());
    BLEService& service = (*BLEServer::services)[0];
    assert(service.uuid == BleConnectivityDriver::NUS_SERVICE_UUID);
    assert(*BLEService::started);
    assert(BLEService::characteristics->size() == 2);

    BLECharacteristic& txChar = (*BLEService::characteristics)[0];
    BLECharacteristic& rxChar = (*BLEService::characteristics)[1];
    assert(txChar.uuid == BleConnectivityDriver::NUS_TX_CHARACTERISTIC_UUID);
    assert((txChar.properties & static_cast<uint32_t>(BLEProperty::Notify)) != 0);

    assert(rxChar.uuid == BleConnectivityDriver::NUS_RX_CHARACTERISTIC_UUID);
    assert((rxChar.properties & static_cast<uint32_t>(BLEProperty::Write)) != 0);

    // 3. Simulate Central Peer Connection
    assert(*BLEServer::onConnectCallback);
    (*BLEServer::onConnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"));
    assert(driver.isConnected());
    assert(driver.canTransmit());
    assert(!driver.isAdvertising());

    // 4. Test outbound transmission over TX characteristic
    assert(driver.transmit("any_target", "Hello BLE World!"));
    assert(*BLECharacteristic::value == "Hello BLE World!");
    assert(*BLECharacteristic::notifyCount == 1);

    constexpr uint8_t rawBytes[] = {0x01, 0x02, 0xAA, 0xBB};
    assert(driver.transmitBytes(rawBytes, sizeof(rawBytes)));
    assert(BLECharacteristic::value->size() == 4);
    assert(*BLECharacteristic::notifyCount == 2);

    // Transmit null or 0 length should fail gracefully
    assert(!driver.transmit("any_target", nullptr));
    assert(!driver.transmitBytes(nullptr, 10));
    assert(!driver.transmitBytes(rawBytes, 0));

    // 5. Test inbound data reception via RX characteristic
    assert(*BLECharacteristic::onWriteCallback);
    rxChar.setValue("Command: TURN_ON");
    (*BLECharacteristic::onWriteCallback)(rxChar, BLEConnInfo("test-conn"));
    assert(lastReceivedPayload == "Command: TURN_ON");
    assert(lastReceivedLen == 16);

    // 6. Simulate Central Peer Disconnection
    assert(*BLEServer::onDisconnectCallback);
    (*BLEServer::onDisconnectCallback)(BLE.serverInstance, BLEConnInfo("test-conn"), 0x01);
    assert(!driver.isConnected());
    assert(!driver.canTransmit());
    // Disconnection should automatically restart advertising
    assert(driver.isAdvertising());
    assert(*BLEAdvertising::running);

    // Outbound transmit after disconnection must fail safely
    assert(!driver.transmit("any_target", "Data after disconnect"));

    // 7. Test manual advertising control
    driver.stopAdvertising();
    assert(!driver.isAdvertising());
    assert(!*BLEAdvertising::running);

    driver.startAdvertising();
    assert(driver.isAdvertising());
    assert(*BLEAdvertising::running);

    // 8. Test re-connect idempotency
    driver.connect();
    assert(driver.isAdvertising());

    return 0;
}
