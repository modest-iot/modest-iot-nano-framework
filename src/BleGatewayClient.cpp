/**
 * @file BleGatewayClient.cpp
 * @brief Implements a BLE NUS gateway client for serialized telemetry payloads.
 * @ingroup gateway_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-11
 * @version 1.0
 */

#include "BleGatewayClient.h"
#include "BleConnectivityDriver.h"
#include "ModestLog.h"
// ReSharper disable once CppUnusedIncludeDirective
#include <cstring>

namespace {
static constexpr char LOG_TAG[] = "BleGateway";
}

/** @name BLE Gateway Client Implementation */
//@{

BleGatewayClient::BleGatewayClient(ConnectivityDriver& transportDriver, const char* deviceName)
    : GatewayClient(transportDriver, nullptr),
      sendsSucceededCount(0),
      sendsFailedCount(0) {
    (void)deviceName; // Device name is configured in BleConnectivityDriver constructor
    memset(serializationBuffer, 0, SERIALIZATION_BUFFER_SIZE);
}

bool BleGatewayClient::sendTelemetryRecord(const TelemetryPackage& telemetryPackage) {
    return sendTelemetryRecordWithDisposition(telemetryPackage) ==
           DeliveryDisposition::AcceptedUnconfirmed;
}

DeliveryDisposition BleGatewayClient::sendTelemetryRecordWithDisposition(
    const TelemetryPackage& telemetryPackage) {
    if (!communicationTransportDriver.canTransmit()) {
        sendsFailedCount++;
        MODEST_LOG_W(LOG_TAG, "BLE peer not connected; send attempt failed");
        return DeliveryDisposition::RetryableFailure;
    }

    // Serialize telemetry to fixed-size buffer
    const size_t serializedLength = telemetryPackage.serializeToBuffer(serializationBuffer, SERIALIZATION_BUFFER_SIZE);
    if (serializedLength == 0) {
        sendsFailedCount++;
        MODEST_LOG_W(LOG_TAG, "Payload too large for serialization buffer (%zu bytes)",
                     static_cast<size_t>(SERIALIZATION_BUFFER_SIZE));
        return DeliveryDisposition::PermanentFailure;
    }

    // Append newline terminator for JSON lines framing
    appendNewlineTerminator(serializationBuffer, serializedLength);

    // Send as GATT notification
    const bool success = communicationTransportDriver.transmit(nullptr, serializationBuffer);
    if (success) {
        sendsSucceededCount++;
        return DeliveryDisposition::AcceptedUnconfirmed;
    } else {
        sendsFailedCount++;
        MODEST_LOG_W(LOG_TAG, "BLE transmit attempt failed; delivery was not confirmed");
        return DeliveryDisposition::RetryableFailure;
    }
}

void BleGatewayClient::service() {
    // BLE does not require keep-alive pings like MQTT.
    // Check if the peer disconnected and restart advertising if needed.
    BleConnectivityDriver& bleDriver = const_cast<BleConnectivityDriver&>(
        static_cast<const BleConnectivityDriver&>(communicationTransportDriver));
    if (!bleDriver.isConnected() && !bleDriver.isAdvertising()) {
        MODEST_LOG_I("BleGateway", "BLE peer disconnected; restarting advertising");
        bleDriver.startAdvertising();
    }
}

void BleGatewayClient::loop() {
    service();
}

GatewayStatistics BleGatewayClient::getStatistics() const {
    return {sendsSucceededCount.load(std::memory_order_relaxed),
            sendsFailedCount.load(std::memory_order_relaxed)};
}

void BleGatewayClient::appendNewlineTerminator(char* buffer, const size_t currentLength) {
    if (currentLength <= SERIALIZATION_BUFFER_SIZE - NEWLINE_TERMINATOR_LENGTH -
                         BUFFER_NULL_TERMINATOR_RESERVE) {
        buffer[currentLength] = JSON_LINES_TERMINATOR;
        buffer[currentLength + NEWLINE_TERMINATOR_LENGTH] = '\0';
    }
}

//@} // BLE Gateway Client Implementation
