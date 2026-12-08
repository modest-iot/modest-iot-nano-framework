#ifndef GATEWAY_CLIENT_H
#define GATEWAY_CLIENT_H

/**
 * @file GatewayClient.h
 * @brief Declares a generic telemetry gateway that delegates transport details.
 * @ingroup gateway_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "ConnectivityDriver.h"
#include "TelemetryPackage.h"
#include <cstdint>

/**
 * @brief Result of handing a telemetry packet to a gateway or durable store.
 * @ingroup gateway_module
 */
enum class DeliveryDisposition : uint8_t {
    Delivered, ///< The remote transport confirmed delivery.
    Retained, ///< A durable local store accepted responsibility for the packet.
    RetryableFailure, ///< Delivery failed temporarily; retain and retry the packet.
    PermanentFailure ///< The packet cannot be delivered and may be explicitly discarded.
};

constexpr uint32_t GATEWAY_INITIAL_RETRY_DELAY_IN_MILLISECONDS = 1000;
constexpr uint32_t GATEWAY_MAX_RETRY_DELAY_IN_MILLISECONDS = 30000;

/**
 * @brief Returns the capped exponential delay for a zero-based retry attempt.
 * @param retryAttempt Zero for the first retry, one for the second, and so on.
 */
constexpr uint32_t getGatewayRetryDelayInMilliseconds(const uint32_t retryAttempt) {
    uint32_t delay = GATEWAY_INITIAL_RETRY_DELAY_IN_MILLISECONDS;
    for (uint32_t attempt = 0;
         attempt < retryAttempt && delay < GATEWAY_MAX_RETRY_DELAY_IN_MILLISECONDS;
         ++attempt) {
        delay = delay > GATEWAY_MAX_RETRY_DELAY_IN_MILLISECONDS / 2
                    ? GATEWAY_MAX_RETRY_DELAY_IN_MILLISECONDS
                    : delay * 2;
    }
    return delay;
}

/**
 * @brief Send success/failure counters for gateway diagnostics.
 * @ingroup gateway_module
 */
struct GatewayStatistics {
    uint32_t sendsSucceeded = 0; ///< Successful telemetry transmissions.
    uint32_t sendsFailed = 0; ///< Failed telemetry transmissions.
    uint32_t commandsRejected = 0; ///< Invalid command payloads or commands rejected by bounded admission queues.
};

/**
 * @brief Generic gateway client that serializes telemetry and sends it through a connectivity driver.
 * @ingroup gateway_module
 */
class GatewayClient {
protected:
    ConnectivityDriver& communicationTransportDriver; ///< Reference to the connectivity driver.
    const char* serviceEndpointUrl; ///< The endpoint URL.

public:
    /**
     * @brief Constructs a generic gateway client.
     * @param transportDriver Reference to the connectivity driver.
     * @param targetEndpoint The target endpoint URL.
     */
    GatewayClient(ConnectivityDriver& transportDriver, const char* targetEndpoint)
        : communicationTransportDriver(transportDriver), serviceEndpointUrl(targetEndpoint) {}

    virtual ~GatewayClient() = default;

    /**
     * @brief Polymorphically serializes any payload inheriting from TelemetryPackage and ships it.
     * @param telemetryPackage The payload to serialize and transmit.
     * @return `true` when payload transmission succeeds, otherwise `false`.
     * @runs_on{network}
     */
    virtual bool sendTelemetryRecord(const TelemetryPackage& telemetryPackage) = 0;

    /**
     * @brief Sends telemetry and reports whether it was delivered, retained, or failed.
     * @param telemetryPackage The payload to serialize and transmit.
     * @return Delivery disposition. Legacy gateways map `false` to a retryable failure.
     *
     * Subclasses may override this method to identify payloads that are permanently
     * invalid. A remote acknowledgment may be ambiguous, so retrying can produce duplicates.
     * @runs_on{network}
     */
    virtual DeliveryDisposition sendTelemetryRecordWithDisposition(
        const TelemetryPackage& telemetryPackage) {
        return sendTelemetryRecord(telemetryPackage)
                   ? DeliveryDisposition::Delivered
                   : DeliveryDisposition::RetryableFailure;
    }

    /**
     * @brief Periodic background upkeep routine for network and session state (e.g. keep-alive ping).
     * Subclasses override this method to perform non-blocking connection maintenance.
     * @runs_on{network}
     */
    virtual void service() {}

    /**
     * @brief Ergonomic alias for service() to maintain parity with Arduino idioms.
     */
    virtual void loop() {
        service();
    }

    /**
     * @brief Inquires whether the gateway and underlying transport are connected.
     * @return `true` if connected and capable of transmitting data.
     */
    [[nodiscard]] virtual bool isConnected() {
        return communicationTransportDriver.isConnected();
    }

    /**
     * @brief Returns send success/failure counters for diagnostics aggregation.
     * @return Statistics struct with cumulative send counts.
     * @note Implementations queried concurrently with sends must return a thread-safe snapshot.
     */
    [[nodiscard]] virtual GatewayStatistics getStatistics() const {
        return {}; // Default: no tracking
    }

    /**
     * @brief Updates the target endpoint URL for subsequent requests.
     * @param targetEndpoint The new endpoint URL.
     * Useful when switching between authentication and telemetry endpoints.
     */
    void setServiceEndpointUrl(const char* targetEndpoint) {
        serviceEndpointUrl = targetEndpoint;
    }
};

#endif // GATEWAY_CLIENT_H