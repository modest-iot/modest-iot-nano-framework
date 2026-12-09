#ifndef MQTT_GATEWAY_CLIENT_H
#define MQTT_GATEWAY_CLIENT_H

/**
 * @file MqttGatewayClient.h
 * @brief Declares an MQTT publisher client for serialized telemetry payloads.
 * @ingroup gateway_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "GatewayClient.h"
#include "TelemetryPackage.h"
#include "Device.h"
#include <MQTT.h>   // MQTT Things (256dpi/arduino-mqtt), actively maintained replacement for PubSubClient
#include <atomic>
#include <cstddef>
#include <mutex>

/**
 * @brief Gateway adapter that publishes `TelemetryPackage` payloads to an MQTT topic
 *        and subscribes to inbound command topics for cloud-to-device communication.
 * @note Runtime configuration is mutable until the first valid network operation (`service()`,
 *       publish, `isConnected()`, or `getClientState()`). Checked updates are synchronized with
 *       that boundary and rejected afterward; invalid initial QoS can be corrected beforehand.
 * @ingroup gateway_module
 */
class MqttGatewayClient : public GatewayClient {
public:
    static constexpr std::size_t MAX_BROKER_HOST_LENGTH = 253; ///< Maximum broker hostname length in bytes.
    static constexpr std::size_t MAX_TOPIC_LENGTH = 127; ///< Maximum configured MQTT topic length in bytes.
    static constexpr std::size_t MAX_CLIENT_IDENTIFIER_LENGTH = 63; ///< Maximum MQTT client identifier length in bytes.

private:
    MQTTClient mqttClient; ///< Underlying MQTT client instance (MQTT Things).
    Client& networkSocket; ///< Non-owning stream used by the MQTT client.
    uint16_t operationTimeoutMilliseconds = DEFAULT_OPERATION_TIMEOUT_MILLISECONDS;
    mutable std::mutex configurationMutex; ///< Serializes configuration updates with the active-use boundary.
    std::atomic<bool> configurationFrozen{false}; ///< True once a valid network operation begins.

    char brokerHostIdentifier[MAX_BROKER_HOST_LENGTH + 1]{}; ///< Owned broker hostname or IP address.
    char clientIdentifier[MAX_CLIENT_IDENTIFIER_LENGTH + 1]{}; ///< Owned unique client identifier.
    char publishTopic[MAX_TOPIC_LENGTH + 1]{}; ///< Owned MQTT topic for publishing telemetry.
    char subscribeTopic[MAX_TOPIC_LENGTH + 1]{}; ///< Owned MQTT topic for inbound commands.
    bool subscriptionEnabled{}; ///< Whether a command subscription was requested.
    bool networkConfigurationValid{}; ///< Whether all required MQTT connection strings are valid.

    unsigned long lastReconnectAttemptTimestamp; ///< Timestamp of the last broker connection attempt.
    unsigned long reconnectIntervalInMilliseconds; ///< Minimum cooldown between reconnect attempts in milliseconds.

    std::atomic<uint32_t> sendsSucceededCount; ///< Successful telemetry transmissions.
    std::atomic<uint32_t> sendsFailedCount; ///< Failed telemetry transmissions.
    bool lastTelemetryFailurePermanent; ///< True when the last telemetry packet cannot succeed on retry.
    std::atomic<uint32_t> commandsRejectedCount; ///< Incoming commands rejected by the target device.
    std::atomic<bool> commandSubscriptionReady; ///< True after the broker accepts the command subscription.
    bool firstFailureLogged; ///< Tracks whether the first failure warning was emitted.

    static constexpr size_t MAX_TELEMETRY_PAYLOAD_SIZE = 512; ///< Maximum serialized payload size in bytes.
    char serializationBuffer[MAX_TELEMETRY_PAYLOAD_SIZE]; ///< Fixed-size buffer for JSON serialization.

    // Cloud-to-device command infrastructure
    Device* targetDevice; ///< Device that receives incoming MQTT commands via enqueueCommand().
    static constexpr size_t MAX_SUBSCRIBE_PAYLOAD_SIZE = 256; ///< Maximum inbound command payload size.
    char subscribePayloadBuffer[MAX_SUBSCRIBE_PAYLOAD_SIZE]; ///< Fixed-size buffer for incoming command JSON.

    /**
     * @brief Static callback invoked synchronously by MQTTClient::loop().
     *
     * Parses the JSON payload to extract the command identifier and marshals it
     * to the sampler task via Device::enqueueCommand(). Runs in the network task context
     * when mqttClient.loop() is called. The owning gateway is scoped to the task
     * around each loop call because the MQTT library callback has no context argument.
     *
     * @param topic MQTT topic of the incoming message.
     * @param payload Message payload as a String.
     */
    static void mqttMessageCallback(String& topic, String& payload);

    static constexpr uint16_t DEFAULT_RECONNECT_INTERVAL_MILLISECONDS = 5000; ///< Default cooldown between broker reconnection attempts.
    static constexpr uint16_t DEFAULT_OPERATION_TIMEOUT_MILLISECONDS = 5000;

    uint8_t publishQoS; ///< Quality of Service for MQTT publish (0, 1, or 2).
    uint8_t subscribeQoS; ///< Quality of Service for MQTT subscribe (0, 1, or 2).
    bool publishQoSConfigurationValid;
    bool subscribeQoSConfigurationValid;
    bool retained; ///< Retained flag for MQTT publish messages.

    static constexpr uint8_t DEFAULT_QOS_LEVEL = 0;
    static constexpr uint8_t MAXIMUM_QOS_LEVEL = 2;

    static constexpr bool isValidQoSLevel(const uint8_t qosLevel) {
        return qosLevel <= MAXIMUM_QOS_LEVEL;
    }

    /// @brief JSON key for the command identifier in inbound MQTT command payloads.
    static constexpr const char* JSON_KEY_COMMAND_IDENTIFIER = "commandId";
    /// @brief JSON key for the command payload value in inbound MQTT command payloads.
    static constexpr const char* JSON_KEY_COMMAND_PAYLOAD = "payload";

    void ensureBrokerSessionConnection(); ///< Ensures broker session is active with rate-limited backoff.
    void subscribeToTopic(); ///< Subscribes to the inbound command topic after successful connection.
    void freezeConfigurationForNetworkUse(); ///< Prevents configuration mutation after active network use begins.
    void initializeMqttConfiguration(const char* brokerHost, uint16_t brokerPort,
                                     const char* telemetryTopic, const char* commandTopic,
                                     Device* device, const char* clientId);

public:
    /**
     * @param transportDriver Abstract reference handling physical Layer 1-4 link health.
     * @param networkClient The underlying TCP network client socket (e.g., WiFiClient).
     * @param brokerIpAddress The network IP or domain address of your MQTT Broker.
     * @param brokerPort The port of your broker instance (typically 1883 for unencrypted TCP).
     * @param publishTopic Target MQTT topic string destination for publishing telemetry records.
     * @param subscribeTopic MQTT topic to subscribe to for inbound cloud-to-device commands.
     *        Pass nullptr to disable subscribe (publish-only mode).
     * @param targetDevice Device that receives incoming commands via enqueueCommand().
     *        Commands are marshaled to the sampler task for cross-task safety.
     *        Required when subscribeTopic is non-null; ignored otherwise.
     * @param deviceId Unique identification literal used during broker handshakes.
     * @param publishQos Quality of Service for publish (0, 1, or 2). Default: 0.
     * @param subscribeQos Quality of Service for subscribe (0, 1, or 2). Default: 0.
     * @param retainedFlag Retained flag for publish messages. Default: false.
     * @note Broker host, topics, and client ID are copied into owned fixed-capacity storage.
     *       Their maximum lengths are 253, 127, and 63 bytes respectively. Null commandTopic
     *       disables subscription; empty or oversized required values make the configuration invalid.
     * @note QoS levels outside 0–2 are replaced with level 0 and keep gateway operations
     *       disabled until corrected with a checked setter.
     */
    MqttGatewayClient(ConnectivityDriver& transportDriver, Client& networkClient,
                      const char* brokerIpAddress, uint16_t brokerPort,
                      const char* publishTopic, const char* subscribeTopic,
                      Device* targetDevice,
                      const char* deviceId = "ModestIotNode",
                      uint8_t publishQos = 0, uint8_t subscribeQos = 0, bool retainedFlag = false);

    /**
     * @brief Legacy constructor for publish-only mode (backward compatible).
     *
     * Equivalent to calling the full constructor with subscribeTopic = nullptr
     * and targetDevice = nullptr.
     *
     * @param transportDriver Abstract reference handling physical Layer 1-4 link health.
     * @param networkClient The underlying TCP network client socket (e.g., WiFiClient).
     * @param brokerIpAddress The network IP or domain address of your MQTT Broker.
     * @param brokerPort The port of your broker instance (typically 1883 for unencrypted TCP).
     * @param topic Target MQTT topic string destination for publishing records.
     * @param deviceId Unique identification literal used during broker handshakes.
     * @param publishQosLevel Quality of Service for publish (0, 1, or 2). Default: 0.
     * @param retainedFlag Retained flag for publish messages. Default: false.
     * @note Broker host, topic, and client ID are copied into owned fixed-capacity storage;
     *       their maximum lengths are 253, 127, and 63 bytes respectively.
     * @note An invalid QoS level is replaced with level 0 and keeps gateway operations
     *       disabled until corrected with a checked setter.
     */
    MqttGatewayClient(ConnectivityDriver& transportDriver, Client& networkClient,
                      const char* brokerIpAddress, uint16_t brokerPort,
                      const char* topic,
                      const char* deviceId = "ModestIotNode",
                      uint8_t publishQosLevel = 0,
                      bool retainedFlag = false);

    ~MqttGatewayClient() override = default;

    /**
     * @brief Polymorphically serializes any payload inheriting from TelemetryPackage and publishes it.
     * @param telemetryPackage The payload to serialize and publish.
     * @return True if the payload byte stream was successfully accepted and pushed by the broker.
     */
    bool sendTelemetryRecord(const TelemetryPackage& telemetryPackage) override;

    /** @copydoc GatewayClient::sendTelemetryRecordWithDisposition() */
    DeliveryDisposition sendTelemetryRecordWithDisposition(
        const TelemetryPackage& telemetryPackage) override;

    /**
     * @brief Periodic background upkeep routine for MQTT ping packets and keep-alive handling.
     * Maintains broker connection and processes pending MQTT messages.
     */
    void service() override;

    /**
     * @brief Ergonomic alias for service() matching standard Arduino loop conventions.
     */
    void loop() override;

    /**
     * @brief Inquires whether both the transport driver and the MQTT broker session are connected.
     * @return `true` if connected to broker and ready for publishing.
     */
    [[nodiscard]] bool isConnected() override;

    /**
     * @brief Reports whether the broker accepted the inbound command subscription.
     * @return True only after a successful subscribe acknowledgement for the configured topic.
     */
    [[nodiscard]] bool isCommandSubscriptionReady() const;

    /**
     * @brief Reports whether the required broker, topic, and client-ID configuration was accepted.
     * @return `true` when the required strings fit their documented capacities and are non-empty.
     */
    [[nodiscard]] bool isNetworkConfigurationValid() const;

    /**
     * @brief Returns the last error code from the MQTT client.
     * @return MQTT client error code.
     */
    [[nodiscard]] int getClientState();

    /**
     * @brief Sets the cooldown interval between broker reconnection attempts.
     * @param intervalInMilliseconds Cooldown period in milliseconds (default: 5000ms).
     * @note Configuration updates are accepted only before the first valid network operation.
     */
    void setReconnectInterval(unsigned long intervalInMilliseconds);

    /**
     * @brief Attempts to set the cooldown interval between broker reconnection attempts.
     * @param intervalInMilliseconds Cooldown period in milliseconds.
     * @return `true` when accepted before active network use; otherwise leaves the setting unchanged.
     */
    bool trySetReconnectInterval(unsigned long intervalInMilliseconds);

    /**
     * @brief Gets the configured cooldown interval between broker reconnection attempts.
     * @return Cooldown period in milliseconds.
     */
    [[nodiscard]] unsigned long getReconnectInterval() const;

    /**
     * @brief Sets the Quality of Service level for MQTT telemetry publishing.
     * @param qosLevel QoS level: 0 (at most once), 1 (at least once), or 2 (exactly once).
     * @note Invalid levels and updates after the first valid network operation are rejected;
     *       use `trySetPublishQoSLevel()` when the caller needs the acceptance result.
     */
    void setPublishQoSLevel(uint8_t qosLevel);

    /**
     * @brief Gets the configured Quality of Service level for MQTT telemetry publishing.
     * @return QoS level (0, 1, or 2).
     */
    [[nodiscard]] uint8_t getPublishQoSLevel() const;

    /**
     * @brief Attempts to set the telemetry publishing QoS level.
     * @param qosLevel QoS level from 0 through 2.
     * @return `true` when the level is valid and accepted before network use; otherwise leaves the current level unchanged.
     * @note Updates are synchronized with the first valid network operation; subsequent
     *       updates are rejected. The method is not suitable for use from an ISR.
     */
    bool trySetPublishQoSLevel(uint8_t qosLevel);

    /**
     * @brief Sets the Quality of Service level for MQTT topic subscription.
     * @param qosLevel QoS level: 0 (at most once), 1 (at least once), or 2 (exactly once).
     * @note Invalid levels and updates after the first valid network operation are rejected;
     *       use `trySetSubscribeQoSLevel()` when the caller needs the acceptance result.
     */
    void setSubscribeQoSLevel(uint8_t qosLevel);

    /**
     * @brief Gets the configured Quality of Service level for MQTT topic subscription.
     * @return QoS level (0, 1, or 2).
     */
    [[nodiscard]] uint8_t getSubscribeQoSLevel() const;

    /**
     * @brief Attempts to set the command subscription QoS level.
     * @param qosLevel QoS level from 0 through 2.
     * @return `true` when the level is valid and accepted before network use; otherwise leaves the current level unchanged.
     * @note Updates are synchronized with the first valid network operation; subsequent
     *       updates are rejected. The method is not suitable for use from an ISR.
     */
    bool trySetSubscribeQoSLevel(uint8_t qosLevel);

    /**
     * @brief Reports whether all configured QoS levels are valid.
     * @return `true` when the constructor and subsequent updates contain only QoS levels 0 through 2.
     */
    [[nodiscard]] bool isQoSConfigurationValid() const;

    /**
     * @brief Enables or disables the retained flag for MQTT publish messages.
     * When enabled, the broker stores the last message for new subscribers.
     * @param retainEnabled True to enable retained messages, false to disable.
     * @note Configuration updates are accepted only before the first valid network operation.
     */
    void setRetainedFlag(bool retainEnabled);

    /**
     * @brief Attempts to change whether MQTT publish messages are retained.
     * @param retainEnabled True to enable retained messages, false to disable.
     * @return `true` when accepted before active network use; otherwise leaves the setting unchanged.
     */
    bool trySetRetainedFlag(bool retainEnabled);

    /**
     * @brief Gets the current retained flag setting for MQTT publish messages.
     * @return True if retained messages are enabled.
     */
    [[nodiscard]] bool getRetainedFlag() const;

    /**
     * @brief Returns send success/failure counters for diagnostics aggregation.
     * @return Statistics struct with cumulative send counts.
     */
    [[nodiscard]] GatewayStatistics getStatistics() const override;

    /**
     * @brief Returns the subscribe topic, or nullptr if subscribe is disabled.
     * @return Subscribe topic string, or nullptr.
     */
    [[nodiscard]] const char* getSubscribeTopic() const;

    /**
     * @brief Sets the finite MQTT protocol and network-stream timeout.
     * @param timeoutMilliseconds Timeout in the range 1–65535 ms.
     * @return `true` when accepted; zero leaves the current timeout unchanged.
     * @note TCP connection establishment remains subject to the underlying client's
     *       connect implementation and is not a hard real-time deadline.
     *       Updates are accepted only before the first valid network operation.
     */
    bool setOperationTimeoutMilliseconds(uint16_t timeoutMilliseconds);

    /** @return Configured MQTT operation timeout in milliseconds. */
    [[nodiscard]] uint16_t getOperationTimeoutMilliseconds() const;
};

#endif // MQTT_GATEWAY_CLIENT_H
