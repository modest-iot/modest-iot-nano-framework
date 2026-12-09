/**
 * @file MqttGatewayClient.cpp
 * @brief Implements MQTT broker session handling and telemetry publish operations.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "MqttGatewayClient.h"
#include "JsonParser.h"
#include "ModestLog.h"
#include <inttypes.h>
#include <cstring>

namespace {

static constexpr char LOG_TAG[] = "MQTT";
thread_local MqttGatewayClient* currentMqttCallbackOwner = nullptr;

bool copyBoundedString(char* destination, const std::size_t destinationCapacity,
                       const char* source, const bool allowEmpty = false) {
    if (destination == nullptr || source == nullptr || destinationCapacity == 0) {
        return false;
    }

    std::size_t sourceLength = 0;
    while (sourceLength < destinationCapacity && source[sourceLength] != '\0') {
        ++sourceLength;
    }
    if (sourceLength == destinationCapacity || (!allowEmpty && sourceLength == 0)) {
        destination[0] = '\0';
        return false;
    }

    std::memcpy(destination, source, sourceLength);
    destination[sourceLength] = '\0';
    return true;
}

class MqttCallbackOwnerScope {
public:
    explicit MqttCallbackOwnerScope(MqttGatewayClient* owner)
        : previousOwner(currentMqttCallbackOwner) {
        currentMqttCallbackOwner = owner;
    }

    ~MqttCallbackOwnerScope() {
        currentMqttCallbackOwner = previousOwner;
    }

private:
    MqttGatewayClient* previousOwner;
};

} // namespace


MqttGatewayClient::MqttGatewayClient(ConnectivityDriver &transportDriver, Client &networkClient,
                                     const char *brokerIpAddress, const uint16_t brokerPort,
                                     const char *publishT, const char *subscribeT,
                                     Device *targetDev,
                                     const char *deviceId,
                                     const uint8_t publishQos, const uint8_t subscribeQos,
                                     const bool retainedFlag)
    : GatewayClient(transportDriver, ""), // We don't use serviceEndpointUrl here, so pass ""
      mqttClient(networkClient),
      networkSocket(networkClient),
      lastReconnectAttemptTimestamp(0),
      reconnectIntervalInMilliseconds(DEFAULT_RECONNECT_INTERVAL_MILLISECONDS),
      sendsSucceededCount(0),
      sendsFailedCount(0),
      lastTelemetryFailurePermanent(false),
      commandsRejectedCount(0),
      commandSubscriptionReady(false),
      firstFailureLogged(false),
      serializationBuffer{},
      targetDevice(targetDev),
      subscribePayloadBuffer{},
      publishQoS(isValidQoSLevel(publishQos) ? publishQos : DEFAULT_QOS_LEVEL),
      subscribeQoS(isValidQoSLevel(subscribeQos) ? subscribeQos : DEFAULT_QOS_LEVEL),
      publishQoSConfigurationValid(isValidQoSLevel(publishQos)),
      subscribeQoSConfigurationValid(isValidQoSLevel(subscribeQos)),
      retained(retainedFlag) {
    initializeMqttConfiguration(brokerIpAddress, brokerPort, publishT, subscribeT, targetDev, deviceId);

    if (!isQoSConfigurationValid()) {
        MODEST_LOG_E(LOG_TAG, "Invalid MQTT QoS configuration; configure levels from 0 through 2 before use");
    }
}

MqttGatewayClient::MqttGatewayClient(ConnectivityDriver &transportDriver, Client &networkClient,
                                     const char *brokerIpAddress, const uint16_t brokerPort,
                                     const char *topic, const char *deviceId,
                                     const uint8_t publishQosLevel, const bool retainedFlag)
    : GatewayClient(transportDriver, ""), // We don't use serviceEndpointUrl here, so pass ""
      mqttClient(networkClient),
      networkSocket(networkClient),
      lastReconnectAttemptTimestamp(0),
      reconnectIntervalInMilliseconds(DEFAULT_RECONNECT_INTERVAL_MILLISECONDS),
      sendsSucceededCount(0),
      sendsFailedCount(0),
      lastTelemetryFailurePermanent(false),
      commandsRejectedCount(0),
      commandSubscriptionReady(false),
      firstFailureLogged(false),
      serializationBuffer{},
      targetDevice(nullptr),
      subscribePayloadBuffer{},
      publishQoS(isValidQoSLevel(publishQosLevel) ? publishQosLevel : DEFAULT_QOS_LEVEL),
      subscribeQoS(DEFAULT_QOS_LEVEL),
      publishQoSConfigurationValid(isValidQoSLevel(publishQosLevel)),
      subscribeQoSConfigurationValid(true),
      retained(retainedFlag) {
    initializeMqttConfiguration(brokerIpAddress, brokerPort, topic, nullptr, nullptr, deviceId);

    if (!isQoSConfigurationValid()) {
        MODEST_LOG_E(LOG_TAG, "Invalid MQTT QoS configuration; configure levels from 0 through 2 before use");
    }
}

void MqttGatewayClient::initializeMqttConfiguration(const char* brokerHost, const uint16_t brokerPort,
                                                   const char* telemetryTopic, const char* commandTopic,
                                                   Device* device, const char* clientId) {
    const bool brokerHostValid = copyBoundedString(brokerHostIdentifier, sizeof(brokerHostIdentifier),
                                                   brokerHost);
    const bool clientIdValid = copyBoundedString(clientIdentifier, sizeof(clientIdentifier), clientId);
    const bool telemetryTopicValid = copyBoundedString(publishTopic, sizeof(publishTopic), telemetryTopic);

    subscriptionEnabled = commandTopic != nullptr;
    bool commandTopicValid = true;
    if (subscriptionEnabled) {
        commandTopicValid = copyBoundedString(subscribeTopic, sizeof(subscribeTopic), commandTopic) &&
                            device != nullptr;
    }

    networkConfigurationValid = brokerHostValid && clientIdValid && telemetryTopicValid &&
                                commandTopicValid && brokerPort != 0;

    mqttClient.setTimeout(operationTimeoutMilliseconds);
    networkSocket.setTimeout(operationTimeoutMilliseconds);
    if (!networkConfigurationValid) {
        MODEST_LOG_E(LOG_TAG, "Invalid MQTT connection strings or broker port; configuration limits are host 253, topic 127, client ID 63 bytes");
        return;
    }

    mqttClient.begin(brokerHostIdentifier, brokerPort, networkSocket);
    if (subscriptionEnabled) {
        mqttClient.onMessage(mqttMessageCallback);
    }
}

void MqttGatewayClient::ensureBrokerSessionConnection() {
    if (!networkConfigurationValid || !isQoSConfigurationValid()) {
        commandSubscriptionReady.store(false, std::memory_order_release);
        return;
    }

    // If the network interface state is broken, do not attempt a broker connection
    if (!communicationTransportDriver.canTransmit()) {
        commandSubscriptionReady.store(false, std::memory_order_release);
        return;
    }

    if (mqttClient.connected()) {
        return;
    }

    commandSubscriptionReady.store(false, std::memory_order_release);

    // Rate-limit connection attempts to avoid blocking the network task during outages
    if (const unsigned long currentTimestamp = millis(); lastReconnectAttemptTimestamp == 0 ||
                                                         currentTimestamp - lastReconnectAttemptTimestamp >=
                                                         reconnectIntervalInMilliseconds) {
        lastReconnectAttemptTimestamp = currentTimestamp;
        MODEST_LOG_I(LOG_TAG, "Attempting connection to broker for client ID: %s", clientIdentifier);

        if (mqttClient.connect(clientIdentifier)) {
            MODEST_LOG_I(LOG_TAG, "Connected to MQTT broker successfully.");
            // Subscribe to the inbound command topic after successful connection
            subscribeToTopic();
        } else {
            MODEST_LOG_W(LOG_TAG, "Failed to connect to MQTT broker, error: %d", mqttClient.lastError());
        }
    }
}

void MqttGatewayClient::freezeConfigurationForNetworkUse() {
    if (configurationFrozen.load(std::memory_order_acquire)) {
        return;
    }

    std::lock_guard<std::mutex> lock(configurationMutex);
    configurationFrozen.store(true, std::memory_order_release);
}

void MqttGatewayClient::service() {
    if (!networkConfigurationValid || !isQoSConfigurationValid()) {
        commandSubscriptionReady.store(false, std::memory_order_release);
        return;
    }

    freezeConfigurationForNetworkUse();

    if (!communicationTransportDriver.canTransmit()) {
        commandSubscriptionReady.store(false, std::memory_order_release);
        communicationTransportDriver.connect();
        return;
    }

    ensureBrokerSessionConnection();
    if (mqttClient.connected()) {
        const MqttCallbackOwnerScope callbackOwnerScope(this);
        mqttClient.loop();
    }
}

void MqttGatewayClient::loop() {
    service();
}

bool MqttGatewayClient::isConnected() {
    if (!networkConfigurationValid || !isQoSConfigurationValid()) {
        return false;
    }

    freezeConfigurationForNetworkUse();
    return communicationTransportDriver.isConnected() && mqttClient.connected();
}

bool MqttGatewayClient::isCommandSubscriptionReady() const {
    return commandSubscriptionReady.load(std::memory_order_acquire);
}

bool MqttGatewayClient::isNetworkConfigurationValid() const {
    return networkConfigurationValid;
}

int MqttGatewayClient::getClientState() {
    if (networkConfigurationValid && isQoSConfigurationValid()) {
        freezeConfigurationForNetworkUse();
    }
    return mqttClient.lastError();
}

void MqttGatewayClient::setReconnectInterval(const unsigned long intervalInMilliseconds) {
    if (!trySetReconnectInterval(intervalInMilliseconds)) {
        MODEST_LOG_W(LOG_TAG, "Rejected MQTT reconnect interval update because network use has begun");
    }
}

bool MqttGatewayClient::trySetReconnectInterval(const unsigned long intervalInMilliseconds) {
    std::lock_guard<std::mutex> lock(configurationMutex);
    if (configurationFrozen.load(std::memory_order_acquire)) {
        return false;
    }

    reconnectIntervalInMilliseconds = intervalInMilliseconds;
    return true;
}

unsigned long MqttGatewayClient::getReconnectInterval() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return reconnectIntervalInMilliseconds;
}

void MqttGatewayClient::setPublishQoSLevel(const uint8_t qosLevel) {
    if (!trySetPublishQoSLevel(qosLevel)) {
        MODEST_LOG_W(LOG_TAG, "Rejected MQTT publish QoS update; level must be 0 through 2 and configuration must be unused (requested %u)",
                     static_cast<unsigned int>(qosLevel));
    }
}

uint8_t MqttGatewayClient::getPublishQoSLevel() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return publishQoS;
}

bool MqttGatewayClient::trySetPublishQoSLevel(const uint8_t qosLevel) {
    std::lock_guard<std::mutex> lock(configurationMutex);
    if (configurationFrozen.load(std::memory_order_acquire) || !isValidQoSLevel(qosLevel)) {
        return false;
    }
    publishQoS = qosLevel;
    publishQoSConfigurationValid = true;
    return true;
}

void MqttGatewayClient::setSubscribeQoSLevel(const uint8_t qosLevel) {
    if (!trySetSubscribeQoSLevel(qosLevel)) {
        MODEST_LOG_W(LOG_TAG, "Rejected MQTT subscribe QoS update; level must be 0 through 2 and configuration must be unused (requested %u)",
                     static_cast<unsigned int>(qosLevel));
    }
}

uint8_t MqttGatewayClient::getSubscribeQoSLevel() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return subscribeQoS;
}

bool MqttGatewayClient::trySetSubscribeQoSLevel(const uint8_t qosLevel) {
    std::lock_guard<std::mutex> lock(configurationMutex);
    if (configurationFrozen.load(std::memory_order_acquire) || !isValidQoSLevel(qosLevel)) {
        return false;
    }
    subscribeQoS = qosLevel;
    subscribeQoSConfigurationValid = true;
    return true;
}

bool MqttGatewayClient::isQoSConfigurationValid() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return publishQoSConfigurationValid && subscribeQoSConfigurationValid;
}

void MqttGatewayClient::setRetainedFlag(const bool retainEnabled) {
    if (!trySetRetainedFlag(retainEnabled)) {
        MODEST_LOG_W(LOG_TAG, "Rejected MQTT retained-flag update because network use has begun");
    }
}

bool MqttGatewayClient::trySetRetainedFlag(const bool retainEnabled) {
    std::lock_guard<std::mutex> lock(configurationMutex);
    if (configurationFrozen.load(std::memory_order_acquire)) {
        return false;
    }

    retained = retainEnabled;
    return true;
}

bool MqttGatewayClient::getRetainedFlag() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return retained;
}

bool MqttGatewayClient::sendTelemetryRecord(const TelemetryPackage &telemetryPackage) {
    lastTelemetryFailurePermanent = false;
    if (!networkConfigurationValid) {
        sendsFailedCount++;
        lastTelemetryFailurePermanent = true;
        if (!firstFailureLogged) {
            MODEST_LOG_E(LOG_TAG, "Cannot publish telemetry with invalid MQTT connection configuration");
            firstFailureLogged = true;
        }
        return false;
    }
    if (!isQoSConfigurationValid()) {
        sendsFailedCount++;
        lastTelemetryFailurePermanent = true;
        if (!firstFailureLogged) {
            MODEST_LOG_E(LOG_TAG, "Cannot publish telemetry with invalid MQTT QoS configuration");
            firstFailureLogged = true;
        }
        return false;
    }

    freezeConfigurationForNetworkUse();

    // Check transport capability before processing
    if (!communicationTransportDriver.canTransmit()) {
        communicationTransportDriver.connect(); // Asynchronously attempt a link recovery
        sendsFailedCount++;
        if (!firstFailureLogged) {
            MODEST_LOG_W(LOG_TAG, "First send failure: transport not ready");
            firstFailureLogged = true;
        }
        return false;
    }

    // Ensure MQTT broker session is established
    ensureBrokerSessionConnection();
    if (!mqttClient.connected()) {
        sendsFailedCount++;
        return false;
    }

    // Serialize telemetry payload into bounded buffer
    if (const size_t serializedLength = telemetryPackage.serializeToBuffer(
        serializationBuffer, MAX_TELEMETRY_PAYLOAD_SIZE); serializedLength == 0) {
        sendsFailedCount++;
        lastTelemetryFailurePermanent = true;
        return false;
    }

    // Publish telemetry payload to the broker topic
    const bool publishSuccessStatus = mqttClient.
            publish(publishTopic, serializationBuffer, strlen(serializationBuffer), retained, publishQoS);
    if (!publishSuccessStatus) {
        sendsFailedCount++;
        if (!firstFailureLogged) {
            MODEST_LOG_W(LOG_TAG, "First send failure: publish to topic %s failed", publishTopic);
            firstFailureLogged = true;
        }
    } else {
        sendsSucceededCount++;
        MODEST_LOG_D(LOG_TAG, "Published telemetry payload to topic: %s", publishTopic);
    }

    // Maintain internal background MQTT processing states (pings, heartbeats)
    {
        const MqttCallbackOwnerScope callbackOwnerScope(this);
        mqttClient.loop();
    }

    return publishSuccessStatus;
}

DeliveryDisposition MqttGatewayClient::sendTelemetryRecordWithDisposition(
    const TelemetryPackage& telemetryPackage) {
    if (sendTelemetryRecord(telemetryPackage)) {
        return DeliveryDisposition::Delivered;
    }
    return lastTelemetryFailurePermanent
               ? DeliveryDisposition::PermanentFailure
               : DeliveryDisposition::RetryableFailure;
}

GatewayStatistics MqttGatewayClient::getStatistics() const {
    GatewayStatistics stats;
    stats.sendsSucceeded = sendsSucceededCount.load(std::memory_order_relaxed);
    stats.sendsFailed = sendsFailedCount.load(std::memory_order_relaxed);
    stats.commandsRejected = commandsRejectedCount.load(std::memory_order_relaxed);
    return stats;
}

const char *MqttGatewayClient::getSubscribeTopic() const {
    return subscriptionEnabled ? subscribeTopic : nullptr;
}

bool MqttGatewayClient::setOperationTimeoutMilliseconds(const uint16_t timeoutMilliseconds) {
    std::lock_guard<std::mutex> lock(configurationMutex);
    if (timeoutMilliseconds == 0) {
        return false;
    }
    if (configurationFrozen.load(std::memory_order_acquire)) {
        return false;
    }

    operationTimeoutMilliseconds = timeoutMilliseconds;
    mqttClient.setTimeout(timeoutMilliseconds);
    networkSocket.setTimeout(timeoutMilliseconds);
    return true;
}

uint16_t MqttGatewayClient::getOperationTimeoutMilliseconds() const {
    std::lock_guard<std::mutex> lock(configurationMutex);
    return operationTimeoutMilliseconds;
}

/**
 * @name Cloud-to-device MQTT subscribe
 * @{
 *
 * @brief Subscribes to an MQTT topic for inbound commands and marshals
 * parsed JSON payloads to the Device via enqueueCommand().
 */

void MqttGatewayClient::subscribeToTopic() {
    if (!subscriptionEnabled || !networkConfigurationValid || !isQoSConfigurationValid()) {
        return;
    }

    commandSubscriptionReady.store(false, std::memory_order_release);
    if (mqttClient.subscribe(subscribeTopic, subscribeQoS)) {
        commandSubscriptionReady.store(true, std::memory_order_release);
        MODEST_LOG_I(LOG_TAG, "Subscribed to topic: %s", subscribeTopic);
    } else {
        MODEST_LOG_W(LOG_TAG, "Failed to subscribe to topic: %s", subscribeTopic);
    }
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
void MqttGatewayClient::mqttMessageCallback(String &topic, String &payload) {
    (void) topic; // Used only in MODEST_LOG_D, which may be compiled out
    MqttGatewayClient* const callbackOwner = currentMqttCallbackOwner;
    if (callbackOwner == nullptr || callbackOwner->targetDevice == nullptr) {
        return;
    }

    // Guard: ignore messages that don't match the subscribe topic
    if (!callbackOwner->subscriptionEnabled) {
        return;
    }

    // Safely copy payload into fixed buffer
    const size_t length = payload.length();
    if (length >= static_cast<size_t>(MAX_SUBSCRIBE_PAYLOAD_SIZE)) {
        MODEST_LOG_W(LOG_TAG, "Incoming command payload too large (%zu bytes)", length);
        return;
    }

    // Null-terminate the payload for JSON parsing
    memcpy(callbackOwner->subscribePayloadBuffer, payload.c_str(), length);
    callbackOwner->subscribePayloadBuffer[length] = '\0';

    // Parse JSON to extract command identifier using native parser
    int commandId;
    if (!JsonParser::parseInt(callbackOwner->subscribePayloadBuffer, JSON_KEY_COMMAND_IDENTIFIER, &commandId)) {
        MODEST_LOG_W(LOG_TAG, "Incoming command missing command identifier field");
        return;
    }

    int32_t commandPayload = 0;
    const JsonParser::OptionalInt32Result payloadParseResult = JsonParser::parseOptionalInt32(
        callbackOwner->subscribePayloadBuffer, JSON_KEY_COMMAND_PAYLOAD, &commandPayload);
    if (payloadParseResult == JsonParser::OptionalInt32Result::Invalid) {
        callbackOwner->commandsRejectedCount.fetch_add(1, std::memory_order_relaxed);
        MODEST_LOG_W(LOG_TAG, "Incoming command %d has an invalid integer payload", commandId);
        return;
    }
    MODEST_LOG_D(LOG_TAG, "Received command %d (payload %" PRId32 ") on topic: %s",
                 commandId, commandPayload, topic.c_str());

    // Marshal the command to the sampler task via Device::enqueueCommand()
    // The Device is both the target handler and the marshaler, ensuring cross-task safety
    const Command command(commandId, commandPayload);
    if (!callbackOwner->targetDevice->enqueueCommand(callbackOwner->targetDevice, command)) {
        callbackOwner->commandsRejectedCount.fetch_add(1, std::memory_order_relaxed);
        MODEST_LOG_W(LOG_TAG, "Device rejected incoming command %d", commandId);
    }
}

/** @} */
