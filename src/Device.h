#ifndef DEVICE_H
#define DEVICE_H

/**
 * @file Device.h
 * @brief Declares the Device base class that orchestrates sensors, commands, and telemetry dispatch.
 * @ingroup core_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-06-06
 * @version 1.0
 */

#include "EventHandler.h"
#include "Sensor.h"
#include "CommandHandler.h"
#include "TelemetryPackage.h"
#include "GatewayClient.h"
#include "SamplingScheduler.h"
#include "ChangeFilter.h"
#include <memory>
#include <atomic>
#include <mutex>

/**
 * @brief Configuration parameters for the asynchronous FreeRTOS engine.
 * @ingroup core_module
 *
 * Allows tuning stack sizes, task priorities, and core pinning without modifying framework source.
 * Default values match the original hard-coded parameters: sampler (4096 bytes, priority 3, core 1),
 * network worker (8192 bytes, priority 1, core 1), queue length 10.
 */
struct EngineConfiguration {
    uint32_t    samplerStackBytes   = 4096; ///< Stack size for the hardware sampling task.
    uint32_t    networkStackBytes   = 8192; ///< Stack size for the network dispatcher task.
    uint8_t     samplerPriority     = 3; ///< FreeRTOS priority for the sampler task.
    uint8_t     networkPriority     = 1; ///< FreeRTOS priority for the network task.
    BaseType_t  samplerCore         = 1; ///< Core pinning for the sampler task.
    BaseType_t  networkCore         = 1; ///< Core pinning for the network task.
    uint8_t     queueLength         = 10; ///< Maximum telemetry queue depth.
};

/**
 * @brief Runtime health snapshot containing stack, heap, queue, and timing metrics.
 * @ingroup core_module
 *
 * Returned by value from `Device::collectDiagnostics()`. Stack margins are reported in
 * FreeRTOS `StackType_t` words (4 bytes on ESP32), not raw bytes.
 */
struct DiagnosticsSnapshot {
    uint32_t    missedTicks             = 0; ///< Ticks missed by the sampler due to handler overrun.
    uint32_t    worstCaseWakeMicros     = 0; ///< Highest observed sampler handler duration.
    uint32_t    packetsEnqueued         = 0; ///< Total telemetry packets successfully enqueued.
    uint32_t    packetsDropped          = 0; ///< Total telemetry packets dropped due to full queue.
    uint32_t    packetsDroppedOldest    = 0; ///< Total oldest packets dropped to make room for new ones.
    uint8_t     queueHighWaterMark      = 0; ///< Maximum queue depth observed.
    uint32_t    highPriorityEnqueued        = 0; ///< Total high-priority packets successfully enqueued.
    uint32_t    highPriorityDropped         = 0; ///< Total high-priority packets dropped due to full high-priority queue.
    uint8_t     highPriorityQueueHighWaterMark = 0; ///< Maximum high-priority queue depth observed.
    uint32_t    sendsSucceeded          = 0; ///< Successful gateway transmissions.
    uint32_t    sendsFailed             = 0; ///< Failed gateway transmissions.
    uint32_t    deliveryRetries         = 0; ///< Retryable telemetry delivery attempts.
    uint32_t    deliveryPermanentFailures = 0; ///< Packets explicitly discarded after permanent failure.
    uint32_t    freeHeapBytes           = 0; ///< Current free heap in bytes.
    uint32_t    minFreeHeapBytes        = 0; ///< Lowest free heap observed since boot.
    uint16_t    samplerStackFreeWords   = 0; ///< Sampler task stack high-water mark (words).
    uint16_t    networkStackFreeWords   = 0; ///< Network task stack high-water mark (words).
    uint32_t    uptimeSeconds           = 0; ///< Device uptime in seconds.
};

/**
 * @brief Snapshot separating local engine initialization from gateway connectivity.
 * @ingroup core_module
 */
struct DeviceReadinessSnapshot {
    bool asynchronousEngineInitialized = false; ///< Local queues, timer, and workers are initialized.
    bool telemetryGatewayRegistered = false; ///< A gateway client has been registered with the device.
    bool networkConnected = false; ///< The registered gateway currently reports a live connection.
};

/**
 * @brief Snapshot of telemetry that is not yet durably retained or terminally handled.
 * @ingroup core_module
 *
 * The counts include queued and retry-held packets. Application-owned persistent stores
 * are not included; applications must combine this snapshot with their own durable-buffer
 * state before making a deep-sleep decision.
 */
struct PendingWorkSnapshot {
    uint32_t standardPriorityPackets = 0; ///< Standard-priority volatile packets.
    uint32_t highPriorityPackets = 0; ///< High-priority volatile packets.

    [[nodiscard]] uint32_t totalPackets() const {
        return standardPriorityPackets + highPriorityPackets;
    }

    [[nodiscard]] bool hasVolatileWork() const {
        return totalPackets() != 0;
    }
};

/**
 * @brief Snapshot of asynchronous engine shutdown progress and discarded work.
 * @ingroup core_module
 */
struct EngineShutdownSnapshot {
    bool stopRequested = false; ///< Worker termination has been requested.
    bool complete = false; ///< Workers exited and engine resources were released.
    uint32_t pendingCommands = 0; ///< Commands still queued for the sampler.
    uint32_t standardTelemetryDiscarded = 0; ///< Standard telemetry discarded during shutdown.
    uint32_t highPriorityTelemetryDiscarded = 0; ///< High-priority telemetry discarded during shutdown.
    uint32_t commandsDiscarded = 0; ///< Commands discarded while draining the shutdown queue.
};


/**
 * @brief Base class for composed IoT devices with asynchronous sampling and telemetry pipelines.
 * @ingroup core_module
 *
 * `Device` coordinates periodic sensor polling, queue-based telemetry handoff, and
 * dispatch hooks implemented by subclasses.
 */
// Named constants to avoid magic numbers and strings.
// Maximum GPIO interrupt indices accepted by the ESP32 Arduino backend.
namespace DeviceConstants {
    constexpr uint8_t MAX_GPIO_INTERRUPTS = 64; ///< Maximum GPIO interrupt lines on ESP32.
}

class Device : public EventHandler, public CommandHandler {
private:
    // Named constants to avoid magic numbers and strings
    static constexpr uint32_t   TIMER_FREQUENCY_IN_HERTZ                        = 1000000; ///< Hardware timer frequency (1 MHz).
    static constexpr uint32_t   MILLISECONDS_PER_MICROSECOND                    = 1000; ///< Milliseconds to microseconds conversion.
    static constexpr uint32_t   NETWORK_QUEUE_RECEIVE_TIMEOUT_IN_MILLISECONDS   = 100; ///< Network dispatch queue poll timeout.
    static constexpr int        INVALID_EVENT_IDENTIFIER                        = -1; ///< Sentinel for invalid event identifier.
    static constexpr int        INVALID_COMMAND_IDENTIFIER                      = -1; ///< Sentinel for invalid command identifier.
    static constexpr int        DIAGNOSTICS_COMMAND_IDENTIFIER                  = 300; ///< Framework diagnostics command (300+ range reserved).
    static constexpr auto       SAMPLER_TASK_NAME                               = "HardwareWorker"; ///< FreeRTOS sampler task name.
    static constexpr auto       NETWORK_TASK_NAME                               = "NetworkWorker"; ///< FreeRTOS network task name.
    static constexpr auto       DEVICE_COMPONENT_NAME                           = "Device"; ///< Log component name.

    SamplingScheduler scheduler; ///< Per-slot sampling scheduler.
    std::atomic<bool> engineStarted; ///< Guards against registration after engine start and releases workers after startup commit.
    std::atomic<bool> engineStopping{false}; ///< Releases workers during rollback or final shutdown.
    std::atomic<bool> engineShutdownComplete{false}; ///< Makes repeated shutdown calls safe.
    std::atomic<bool> hardwareSamplingWorkerExited{true}; ///< Acknowledges sampler exit before resource cleanup.
    std::atomic<bool> networkDispatcherWorkerExited{true}; ///< Acknowledges network worker exit before resource cleanup.
    mutable std::mutex engineShutdownMutex; ///< Serializes startup, stop requests, and final resource cleanup.
    mutable std::mutex engineResourceMutex; ///< Serializes queue admission with stop and queue cleanup.

    TaskHandle_t hardwareSamplingTaskHandle; ///< Handle for the hardware sampling task.
    TaskHandle_t networkDispatcherTaskHandle; ///< Handle for the network dispatcher task.
    QueueHandle_t telemetryQueueHandle; ///< Handle for the telemetry queue.
    QueueHandle_t highPriorityQueueHandle; ///< Handle for the high-priority telemetry queue.
    std::atomic<GatewayClient*> telemetryGateway{nullptr}; ///< Non-owned gateway published to workers and diagnostics.

    // Diagnostics are read by application and framework tasks while producers update them.
    mutable std::atomic<uint32_t> packetsEnqueuedCount; ///< Total packets successfully enqueued.
    mutable std::atomic<uint32_t> packetsDroppedCount; ///< Total packets dropped due to full queue.
    mutable std::atomic<uint32_t> packetsDroppedOldestCount; ///< Total oldest packets dropped to make room for new ones.
    mutable std::atomic<uint8_t> queueHighWaterMarkCount; ///< Maximum queue depth observed.
    mutable std::atomic<uint32_t> highPriorityEnqueuedCount; ///< Total high-priority packets successfully enqueued.
    mutable std::atomic<uint32_t> highPriorityDroppedCount; ///< Total high-priority packets dropped due to full high-priority queue.
    mutable std::atomic<uint8_t> highPriorityQueueHighWaterMarkCount; ///< Maximum high-priority queue depth observed.
    mutable std::atomic<bool> firstHighPriorityDropLogged; ///< Tracks whether the first high-priority drop warning was emitted.
    mutable std::atomic<uint32_t> missedTickCount; ///< Ticks coalesced by the sampler.
    mutable std::atomic<uint32_t> worstCaseWakeMicros; ///< Highest measured synchronous sampler work duration.
    mutable std::atomic<uint32_t> deliveryRetryCount; ///< Retryable network delivery attempts.
    mutable std::atomic<uint32_t> deliveryPermanentFailureCount; ///< Terminal packet failures.
    mutable std::atomic<uint32_t> pendingStandardTelemetryCount; ///< Queued and retry-held standard packets.
    mutable std::atomic<uint32_t> pendingHighPriorityTelemetryCount; ///< Queued and retry-held high-priority packets.
    mutable std::atomic<uint32_t> pendingCommandCount{0}; ///< Commands queued for sampler-side processing.
    mutable std::atomic<uint32_t> standardTelemetryDiscardedOnShutdownCount{0}; ///< Standard packets abandoned during shutdown.
    mutable std::atomic<uint32_t> highPriorityTelemetryDiscardedOnShutdownCount{0}; ///< High-priority packets abandoned during shutdown.
    mutable std::atomic<uint32_t> commandsDiscardedOnShutdownCount{0}; ///< Commands abandoned during shutdown.
    mutable std::atomic<bool> firstDropLogged; ///< Tracks whether the first drop warning was emitted.
    mutable std::atomic<uint32_t> nextSequenceNumber; ///< Monotonically increasing sequence for telemetry envelope.
    mutable std::atomic<uint16_t> samplerStackFreeWordsSnapshot{0}; ///< Last sampler-context stack watermark, in words.
    mutable std::atomic<uint16_t> networkStackFreeWordsSnapshot{0}; ///< Last network-context stack watermark, in words.
    mutable std::mutex telemetryVersionMetadataMutex; ///< Protects this device's metadata override.
    String telemetrySchemaVersionOverride; ///< Device-specific schema version override.
    String firmwareVersionOverride; ///< Device-specific firmware version override.
    bool telemetryVersionMetadataOverrideConfigured = false; ///< Whether per-device metadata takes precedence.

    // Notification infrastructure
    std::atomic<uint32_t> pendingTicks; ///< ISR-incremented tick counter for bit-flag notifications.

    // Triggering scheduler infrastructure
    /**
     * @brief Entry in the trigger table for an interrupt-driven sensor.
     *
     * All triggering state (interrupt mode, trigger flag) is owned by Device,
     * not by Sensor. This keeps Sensor as a pure sensor abstraction.
     */
    struct TriggerEntry {
        Sensor* sensor = nullptr; ///< Pointer to the registered sensor.
        Device* owner = nullptr; ///< Device that owns this registration.
        int eventIdentifier = -1; ///< Event identifier to emit on trigger.
        int interruptMode = CHANGE; ///< GPIO interrupt mode.
        int pin = -1; ///< Source GPIO pin.
        int interruptNumber = -1; ///< Arduino interrupt index for the source pin.
        std::atomic<bool> registrationActive{false}; ///< Whether this entry is a live registration.
        std::atomic<bool> wasTriggered{false}; ///< ISR-safe pending trigger flag.
        bool interruptAttached = false; ///< Whether the GPIO callback is currently attached.
        uint8_t slotIndex = 0; ///< Index in the trigger table (also the trigger handle).
    };

    hw_timer_t* hardwareTimer; ///< Pointer to the hardware timer.
    const unsigned long pollingIntervalInMilliseconds; ///< Polling interval in milliseconds.
    const uint8_t hardwareTimerIndex; ///< Index of the hardware timer.

    // Change-only mode: deadband filtering per slot
    mutable ChangeFilter<float> floatChangeFilter; ///< Deadband filter for float sensor values.
    mutable ChangeFilter<int> intChangeFilter; ///< Deadband filter for int sensor values.

    /**
     * @brief FreeRTOS task entry point for sensor polling.
     * @param taskParameters Pointer to the owning `Device` instance.
     */
    static void executeHardwareSamplingContext(void* taskParameters);

    /**
     * @brief FreeRTOS task entry point for queue-to-network processing.
     * @param taskParameters Pointer to the owning `Device` instance.
     */
    static void executeNetworkDispatchContext(void* taskParameters);

    /**
     * @brief Hardware timer ISR trampoline that advances the scheduler pointer.
     * @param deviceInstance Pointer to the owning `Device` instance.
     */
    static void IRAM_ATTR handleHardwareTimerInterrupt(void* deviceInstance);

    /**
     * @brief Routes a GPIO interrupt to the trigger entry passed as callback context.
     * @param triggerContext Stable pointer to the owning trigger-table entry.
     */
    static void IRAM_ATTR handleSensorTrigger(void* triggerContext);

protected:
    /** @brief Policy response for a sampler-cycle deep-sleep request. */
    enum class DeepSleepDecision : uint8_t {
        Proceed, ///< Enter deep sleep after the application has decided its pending work disposition.
        Defer    ///< Stay awake for this cycle and schedule the next sampler wake.
    };

    /**
     * @brief Allows the composed application to defer an impending deep-sleep transition.
     * @return `Proceed` to preserve the default transition, or `Defer` to stay awake
     *         for this cycle.
     *
     * Called on the sampler task immediately before deep sleep. Implementations
     * must be nonblocking and bounded by application contract; the framework does
     * not impose a hard callback-time limit. This hook does not flush, persist,
     * or deliver pending work. Use `getPendingWorkSnapshot()` together with any
     * application-owned durable-store count to choose a policy: persist before
     * proceeding, return `Defer` and recheck on a later sampler cycle, or proceed
     * only when loss is explicitly acceptable. Never block this hook on network I/O.
     * A deferred cycle leaves the power mode unchanged and rearms sampling.
     * @runs_on{sampler}
     */
    virtual DeepSleepDecision prepareForDeepSleep();

    /**
     * @brief Processes one sampler notification and records synchronous callback work.
     * @param notificationValue Notification flags returned by the sampler task.
     * @param elapsedTimerTicks Timer ticks coalesced into this notification, or 0 when none.
     *
     * Duration includes synchronous scheduled handlers, triggered sensor callbacks, and
     * queued command handlers, but excludes task wait time and power-management sleep.
     */
    void processSamplerNotification(uint32_t notificationValue, uint32_t elapsedTimerTicks);

private:
    /**
     * @brief Re-arms the hardware timer for the next due sensor sample.
     *
     * Calculates the time until the next sensor sample is due using
     * `scheduler.ticksUntilNextDue()` and sets a one-shot alarm for that interval.
     */
    void rearmTimerForNextDue() const;

    /**
     * @brief Enters ESP32 light sleep mode until the next timer alarm.
     *
     * Configures the timer as the wake source and calls `esp_light_sleep_start()`.
     * The CPU halts until the hardware timer fires, reducing idle power consumption.
     * This method is a no-op when not on ESP32 or when the timer is null.
     */
    void enterLightSleep() const;

    /**
     * @brief Enters ESP32 deep sleep mode until the timer alarm.
     *
     * Configures the timer as the wake source and calls `esp_deep_sleep_start()`.
     * Unlike light sleep, deep sleep shuts down the CPU, Wi-Fi, and most peripherals
     * (~10µA vs ~100mA). Before sleep, the framework retains the current system time
     * and programmed timer duration so `TimeSynchronizationDriver::restoreFromRtc()`
     * can provide an approximate offline timestamp after a timer wake.
     * The device reboots on wake — only RTC memory survives.
     * This method is a no-op when not on ESP32 or when the timer is null.
     * @runs_on{sampler}
     */
    virtual void enterDeepSleep() const;

    /**
     * @brief Assigns envelope metadata to a telemetry package.
     * @param package The telemetry package to populate.
     *
     * Sets timestamp, sequence number, schema version, and firmware version.
     * Shared by both enqueueTelemetryPayload() and enqueueHighPriorityPayload().
     */
    void assignEnvelopeMetadata(TelemetryPackage* package) const;

    /**
     * @brief Drains and deletes a telemetry queue.
     * @param queueHandle Reference to the queue handle (set to nullptr after delete).
     *
     * Deletes all pending TelemetryPackage pointers in the queue, then deletes
     * the FreeRTOS queue itself. Used in stopAsynchronousEngine() for cleanup.
     */
    static uint32_t drainTelemetryQueue(QueueHandle_t& queueHandle,
                                        std::atomic<uint32_t>& pendingPacketCount);

public:
    /**
     * @brief Reports whether the asynchronous engine is currently running.
     * @return `true` after successful engine startup and until shutdown begins.
     */
    bool isAsynchronousEngineStarted() const;

    /**
     * @brief Power mode for the hardware timer.
     */
    enum class PowerMode : uint8_t {
        Periodic,   ///< Fixed-period timer alarm (default, backward compatible).
        Tickless,   ///< One-shot timer re-armed after each sampler dispatch.
        DeepSleep   ///< Full CPU shutdown, RTC memory only, timer wake.
    };

    PowerMode powerMode; ///< Current power mode.

    /**
     * @brief Reports the wake reason from the last sleep cycle.
     *
     * Uses `esp_sleep_get_wakeup_causes()` (ESP-IDF 6.0+) to determine how the
     * device woke up. Multiple wakeup sources may trigger simultaneously; each
     * is reported on a separate line. Call early in setup() to diagnose
     * unexpected wake cycles.
     * @runs_on{any}
     */
    static void reportWakeReason();

    /**
     * @brief Processes all triggered sensors in the sampler task context.
     *
     * Iterates the trigger table, and for each sensor that was triggered,
     * clears the flag and calls on() (which internally invokes processEvent()).
     */
    void processTriggeredSensors();

    /**
     * @brief Maximum number of interrupt-driven sensors.
     * @note Declared public so host tests can verify capacity limits.
     */
    static constexpr uint8_t MAX_TRIGGERED_SENSORS = 4; ///< Maximum interrupt-driven sensors.

    /**
     * @brief Framework-managed trigger table for interrupt-driven sensors.
     * @note Declared public so host tests can inspect trigger state.
     */
    TriggerEntry triggerTable[MAX_TRIGGERED_SENSORS]; ///< Framework-managed trigger table.

    /**
     * @brief Handle for the inbound command queue.
     * @note Declared public so host tests can simulate queue state.
     */
    QueueHandle_t commandQueueHandle; ///< Handle for the inbound command queue.

    /**
     * @brief Entry in the command queue for cross-task command marshaling.
     *
     * Carries a command and its target handler so the sampler task can deliver
     * the command on its own context, preserving the single-context guarantee.
     */
    struct CommandEntry {
        CommandHandler* targetHandler = nullptr; ///< CommandHandler that should process the command.
        Command command;                         ///< The command to execute.

        CommandEntry() : command(INVALID_COMMAND_IDENTIFIER) {}
        CommandEntry(CommandHandler* handler, const Command commandToExecute) : targetHandler(handler), command(commandToExecute) {}
    };

    /**
     * @brief Processes all pending commands in the sampler task context.
     *
     * Drains the command queue and calls `targetHandler->handle(command)` for
     * each entry on the sampler task's own context.
     */
    void processPendingCommands() const;

protected:
    /**
     * @brief Creates a device with a fixed polling cadence and timer index.
     * @param samplingIntervalInMilliseconds Period between sampling ticks.
     * @param timerGroupIndex ESP32 hardware timer index used by the scheduler.
     */
    explicit Device(unsigned long samplingIntervalInMilliseconds, uint8_t timerGroupIndex = 0);

    /**
     * @brief Cleans up tasks, timer resources, and queue handles.
     */
    ~Device() override;

    /**
     * @brief Allocates queue/task infrastructure and starts asynchronous workers.
     * @param maximumQueueLength Capacity of the telemetry queue.
     * @return `true` when the engine is running (or already started), `false` if a required resource could not be created.
     *
     * Failed startup releases partial resources, leaves scheduler registrations intact, and can be retried.
     * Startup is serialized with stop requests; a concurrent stop request takes effect after startup
     * commits or rolls back.
     */
    bool initializeAsynchronousEngine(uint8_t maximumQueueLength = 10);

    /**
     * @brief Allocates queue/task infrastructure with full engine configuration.
     * @param engineConfiguration Stack sizes, priorities, core pinning, and queue depth.
     * @return `true` when the engine is running (or already started), `false` if a required resource could not be created.
     *
     * Failed startup releases partial resources, leaves scheduler registrations intact, and can be retried.
     * Startup is serialized with stop requests; a concurrent stop request takes effect after startup
     * commits or rolls back.
     */
    bool initializeAsynchronousEngine(const EngineConfiguration& engineConfiguration);

    /**
     * @brief Pushes a telemetry payload pointer into the internal queue.
     * @param telemetryPackagePointerAddress Address of a payload pointer to enqueue.
     * @return `true` when enqueued successfully, otherwise `false`.
     */
    bool enqueueTelemetryPayload(TelemetryPackage** telemetryPackagePointerAddress) const;

    /**
     * @brief Pushes a telemetry payload into the internal queue with safe ownership transfer.
     * @param telemetryPackageStandardUniquePointer Unique pointer to the payload to enqueue.
     * @return `true` when enqueued successfully, otherwise `false`.
     *
     * When the enqueue succeeds, ownership is transferred to the framework and the
     * unique_ptr is released. When the enqueue fails (e.g., queue full), the unique_ptr
     * retains ownership and the payload is deleted automatically — no manual cleanup needed.
     */
    bool enqueueTelemetryPayload(std::unique_ptr<TelemetryPackage> telemetryPackageStandardUniquePointer) const;

    /**
     * @brief Pushes a high-priority payload into the high-priority queue.
     * @param highPriorityPayload Unique pointer to the high-priority payload to enqueue.
     * @return `true` when enqueued successfully, otherwise `false`.
     *
     * High-priority packets bypass the standard telemetry queue and are processed first by the
     * network task. The high-priority queue is bounded (4 slots); when full, new packets
     * are dropped (not evicted) because high-priority data is too critical to replace.
     * The packet receives envelope metadata and a `"priority": "high"` field.
     */
    bool enqueueHighPriorityPayload(std::unique_ptr<TelemetryPackage> highPriorityPayload) const;

    /**
     * @brief Registers a sensor/event pair in the scheduler (two-argument fallback form).
     * @param targetSensorInstance Sensor (or any `EventHandler`) to poll.
     * @param requestedEventIdentifier Event identifier to request from that sensor.
     * @return `true` when the slot is registered, `false` when scheduler capacity is full.
     *
     * This overload passes a period of 0 to the scheduler, which treats it as "every tick."
     * It serves as a valid fallback for non-Sensor `EventHandler` instances (e.g., a Device
     * subclass polling itself). For Sensor arguments, the `Sensor*` overload is preferred
     * because it resolves the sensor's own sampling interval defaults automatically.
     */
    bool appendSensorToScheduler(EventHandler* targetSensorInstance, int requestedEventIdentifier);

    /**
     * @brief Registers a sensor using its own sampling interval defaults.
     * @param targetSensorInstance Sensor to poll; period is resolved via
     *        `getSamplingIntervalInMilliseconds()` and `getMinimalSamplingIntervalInMilliseconds()`.
     * @param requestedEventIdentifier Event identifier to request from that sensor.
     * @return `true` when the slot is registered, `false` when the scheduler is full or
     *        the engine has already started.
     *
     * This overload queries the sensor's effective sampling interval (per-instance override
     * if set, otherwise the subclass default) and registers it with the scheduler.
     * Calls after `initializeAsynchronousEngine()` are rejected.
     */
    bool appendSensorToScheduler(Sensor* targetSensorInstance, int requestedEventIdentifier);

    /**
     * @brief Registers a sensor/event pair with an explicit sampling period.
     * @param targetSensorInstance Sensor (or any `EventHandler`) to poll.
     * @param requestedEventIdentifier Event identifier to request from that sensor.
     * @param periodInMilliseconds Desired sampling period in milliseconds.
     * @param minimumPeriodInMilliseconds Optional minimum period; if the requested period
     *        is below this value, it is clamped up.
     * @return `true` when the slot is registered (including clamped periods), `false` when
     *        the scheduler is full, the engine has already started, or arguments are invalid.
     *
     * Periods are rounded up to whole ticks. Equal-period slots are staggered so they
     * first fire on consecutive ticks, then each repeats every period.
     * Calls after `initializeAsynchronousEngine()` are rejected.
     */
    bool appendSensorToScheduler(EventHandler* targetSensorInstance, int requestedEventIdentifier,
                                  uint32_t periodInMilliseconds,
                                  uint32_t minimumPeriodInMilliseconds = 0);

    /**
     * @brief Registers a sensor/event pair with an explicit sampling period and deadband.
     * @param targetSensorInstance Sensor (or any `EventHandler`) to poll.
     * @param requestedEventIdentifier Event identifier to request from that sensor.
     * @param periodInMilliseconds Desired sampling period in milliseconds.
     * @param minimumPeriodInMilliseconds Optional minimum period; if the requested period
     *        is below this value, it is clamped up.
     * @param deadband Deadband threshold for change-only mode; 0.0f disables filtering.
     * @return `true` when the slot is registered, `false` when the scheduler is full,
     *        the engine has already started, or arguments are invalid.
     *
     * Extends the period-based overload with a deadband parameter. When configured,
     * the ChangeFilter suppresses telemetry for this slot when the sensor value hasn't
     * changed beyond the deadband from the last enqueued value. The slot index is
     * returned via the scheduler's count so the Device subclass can call
     * `shouldEnqueue(slotIndex, value)` before creating a telemetry package.
     *
     * Calls after `initializeAsynchronousEngine()` are rejected.
     */
    bool appendSensorToScheduler(EventHandler* targetSensorInstance, int requestedEventIdentifier,
                                  uint32_t periodInMilliseconds,
                                  uint32_t minimumPeriodInMilliseconds,
                                  float deadband);

    /**
     * @brief Registers a sensor with its own sampling interval defaults and a deadband.
     * @param targetSensorInstance Sensor to poll; period is resolved via
     *        `getSamplingIntervalInMilliseconds()` and `getMinimalSamplingIntervalInMilliseconds()`.
     * @param requestedEventIdentifier Event identifier to request from that sensor.
     * @param deadband Deadband threshold for change-only mode; 0.0f disables filtering.
     * @return `true` when the slot is registered, `false` when the scheduler is full or
     *        the engine has already started.
     *
     * Combines the Sensor* overload (auto-resolves period) with deadband configuration.
     * Calls after `initializeAsynchronousEngine()` are rejected.
     */
    bool appendSensorToScheduler(Sensor* targetSensorInstance, int requestedEventIdentifier,
                                  float deadband);

    /**
     * @brief Rolls back all sensor registrations before asynchronous startup.
     * @return `true` when registrations were cleared, `false` if engine startup has begun or completed.
     *
     * Clears periodic scheduler slots, change-filter state, and interrupt registrations.
     * Use this when a required multi-sensor startup registration fails so a later startup
     * attempt does not inherit partial configuration. This operation is not safe during
     * asynchronous dispatch and must be called from application startup context.
     */
    bool rollbackSensorRegistrations();

    /**
     * @brief Registers a sensor for interrupt-driven operation.
     * @param targetSensorInstance Sensor to trigger on GPIO edge.
     * @param requestedEventIdentifier Event identifier to emit on trigger.
     * @param interruptMode GPIO interrupt mode (Arduino core constants: RISING, FALLING, CHANGE).
     * @return Trigger handle (slot index + 1, or 0 on failure).
     *
     * The sensor's pin is configured with attachInterrupt(). When the GPIO
     * edge fires, the ISR marks the sensor as triggered and wakes the sampler
     * task. The sampler then calls the sensor's processEvent() on its own context.
     *
     * Calls after initializeAsynchronousEngine() are rejected.
     */
    virtual uint32_t appendSensorToTriggeringScheduler(Sensor* targetSensorInstance,
                                                int requestedEventIdentifier,
                                                int interruptMode = CHANGE);

    /**
     * @brief Removes an interrupt-driven sensor registration.
     * @param triggerHandle Handle returned by appendSensorToTriggeringScheduler.
     *
     * Detaches the GPIO interrupt and clears the trigger table entry.
     */
    virtual void removeSensorFromTriggeringScheduler(uint32_t triggerHandle);

    /**
     * @brief Registers a sensor with both the sampling and triggering schedulers.
     * @param targetSensorInstance Sensor to register.
     * @param requestedEventIdentifier Event identifier to emit.
     * @param interruptMode GPIO interrupt mode (Arduino core constants: RISING, FALLING, CHANGE).
     * @return `true` when both registrations succeed, `false` otherwise.
     *
     * This is a convenience method for sensors whose interrupt notifications can
     * be coalesced without losing information. It does not preserve edge counts;
     * pulse-counting sensors must capture edges in their own ISR and use the
     * ordinary periodic scheduler to calculate rates.
     */
    virtual bool appendToBothSchedulers(Sensor* targetSensorInstance,
                                 int requestedEventIdentifier,
                                 int interruptMode = CHANGE);

    /**
     * @brief Checks deadband before enqueueing a float sensor value.
     * @param slotIndex Slot index (0-based, matches scheduler slot order).
     * @param value The new sensor reading.
     * @return `true` if the value should be enqueued, `false` if suppressed.
     *
     * Call this method before creating a telemetry package to check whether
     * the sensor value has changed beyond the configured deadband.
     * The slot index corresponds to the order in which sensors were registered
     * via `appendSensorToScheduler()`.
     *
     * Example:
     * @code
     * void on(Event event) override {
     *     if (event.identifier == Sensor::DATA_READ_EVENT_IDENTIFIER) {
     *         float temp = dhtSensor.getTemperature();
     *         if (shouldEnqueue(0, temp)) {
     *             auto packet = std::make_unique<TemperatureTelemetry>(temp);
     *             enqueueTelemetryPayload(std::move(packet));
     *         }
     *     }
     * }
     * @endcode
     */
    bool shouldEnqueue(uint8_t slotIndex, float value) const {
        return floatChangeFilter.isSignificantChange(slotIndex, value);
    }

    /**
     * @brief Checks deadband before enqueueing an int sensor value.
     * @param slotIndex Slot index (0-based, matches scheduler slot order).
     * @param value The new sensor reading.
     * @return `true` if the value should be enqueued, `false` if suppressed.
     *
     * Same as the float overload but for integer sensor values (ADC readings,
     * pulse counts, etc.).
     */
    bool shouldEnqueue(uint8_t slotIndex, int value) const {
        return intChangeFilter.isSignificantChange(slotIndex, value);
    }

    /**
     * @brief Subclass hook for converting queued payloads into network transmissions.
     * @param rawQueueItemPayload Pointer to the queued telemetry payload.
     * @runs_on{network}
     */
    virtual void processQueuedTelemetryData(const TelemetryPackage* rawQueueItemPayload) const;

    /**
     * @brief Dispatches a queued telemetry packet and returns its delivery outcome.
     * @param rawQueueItemPayload Packet to send or retain.
     * @return Delivered, AcceptedUnconfirmed, or Retained completes the in-memory queue item;
     *         RetryableFailure retains it for capped-backoff retry; PermanentFailure explicitly
     *         discards it. AcceptedUnconfirmed does not assert remote receipt.
     *
     * The default implementation calls the legacy `processQueuedTelemetryData()` hook and
     * assumes it completed successfully. New subclasses should override this method and
     * return the gateway's `sendTelemetryRecordWithDisposition()` result.
     * @runs_on{network}
     */
    virtual DeliveryDisposition dispatchQueuedTelemetryData(
        const TelemetryPackage* rawQueueItemPayload) const;

    /**
     * @brief Subclass hook for background network and gateway upkeep (e.g., MQTT keep-alive).
     * Invoked periodically by the network dispatcher task during idle queue periods.
     * @runs_on{network}
     */
    virtual void maintainNetworkServices() const;

    /**
     * @brief Sets the power mode for the hardware timer.
     * @param mode Power mode: Periodic (default) or Tickless.
     *
     * In Periodic mode, the hardware timer fires at a fixed interval.
     * In Tickless mode, the timer is re-armed after each sampler dispatch
     * using the time until the next sensor sample is due, allowing the
     * device to sleep between samples.
     *
     * Must be called before initializeAsynchronousEngine() to take effect.
     */
    void setPowerMode(PowerMode mode);

    /**
     * @brief Returns the current power mode.
     * @return The configured PowerMode.
     */
    [[nodiscard]] PowerMode getPowerMode() const;

public:
    /**
     * @brief Requests cooperative shutdown of the asynchronous engine.
     *
     * Stops the timer, disables trigger registrations, and signals both workers.
     * This method does not wait or release worker-owned resources. Call
     * `waitForAsynchronousEngineStop()` before destroying the device or any objects
     * used by its callbacks. New queue admissions are rejected after this request.
     * Volatile queued and retry-held work is discarded after workers exit and is
     * reported by `getEngineShutdownSnapshot()`; persist important data before stopping.
     * Call from a context other than either engine worker.
     */
    void requestAsynchronousEngineStop();

    /**
     * @brief Waits up to the requested duration for a stop request to complete.
     * @param timeoutMilliseconds Maximum wait; zero polls without blocking.
     * @return `true` when workers have exited and resources were released; `false`
     *         when the deadline expires. On timeout, the device and its resources
     *         remain alive and the caller may wait again later.
     * @note A user callback or transport operation that cannot be interrupted can
     *       delay worker exit. This method does not cancel such work.
     */
    bool waitForAsynchronousEngineStop(uint32_t timeoutMilliseconds);

    /**
     * @brief Requests shutdown and blocks until all workers exit and resources are released.
     *
     * This compatibility wrapper can block until an in-flight callback or transport
     * operation returns. After shutdown the engine cannot be restarted. Derived
     * classes must call it at the start of their destructor body, before performing
     * member cleanup. Use request/wait for a timed caller-side wait, and keep the
     * object alive until the wait reports completion.
     */
    void stopAsynchronousEngine();

    /**
     * @brief Sets the telemetry gateway client for diagnostics aggregation.
     * @param gateway The gateway client to register.
     *
     * Registers a gateway so that collectDiagnostics() can query send statistics
     * (sends succeeded/failed). Call this before initializeAsynchronousEngine();
     * keep the non-owned gateway alive until the engine is stopped and no diagnostics
     * or network-service calls can still be active. Atomic publication does not manage
     * the gateway object's lifetime.
     */
    void setTelemetryGateway(GatewayClient* gateway);

    /**
     * @brief Returns an atomic snapshot of the registered gateway pointer.
     * @return Non-owned gateway pointer, or `nullptr` when none is registered.
     * @note The caller must not retain this pointer beyond the gateway's lifetime.
     */
    [[nodiscard]] GatewayClient* getTelemetryGateway() const;

    /**
     * @brief Returns a point-in-time snapshot of local and network readiness.
     * @return Engine initialization, gateway registration, and current connection state.
     *
     * A disconnected or absent gateway does not make successful local engine
     * initialization fail. Gateway construction and transport configuration remain
     * application-owned; this method reports registration and the gateway's current
     * connection status rather than initializing either one.
     */
    [[nodiscard]] DeviceReadinessSnapshot getReadinessSnapshot() const;

    /**
     * @brief Returns a thread-safe snapshot of volatile telemetry work.
     * @return Counts of standard and high-priority packets queued or awaiting retry.
     *
     * Applications may call this from `prepareForDeepSleep()` without blocking on the
     * network worker. Durable buffers maintained outside `Device` are not included.
     */
    [[nodiscard]] PendingWorkSnapshot getPendingWorkSnapshot() const;

    /**
     * @brief Returns a thread-safe snapshot of shutdown progress and discarded work.
     * @return Stop/completion state, queued command count, and shutdown discard totals.
     */
    [[nodiscard]] EngineShutdownSnapshot getEngineShutdownSnapshot() const;

    /**
     * @brief Notification bit flags for the sampler task.
     *
     * Each bit represents a distinct event source that can wake the sampler task.
     * The sampler task checks these bits to determine which work to perform.
     *
     * | Bit         | Enum Value        | Source                         |
     * |-------------|-------------------|--------------------------------|
     * | Bit 0 (0x1) | TimerTickArrived  | Hardware timer ISR             |
     * | Bit 1 (0x2) | TerminationSignal | stopAsynchronousEngine()       |
     * | Bit 2 (0x4) | SensorTrigger     | GPIO ISR                       |
     * | Bit 3 (0x8) | CommandAvailable  | Device::enqueueCommand()       |
     */
    enum class NotificationBitFlag : uint32_t {
        TimerTickArrived    = 0x1, ///< Hardware timer tick arrived.
        TerminationSignal   = 0x2, ///< Engine termination signal.
        SensorTrigger       = 0x4, ///< Interrupt-driven sensor event.
        CommandAvailable    = 0x8  ///< Command marshaled from network task.
    };

    /**
     * @brief Collects a snapshot of runtime health and diagnostic counters.
     *
     * Reads worker-published FreeRTOS stack high-water marks and heap statistics,
     * then aggregates atomic counters (packets enqueued/dropped, missed ticks,
     * queue high-water). Safe to call from any task; does not block. Each counter
     * is race-free, but the complete set is not a transactionally consistent snapshot.
     */
    [[nodiscard]] DiagnosticsSnapshot collectDiagnostics() const;
    /**
     * @brief Enqueues a command for execution on the sampler task context.
     * @param targetHandler The CommandHandler that should process the command.
     * @param command The command to execute.
     * @return `true` when enqueued successfully, `false` when the queue is full.
     *
     * This method enables cross-task command marshaling: the network task
     * receives a command (e.g., via MQTT subscribe) and enqueues it for
     * execution on the sampler task, preserving the single-context guarantee.
     *
     * The sampler task drains the command queue and calls
     * `targetHandler->handle(command)` on its own context.
     */
    virtual bool enqueueCommand(CommandHandler* targetHandler, Command command);

    /**
     * @brief Concrete fallback command interface fulfillment.
     * Overrides CommandHandler; derived classes can override for custom commands.
     *
     * The default implementation does nothing. Framework-internal commands
     * (e.g., diagnostics) are handled separately before this method is called,
     * so the developer's override receives only custom commands.
     */
    void handle(Command command) override;

    /**
     * @brief Returns a copy of the default telemetry schema version.
     *
     * Returns an owned copy of the default schema version string, or an empty
     * `String` when unset. Applications may use the static setter for a firmware-wide
     * default or `setTelemetryVersionMetadata()` for a device-specific override.
     */
    static String getTelemetrySchemaVersion();

    /**
     * @brief Sets the telemetry schema version string.
     * @param version Schema version identifier (e.g., "1.0").
     *
     * When set, the schema version is used as the default `schemaVersion` envelope
     * field for packages that do not declare their own schema. Pass nullptr to clear
     * the firmware-wide default.
     */
    static void setTelemetrySchemaVersion(const char* version);

    /**
     * @brief Returns a copy of the default firmware version string.
     *
     * Returns an owned copy of the default firmware version string, or an empty
     * `String` when unset.
     */
    static String getFirmwareVersion();

    /**
     * @brief Sets the firmware version string.
     * @param version Firmware version identifier (e.g., "1.0.0").
     *
     * When set, the firmware version is included in every telemetry packet's
     * envelope metadata as the `firmwareVersion` field. Pass nullptr to omit.
     */
    static void setFirmwareVersion(const char* version);

    /**
     * @brief Sets device-specific telemetry version metadata.
     * @param schemaVersion Optional schema version; nullptr omits the schema field.
     * @param firmwareVersion Optional firmware version; nullptr omits the firmware field.
     *
     * This owned per-device override takes precedence over static firmware-wide
     * defaults and is safe to update while telemetry is being enqueued. Already
     * queued packages retain the version metadata captured at enqueue time.
     */
    void setTelemetryVersionMetadata(const char* schemaVersion, const char* firmwareVersion);

private:

    /**
     * @brief Handles framework-internal commands before dispatching to handle().
     * @param command The command to check.
     * @return True if the command was a framework command and was consumed.
     *
     * Called by processPendingCommands() before calling handle().
     * Currently handles the diagnostics command (commandId = 300).
     * This keeps handle() purely for developer-defined custom commands.
     */
    bool handleInternalCommand(Command command) const;
};

#endif // DEVICE_H
