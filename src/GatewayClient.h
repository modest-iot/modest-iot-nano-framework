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
#include <cstddef>
#include <cstdint>

/**
 * @brief Result of handing a telemetry packet to a gateway or durable store.
 * @ingroup gateway_module
 */
enum class DeliveryDisposition : uint8_t {
    Delivered, ///< The remote transport confirmed delivery.
    AcceptedUnconfirmed, ///< The transport accepted the send, but cannot confirm peer receipt.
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
    uint32_t sendsSucceeded = 0; ///< Successful local send attempts; remote receipt may be unconfirmed.
    uint32_t sendsFailed = 0; ///< Failed telemetry transmissions.
    uint32_t commandsRejected = 0; ///< Invalid command payloads or commands rejected by bounded admission queues.
};

/**
 * @brief Generic gateway client that serializes telemetry and sends it through a connectivity driver.
 * @ingroup gateway_module
 */
class GatewayClient {
public:
    static constexpr std::size_t MAX_SERVICE_ENDPOINT_URL_LENGTH = 511; ///< Maximum endpoint length in bytes.

protected:
    ConnectivityDriver& communicationTransportDriver; ///< Reference to the connectivity driver.
    char serviceEndpointUrl[MAX_SERVICE_ENDPOINT_URL_LENGTH + 1]{}; ///< Owned endpoint URL.
    bool serviceEndpointUrlConfigured{}; ///< Whether a non-empty endpoint URL is configured.

public:
    /**
     * @brief Constructs a generic gateway client.
     * @param transportDriver Reference to the connectivity driver.
     * @param targetEndpoint The target endpoint URL.
     */
    GatewayClient(ConnectivityDriver& transportDriver, const char* targetEndpoint)
        : communicationTransportDriver(transportDriver), serviceEndpointUrl{},
          serviceEndpointUrlConfigured(false) {
        (void)trySetServiceEndpointUrl(targetEndpoint);
    }

    virtual ~GatewayClient() = default;

    /**
     * @brief Polymorphically serializes any payload inheriting from TelemetryPackage and ships it.
     * @param telemetryPackage The payload to serialize and transmit.
     * @return `true` when payload transmission succeeds, otherwise `false`.
     * @runs_on{network}
     */
    virtual bool sendTelemetryRecord(const TelemetryPackage& telemetryPackage) = 0;

    /**
     * @brief Sends telemetry and reports its delivery or handoff outcome.
     * @param telemetryPackage The payload to serialize and transmit.
     * @return Delivery disposition. Legacy gateways map `false` to a retryable failure.
     *
     * Subclasses may report `AcceptedUnconfirmed` when the transport offers no peer receipt
     * acknowledgment. Such a result completes the in-memory queue item without claiming
     * remote delivery. Subclasses may also identify payloads that are permanently invalid.
     * A remote acknowledgment may be ambiguous, so retrying can produce duplicates.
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
     * @note The URL is copied into fixed-capacity storage. Null or empty input clears it;
     *       values longer than MAX_SERVICE_ENDPOINT_URL_LENGTH are rejected. Serialize updates
     *       with gateway requests; this setter is not safe for concurrent request use.
     */
    void setServiceEndpointUrl(const char* targetEndpoint) {
        (void)trySetServiceEndpointUrl(targetEndpoint);
    }

    /**
     * @brief Attempts to replace the configured endpoint URL.
     * @param targetEndpoint New endpoint URL, or null/empty to clear it.
     * @return `true` when the endpoint was copied or cleared; `false` for an oversized value.
     *         Rejected updates leave the current endpoint unchanged.
     * @note Serialize updates with gateway requests; this method is not thread-safe.
     */
    bool trySetServiceEndpointUrl(const char* targetEndpoint) {
        if (targetEndpoint == nullptr) {
            clearServiceEndpointUrl();
            return true;
        }

        std::size_t endpointLength = 0;
        while (endpointLength <= MAX_SERVICE_ENDPOINT_URL_LENGTH &&
               targetEndpoint[endpointLength] != '\0') {
            ++endpointLength;
        }
        if (endpointLength > MAX_SERVICE_ENDPOINT_URL_LENGTH) {
            return false;
        }

        if (endpointLength == 0) {
            clearServiceEndpointUrl();
            return true;
        }

        clearServiceEndpointUrl();
        for (std::size_t index = 0; index < endpointLength; ++index) {
            serviceEndpointUrl[index] = targetEndpoint[index];
        }
        serviceEndpointUrl[endpointLength] = '\0';
        serviceEndpointUrlConfigured = true;
        return true;
    }

    /** @return `true` when a non-empty endpoint URL was successfully stored. */
    [[nodiscard]] bool isServiceEndpointUrlConfigured() const {
        return serviceEndpointUrlConfigured;
    }

private:
    void clearServiceEndpointUrl() {
        for (std::size_t index = 0; index <= MAX_SERVICE_ENDPOINT_URL_LENGTH; ++index) {
            serviceEndpointUrl[index] = '\0';
        }
        serviceEndpointUrlConfigured = false;
    }
};

#endif // GATEWAY_CLIENT_H