#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for the Device component.
 *
 * Tests static methods and constants that don't require FreeRTOS.
 * Device requires FreeRTOS tasks/queues, so we test only the static API.
 */

#include "Arduino.h"
#include "Device.h"
#include "DiagnosticsTelemetryPackage.h"
#include "FakeI2cBus.h"
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <Arduino.h>

class DeviceTestSerial {
public:
    void begin(long) {}

    template<typename T>
    void println(const T&) {}
};

static DeviceTestSerial deviceTestSerial;
#define Serial deviceTestSerial
#include "../../examples/TogglableLedDevice/TogglableLedDevice.ino"
#undef Serial

namespace {

class CompositionSensor final : public Sensor {
public:
    CompositionSensor() : Sensor(1, nullptr) {}

protected:
    void processEvent(Event&) override {}
    uint32_t getDefaultSamplingIntervalInMilliseconds() const override { return 1000; }
    uint32_t getMinimalSamplingIntervalInMilliseconds() const override { return 250; }
};

class SlowSamplingSensor final : public Sensor {
public:
    SlowSamplingSensor() : Sensor(2, nullptr) {}

    uint32_t callbackCount = 0;

protected:
    void processEvent(Event&) override {
        ++callbackCount;
        fakeMicros += 125;
    }

    uint32_t getDefaultSamplingIntervalInMilliseconds() const override { return 1000; }
    uint32_t getMinimalSamplingIntervalInMilliseconds() const override { return 250; }
};

class CompositionPeripheral {
public:
    CompositionPeripheral(I2cBus& bus, std::vector<int>& startupOrder, const int order)
        : bus(bus), startupOrder(startupOrder), order(order) {}

    bool start() {
        startupOrder.push_back(order);
        return bus.isReady() && startResult;
    }

    I2cBus& bus;
    std::vector<int>& startupOrder;
    int order;
    bool startResult = true;
};

class CompositionDevice final : public Device {
public:
    explicit CompositionDevice(std::vector<int>& startupOrder)
        : Device(100),
          sensorPeripheral(bus, startupOrder, 1),
          displayPeripheral(bus, startupOrder, 2),
          startupOrder(startupOrder) {}

    void on(Event) override {}
    void handle(Command) override {}

    bool start() {
        if (bus.start({-1, -1, 100000}) != I2cStatus::Ok) {
            return false;
        }
        if (!sensorPeripheral.start() || !displayPeripheral.start()) {
            return false;
        }
        if (!appendSensorToScheduler(&sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                     1000, 250)) {
            return false;
        }
        startupOrder.push_back(3);
        if (!initializeAsynchronousEngine()) {
            return false;
        }
        startupOrder.push_back(4);
        return true;
    }

    bool canRegisterSensor() {
        return appendSensorToScheduler(&sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER,
                                       1000, 250);
    }

    FakeI2cBus bus;
    CompositionPeripheral sensorPeripheral;
    CompositionPeripheral displayPeripheral;
    CompositionSensor sensor;

private:
    std::vector<int>& startupOrder;
};

class EngineLifecycleDevice final : public Device {
public:
    EngineLifecycleDevice() : Device(100) {}

    void on(Event) override {}
    void handle(Command) override {}

    bool registerSensor(Sensor* sensor) {
        return appendSensorToScheduler(sensor, Sensor::MEASURE_DATA_REQUESTED_EVENT_IDENTIFIER, 1000, 250);
    }

    bool startEngine(const uint8_t queueLength = 10) {
        return initializeAsynchronousEngine(queueLength);
    }

    void requestStopEngine() {
        requestAsynchronousEngineStop();
    }

    bool waitForStopEngine(const uint32_t timeoutMilliseconds) {
        return waitForAsynchronousEngineStop(timeoutMilliseconds);
    }

    void stopEngine() {
        stopAsynchronousEngine();
    }

    bool enqueueForTest(std::unique_ptr<TelemetryPackage> packet) {
        return enqueueTelemetryPayload(std::move(packet));
    }

    void setDispatchDisposition(const DeliveryDisposition disposition) {
        dispatchDisposition.store(disposition, std::memory_order_relaxed);
    }

    bool waitForDispatchedPackets(const std::size_t count) const {
        std::unique_lock<std::mutex> lock(dispatchedPacketsMutex);
        return dispatchedPacketsCondition.wait_for(lock, std::chrono::seconds(5), [this, count]() {
            return dispatchedPackets.size() >= count;
        });
    }

    std::vector<std::string> getDispatchedPackets() const {
        std::lock_guard<std::mutex> lock(dispatchedPacketsMutex);
        return dispatchedPackets;
    }

    void advanceSamplerTicks(const uint32_t elapsedTicks) {
        processSamplerNotification(static_cast<uint32_t>(NotificationBitFlag::TimerTickArrived), elapsedTicks);
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(const TelemetryPackage* packet) const override {
        {
            std::lock_guard<std::mutex> lock(dispatchedPacketsMutex);
            dispatchedPackets.push_back(packet->toJsonString());
        }
        dispatchedPacketsCondition.notify_all();
        return dispatchDisposition.load(std::memory_order_relaxed);
    }

private:
    mutable std::mutex dispatchedPacketsMutex;
    mutable std::condition_variable dispatchedPacketsCondition;
    mutable std::vector<std::string> dispatchedPackets;
    std::atomic<DeliveryDisposition> dispatchDisposition{DeliveryDisposition::Delivered};
};

class ConcurrentTelemetryPackage final : public TelemetryPackage {
public:
    void write(TelemetryWriter& writer) const override {
        writer.field("value", static_cast<int32_t>(1));
    }
};

class ReadinessConnectivityDriver final : public ConnectivityDriver {
public:
    void connect() override {}
    bool isConnected() override { return connected; }
    bool transmit(const char*, const char*) override { return connected; }
    bool canTransmit() override { return connected; }

    bool connected = false;
};

class ReadinessGateway final : public GatewayClient {
public:
    explicit ReadinessGateway(ConnectivityDriver& driver) : GatewayClient(driver, "") {}

    bool sendTelemetryRecord(const TelemetryPackage&) override { return false; }
};

class TestTelemetryPackage final : public TelemetryPackage {
public:
    void write(TelemetryWriter& writer) const override {
        writer.field("value", static_cast<int32_t>(1));
    }
};

class LegacyDispatchDevice final : public Device {
public:
    LegacyDispatchDevice() : Device(100) {}

    void on(Event) override {}
    void handle(Command) override {}

    DeliveryDisposition dispatch(const TelemetryPackage* package) const {
        return dispatchQueuedTelemetryData(package);
    }

    mutable uint32_t legacyDispatchCalls = 0;

protected:
    void processQueuedTelemetryData(const TelemetryPackage*) const override {
        ++legacyDispatchCalls;
    }
};

class BlockingNetworkDevice final : public Device {
public:
    BlockingNetworkDevice() : Device(100) {}

    void on(Event) override {}

    bool startEngine() {
        return initializeAsynchronousEngine();
    }

    void stopEngine() {
        stopAsynchronousEngine();
    }

    bool enqueueStandardTelemetryForTest() {
        return enqueueTelemetryPayload(std::make_unique<ConcurrentTelemetryPackage>());
    }

    bool enqueueHighPriorityTelemetryForTest() {
        return enqueueHighPriorityPayload(std::make_unique<ConcurrentTelemetryPackage>());
    }

    mutable std::atomic<bool> callbackEntered{false};
    mutable std::atomic<bool> releaseCallback{false};
    mutable std::atomic<bool> deliveryCallbackEntered{false};
    mutable std::atomic<bool> releaseDeliveryCallback{true};
    std::atomic<bool> samplerCallbackEntered{false};
    std::atomic<bool> releaseSamplerCallback{true};

    void handle(const Command) override {
        samplerCallbackEntered.store(true, std::memory_order_release);
        while (!releaseSamplerCallback.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(const TelemetryPackage*) const override {
        deliveryCallbackEntered.store(true, std::memory_order_release);
        while (!releaseDeliveryCallback.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        return DeliveryDisposition::Delivered;
    }

    void maintainNetworkServices() const override {
        callbackEntered.store(true, std::memory_order_release);
        while (!releaseCallback.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }
};

void assertNoAllocatedEngineResources() {
    joinFakeTasks();
    for (const auto& queue : fakeQueueHandles) {
        assert(!queue.active);
    }
    for (const auto& task : fakeTaskHandles) {
        assert(!task.active);
    }
    for (const auto& timer : fakeTimerObjects) {
        assert(!timer.active);
    }
}

void testEngineStartupRollbackAndRetry() {
    resetFakeFreeRtosState();
    {
        EngineLifecycleDevice device;
        assert(!device.startEngine(0));
        assert(fakeFreeRtosState.queueCreateCalls == 0);
        assert(!device.isAsynchronousEngineStarted());
        assert(device.startEngine());
        assert(device.isAsynchronousEngineStarted());
    }
    assertNoAllocatedEngineResources();

    for (int failAtCall = 1; failAtCall <= 3; ++failAtCall) {
        resetFakeFreeRtosState();
        {
            EngineLifecycleDevice device;
            CompositionSensor sensor;
            assert(device.registerSensor(&sensor));
            fakeFreeRtosState.failQueueCreateAtCall = failAtCall;

            assert(!device.startEngine());
            assert(!device.isAsynchronousEngineStarted());
            assert(fakeFreeRtosState.queueCreateCalls == failAtCall);
            assert(fakeFreeRtosState.queueDeleteCalls == failAtCall - 1);
            assert(fakeFreeRtosState.taskCreateCalls == 0);
            assert(fakeFreeRtosState.timerBeginCalls == 0);
            assert(device.registerSensor(&sensor));
            assertNoAllocatedEngineResources();

            assert(device.startEngine());
            assert(device.isAsynchronousEngineStarted());
            assert(!device.registerSensor(&sensor));
            assert(fakeFreeRtosState.queueCreateCalls == failAtCall + 3);
            assert(fakeFreeRtosState.timerAttachCalls == 1);
            assert(fakeFreeRtosState.timerAlarmCalls == 1);
        }
        assertNoAllocatedEngineResources();
    }

    resetFakeFreeRtosState();
    {
        EngineLifecycleDevice device;
        CompositionSensor sensor;
        assert(device.registerSensor(&sensor));
        fakeFreeRtosState.failTimerBegin = true;

        assert(!device.startEngine());
        assert(!device.isAsynchronousEngineStarted());
        assert(fakeFreeRtosState.queueDeleteCalls == 3);
        assert(fakeFreeRtosState.timerBeginCalls == 1);
        assert(fakeFreeRtosState.taskCreateCalls == 0);
        assert(device.registerSensor(&sensor));
        assertNoAllocatedEngineResources();

        fakeFreeRtosState.failTimerBegin = false;
        assert(device.startEngine());
        assert(device.isAsynchronousEngineStarted());
        assert(fakeFreeRtosState.timerBeginCalls == 2);
        assert(fakeFreeRtosState.timerAttachCalls == 1);
        assert(fakeFreeRtosState.timerAlarmCalls == 1);
    }
    assertNoAllocatedEngineResources();

    for (int failAtCall = 1; failAtCall <= 2; ++failAtCall) {
        resetFakeFreeRtosState();
        {
            EngineLifecycleDevice device;
            CompositionSensor sensor;
            assert(device.registerSensor(&sensor));
            fakeFreeRtosState.failTaskCreateAtCall = failAtCall;

            assert(!device.startEngine());
            assert(!device.isAsynchronousEngineStarted());
            assert(fakeFreeRtosState.taskCreateCalls == failAtCall);
            assert(fakeFreeRtosState.taskDeleteCalls == failAtCall - 1);
            assert(fakeFreeRtosState.queueDeleteCalls == 3);
            assert(fakeFreeRtosState.timerEndCalls == 1);
            assert(device.registerSensor(&sensor));
            assertNoAllocatedEngineResources();

            assert(device.startEngine());
            assert(device.isAsynchronousEngineStarted());
            assert(!device.registerSensor(&sensor));
            assert(fakeFreeRtosState.taskCreateCalls == failAtCall + 2);
        }
        assertNoAllocatedEngineResources();
    }
}

void testAcceptedUnconfirmedDeliveryCompletesQueueItem() {
    resetFakeFreeRtosState();
    fakeFreeRtosState.allowQueueSends = true;
    {
        EngineLifecycleDevice device;
        device.setDispatchDisposition(DeliveryDisposition::AcceptedUnconfirmed);
        assert(device.startEngine());
        assert(device.enqueueForTest(std::make_unique<TestTelemetryPackage>()));
        assert(device.waitForDispatchedPackets(1));
        device.stopEngine();

        const PendingWorkSnapshot pendingWork = device.getPendingWorkSnapshot();
        assert(!pendingWork.hasVolatileWork());

        const DiagnosticsSnapshot diagnostics = device.collectDiagnostics();
        assert(diagnostics.deliveryRetries == 0);
        assert(diagnostics.deliveryPermanentFailures == 0);
    }
    assertNoAllocatedEngineResources();
}

void testStopRequestDuringStartupIsNotLost() {
    resetFakeFreeRtosState();

    std::mutex gateMutex;
    std::condition_variable gateCondition;
    bool queueCreationEntered = false;
    bool releaseQueueCreation = false;
    fakeQueueCreateHook = [&]() {
        std::unique_lock<std::mutex> lock(gateMutex);
        queueCreationEntered = true;
        gateCondition.notify_all();
        gateCondition.wait(lock, [&]() { return releaseQueueCreation; });
    };

    {
        EngineLifecycleDevice device;
        std::atomic<bool> startupSucceeded{false};
        std::atomic<bool> stopRequestStarted{false};
        std::atomic<bool> stopRequestReturned{false};

        std::thread startupThread([&]() {
            startupSucceeded.store(device.startEngine(), std::memory_order_release);
        });

        {
            std::unique_lock<std::mutex> lock(gateMutex);
            assert(gateCondition.wait_for(lock, std::chrono::seconds(1),
                                          [&]() { return queueCreationEntered; }));
        }
        assert(!device.waitForStopEngine(10));

        std::thread stopThread([&]() {
            stopRequestStarted.store(true, std::memory_order_release);
            device.requestStopEngine();
            stopRequestReturned.store(true, std::memory_order_release);
        });

        while (!stopRequestStarted.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int waitAttempt = 0; waitAttempt < 50; ++waitAttempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        const bool stopReturnedBeforeStartupCompleted =
            stopRequestReturned.load(std::memory_order_acquire);
        {
            std::lock_guard<std::mutex> lock(gateMutex);
            releaseQueueCreation = true;
        }
        gateCondition.notify_all();

        startupThread.join();
        stopThread.join();

        assert(!stopReturnedBeforeStartupCompleted);
        assert(startupSucceeded.load(std::memory_order_acquire));
        assert(stopRequestReturned.load(std::memory_order_acquire));
        assert(device.getEngineShutdownSnapshot().stopRequested);
        assert(device.waitForStopEngine(1000));
        assert(device.getEngineShutdownSnapshot().complete);
    }

    assertNoAllocatedEngineResources();
    resetFakeFreeRtosState();
}

void testTogglableLedDeviceProcessesButtonReleaseEdges() {
    resetFakeFreeRtosState();
    fakeInterruptModes[TOGGLE_BUTTON_PIN] = -1;

    setup();

    assert(togglableLedApplication != nullptr);
    assert(togglableLedApplication->isAsynchronousEngineStarted());
    assert(fakeInterruptModes[TOGGLE_BUTTON_PIN] == CHANGE);

    delete togglableLedApplication;
    togglableLedApplication = nullptr;
    joinFakeTasks();
    resetFakeFreeRtosState();
}

void testSamplerWorkDurationAndCoalescedTicks() {
    fakeMicros = 0;
    fakeMillis = 0;
    EngineLifecycleDevice device;
    SlowSamplingSensor sensor;
    assert(device.registerSensor(&sensor));

    device.advanceSamplerTicks(4);
    assert(sensor.callbackCount == 1);
    auto diagnostics = device.collectDiagnostics();
    assert(diagnostics.missedTicks == 3);
    assert(diagnostics.worstCaseWakeMicros == 125);

    device.advanceSamplerTicks(6);
    assert(sensor.callbackCount == 1);
    device.advanceSamplerTicks(1);
    assert(sensor.callbackCount == 2);
    diagnostics = device.collectDiagnostics();
    assert(diagnostics.missedTicks == 8);
    assert(diagnostics.worstCaseWakeMicros == 125);
}

void testShutdownWaitsForNetworkCallback() {
    resetFakeFreeRtosState();
    {
        BlockingNetworkDevice device;
        assert(device.startEngine());
        while (!device.callbackEntered.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }

        std::atomic<bool> stopReturned{false};
        std::thread releaseCallback([&]() {
            vTaskDelay(pdMS_TO_TICKS(10));
            assert(!stopReturned.load(std::memory_order_acquire));
            device.releaseCallback.store(true, std::memory_order_release);
        });

        device.stopEngine();
        stopReturned.store(true, std::memory_order_release);
        releaseCallback.join();
        assertNoAllocatedEngineResources();

        assert(stopReturned.load(std::memory_order_acquire));
        assert(fakeFreeRtosState.taskDeleteCalls == 2);
        assert(fakeFreeRtosState.queueDeleteCalls == 3);

        device.stopEngine();
        assert(!device.startEngine());
        assert(fakeFreeRtosState.taskDeleteCalls == 2);
        assert(fakeFreeRtosState.queueDeleteCalls == 3);
    }
    assertNoAllocatedEngineResources();
}

void testTimedShutdownRetainsResourcesAndAccountsForDiscardedWork() {
    resetFakeFreeRtosState();
    fakeFreeRtosState.allowQueueSends = true;
    {
        BlockingNetworkDevice device;
        device.releaseCallback.store(true, std::memory_order_release);
        device.releaseDeliveryCallback.store(false, std::memory_order_release);
        device.releaseSamplerCallback.store(false, std::memory_order_release);
        assert(device.startEngine());
        while (!device.callbackEntered.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }

        assert(device.enqueueStandardTelemetryForTest());
        while (!device.deliveryCallbackEntered.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        assert(device.enqueueStandardTelemetryForTest());
        assert(device.enqueueHighPriorityTelemetryForTest());

        assert(device.enqueueCommand(&device, Command{42}));
        while (!device.samplerCallbackEntered.load(std::memory_order_acquire)) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        assert(device.enqueueCommand(&device, Command{43}));

        PendingWorkSnapshot pendingTelemetry = device.getPendingWorkSnapshot();
        assert(pendingTelemetry.standardPriorityPackets == 2);
        assert(pendingTelemetry.highPriorityPackets == 1);
        EngineShutdownSnapshot shutdown = device.getEngineShutdownSnapshot();
        assert(shutdown.pendingCommands == 1);
        assert(!shutdown.stopRequested);
        assert(!shutdown.complete);

        device.requestAsynchronousEngineStop();
        shutdown = device.getEngineShutdownSnapshot();
        assert(shutdown.stopRequested);
        assert(!shutdown.complete);
        assert(!device.isAsynchronousEngineStarted());
        assert(!device.waitForAsynchronousEngineStop(0));
        assert(fakeFreeRtosState.queueDeleteCalls == 0);
        assert(fakeFreeRtosState.timerEndCalls == 1);

        pendingTelemetry = device.getPendingWorkSnapshot();
        assert(pendingTelemetry.standardPriorityPackets == 2);
        assert(pendingTelemetry.highPriorityPackets == 1);
        assert(device.getEngineShutdownSnapshot().pendingCommands == 1);
        assert(!device.enqueueStandardTelemetryForTest());
        assert(!device.enqueueHighPriorityTelemetryForTest());
        assert(!device.enqueueCommand(&device, Command{44}));

        device.releaseCallback.store(true, std::memory_order_release);
        device.releaseDeliveryCallback.store(true, std::memory_order_release);
        device.releaseSamplerCallback.store(true, std::memory_order_release);
        assert(device.waitForAsynchronousEngineStop(1000));

        shutdown = device.getEngineShutdownSnapshot();
        assert(shutdown.stopRequested);
        assert(shutdown.complete);
        assert(shutdown.pendingCommands == 0);
        assert(shutdown.standardTelemetryDiscarded == 1);
        assert(shutdown.highPriorityTelemetryDiscarded == 1);
        assert(shutdown.commandsDiscarded == 1);
        pendingTelemetry = device.getPendingWorkSnapshot();
        assert(pendingTelemetry.totalPackets() == 0);
        assertNoAllocatedEngineResources();
    }
    joinFakeTasks();
    resetFakeFreeRtosState();
}

void testReadinessSeparatesLocalStartupFromNetworkConnectivity() {
    resetFakeFreeRtosState();
    {
        ReadinessConnectivityDriver connectivityDriver;
        ReadinessGateway gateway(connectivityDriver);
        EngineLifecycleDevice device;

        DeviceReadinessSnapshot readiness = device.getReadinessSnapshot();
        assert(!readiness.asynchronousEngineInitialized);
        assert(!readiness.telemetryGatewayRegistered);
        assert(!readiness.networkConnected);

        device.setTelemetryGateway(&gateway);
        readiness = device.getReadinessSnapshot();
        assert(!readiness.asynchronousEngineInitialized);
        assert(readiness.telemetryGatewayRegistered);
        assert(!readiness.networkConnected);

        assert(device.startEngine());
        readiness = device.getReadinessSnapshot();
        assert(readiness.asynchronousEngineInitialized);
        assert(readiness.telemetryGatewayRegistered);
        assert(!readiness.networkConnected);

        connectivityDriver.connected = true;
        readiness = device.getReadinessSnapshot();
        assert(readiness.asynchronousEngineInitialized);
        assert(readiness.networkConnected);

        connectivityDriver.connected = false;
        readiness = device.getReadinessSnapshot();
        assert(readiness.asynchronousEngineInitialized);
        assert(!readiness.networkConnected);
    }
    assertNoAllocatedEngineResources();
}

void testDeliveryOutcomesRetryBackoffAndDiagnostics() {
    assert(getGatewayRetryDelayInMilliseconds(0) == 1000);
    assert(getGatewayRetryDelayInMilliseconds(1) == 2000);
    assert(getGatewayRetryDelayInMilliseconds(2) == 4000);
    assert(getGatewayRetryDelayInMilliseconds(4) == 16000);
    assert(getGatewayRetryDelayInMilliseconds(5) == 30000);
    assert(getGatewayRetryDelayInMilliseconds(20) == GATEWAY_MAX_RETRY_DELAY_IN_MILLISECONDS);

    LegacyDispatchDevice device;
    TestTelemetryPackage package;
    assert(device.dispatch(&package) == DeliveryDisposition::Delivered);
    assert(device.legacyDispatchCalls == 1);

    ReadinessConnectivityDriver connectivityDriver;
    ReadinessGateway gateway(connectivityDriver);
    assert(gateway.sendTelemetryRecordWithDisposition(package) == DeliveryDisposition::RetryableFailure);

    DiagnosticsSnapshot snapshot;
    assert(snapshot.deliveryRetries == 0);
    assert(snapshot.deliveryPermanentFailures == 0);
    snapshot.deliveryRetries = 3;
    snapshot.deliveryPermanentFailures = 1;
    DiagnosticsTelemetryPackage diagnostics(snapshot);
    const String json = diagnostics.toJsonString();
    assert(DiagnosticsTelemetryPackage::SCHEMA_VERSION == String("1.1"));
    assert(json.find("\"deliveryRetries\":3") != String::npos);
    assert(json.find("\"deliveryPermanentFailures\":1") != String::npos);
}

void testComposedDeviceStartupOrderAndPeripheralFailure() {
    std::vector<int> startupOrder;
    {
        CompositionDevice device(startupOrder);
        device.displayPeripheral.startResult = false;

        assert(!device.start());
        assert(device.bus.startCount == 1);
        assert(device.sensorPeripheral.bus.isReady());
        assert(startupOrder == std::vector<int>({1, 2}));
        assert(device.canRegisterSensor());
    }
    assertNoAllocatedEngineResources();

    startupOrder.clear();
    {
        CompositionDevice device(startupOrder);

        assert(device.start());
        assert(device.bus.startCount == 1);
        assert(&device.sensorPeripheral.bus == &device.bus);
        assert(&device.displayPeripheral.bus == &device.bus);
        assert(startupOrder == std::vector<int>({1, 2, 3, 4}));
        assert(!device.canRegisterSensor());
    }
    assertNoAllocatedEngineResources();
}

void testConcurrentDiagnosticsAndSequenceMetadata() {
    resetFakeFreeRtosState();
    fakeFreeRtosState.allowQueueSends = true;
    Device::setTelemetrySchemaVersion(nullptr);
    Device::setFirmwareVersion(nullptr);

    EngineLifecycleDevice device;
    device.setTelemetryVersionMetadata("2.7", "2.7.3");
    constexpr uint8_t QUEUE_LENGTH = 255;
    assert(device.startEngine(QUEUE_LENGTH));

    constexpr uint32_t THREAD_COUNT = 8;
    constexpr uint32_t PACKETS_PER_THREAD = 10;
    std::atomic<uint32_t> acceptedPacketCount{0};
    std::vector<uint32_t> sequenceNumbers;
    std::vector<std::thread> producers;
    producers.reserve(THREAD_COUNT);

    for (uint32_t threadIndex = 0; threadIndex < THREAD_COUNT; ++threadIndex) {
        producers.emplace_back([&]() {
            for (uint32_t packetIndex = 0; packetIndex < PACKETS_PER_THREAD; ++packetIndex) {
                auto packet = std::make_unique<ConcurrentTelemetryPackage>();
                if (device.enqueueForTest(std::move(packet))) {
                    acceptedPacketCount.fetch_add(1, std::memory_order_relaxed);
                }
                (void)device.collectDiagnostics();
            }
        });
    }
    for (std::thread& producer : producers) {
        producer.join();
    }

    const uint32_t attemptedPackets = THREAD_COUNT * PACKETS_PER_THREAD;
    assert(device.waitForDispatchedPackets(attemptedPackets));
    const std::vector<std::string> dispatchedPackets = device.getDispatchedPackets();
    sequenceNumbers.reserve(dispatchedPackets.size());
    for (const std::string& json : dispatchedPackets) {
        assert(json.find("\"schemaVersion\":\"2.7\"") != std::string::npos);
        assert(json.find("\"firmwareVersion\":\"2.7.3\"") != std::string::npos);
        const size_t sequenceStart = json.find("\"sequence\":");
        assert(sequenceStart != std::string::npos);
        const size_t valueStart = sequenceStart + sizeof("\"sequence\":") - 1;
        sequenceNumbers.push_back(static_cast<uint32_t>(std::stoul(json.substr(valueStart))));
    }

    const DiagnosticsSnapshot snapshot = device.collectDiagnostics();
    const uint32_t acceptedPackets = acceptedPacketCount.load(std::memory_order_relaxed);
    assert(acceptedPackets == attemptedPackets);
    assert(snapshot.packetsEnqueued == acceptedPackets);
    assert(sequenceNumbers.size() == attemptedPackets);
    std::sort(sequenceNumbers.begin(), sequenceNumbers.end());
    assert(std::adjacent_find(sequenceNumbers.begin(), sequenceNumbers.end()) == sequenceNumbers.end());

    EngineLifecycleDevice isolatedDevice;
    isolatedDevice.setTelemetryVersionMetadata("3.1", "3.1.4");
    assert(isolatedDevice.startEngine(QUEUE_LENGTH));
    auto isolatedPacket = std::make_unique<ConcurrentTelemetryPackage>();
    assert(isolatedDevice.enqueueForTest(std::move(isolatedPacket)));
    assert(isolatedDevice.waitForDispatchedPackets(1));
    const std::vector<std::string> isolatedPackets = isolatedDevice.getDispatchedPackets();
    assert(isolatedPackets.size() == 1);
    assert(isolatedPackets.front().find("\"schemaVersion\":\"3.1\"") != std::string::npos);
    assert(isolatedPackets.front().find("\"firmwareVersion\":\"3.1.4\"") != std::string::npos);

    device.stopEngine();
    isolatedDevice.stopEngine();
    joinFakeTasks();
    resetFakeFreeRtosState();
}

} // namespace

int main() {
    std::printf("Running Device tests...\n");
    testSamplerWorkDurationAndCoalescedTicks();
    testEngineStartupRollbackAndRetry();
    testAcceptedUnconfirmedDeliveryCompletesQueueItem();
    testStopRequestDuringStartupIsNotLost();
    testTogglableLedDeviceProcessesButtonReleaseEdges();
    testReadinessSeparatesLocalStartupFromNetworkConnectivity();
    testDeliveryOutcomesRetryBackoffAndDiagnostics();
    testShutdownWaitsForNetworkCallback();
    testTimedShutdownRetainsResourcesAndAccountsForDiscardedWork();
    testComposedDeviceStartupOrderAndPeripheralFailure();
    testConcurrentDiagnosticsAndSequenceMetadata();
    joinFakeTasks();

    // Test 1: Default telemetry schema version is empty
    {
        const String version = Device::getTelemetrySchemaVersion();
        assert(version.isEmpty());
        std::printf("  [PASS] Default telemetry schema version is empty\n");
    }

    // Test 2: Set and get telemetry schema version
    {
        Device::setTelemetrySchemaVersion("2.0");
        assert(Device::getTelemetrySchemaVersion() == "2.0");
        std::printf("  [PASS] Set and get telemetry schema version\n");
    }

    // Test 3: Reset telemetry schema version to nullptr
    {
        Device::setTelemetrySchemaVersion(nullptr);
        assert(Device::getTelemetrySchemaVersion().isEmpty());
        std::printf("  [PASS] Reset telemetry schema version to nullptr\n");
    }

    // Test 4: Default firmware version is empty
    {
        const String version = Device::getFirmwareVersion();
        assert(version.isEmpty());
        std::printf("  [PASS] Default firmware version is empty\n");
    }

    // Test 5: Set and get firmware version
    {
        Device::setFirmwareVersion("1.2.3");
        assert(Device::getFirmwareVersion() == "1.2.3");
        std::printf("  [PASS] Set and get firmware version\n");
    }

    // Test 6: Reset firmware version to nullptr
    {
        Device::setFirmwareVersion(nullptr);
        assert(Device::getFirmwareVersion().isEmpty());
        std::printf("  [PASS] Reset firmware version to nullptr\n");
    }

    // Test 7: MAX_TRIGGERED_SENSORS constant
    {
        assert(Device::MAX_TRIGGERED_SENSORS == 4);
        std::printf("  [PASS] MAX_TRIGGERED_SENSORS constant\n");
    }

    // Test 8: DeviceConstants::MAX_GPIO_INTERRUPTS
    {
        assert(DeviceConstants::MAX_GPIO_INTERRUPTS == 64);
        std::printf("  [PASS] DeviceConstants::MAX_GPIO_INTERRUPTS\n");
    }

    // Test 9: NotificationBitFlag values
    {
        assert(static_cast<uint32_t>(Device::NotificationBitFlag::TimerTickArrived) == 0x1);
        assert(static_cast<uint32_t>(Device::NotificationBitFlag::TerminationSignal) == 0x2);
        assert(static_cast<uint32_t>(Device::NotificationBitFlag::SensorTrigger) == 0x4);
        assert(static_cast<uint32_t>(Device::NotificationBitFlag::CommandAvailable) == 0x8);
        std::printf("  [PASS] NotificationBitFlag values\n");
    }

    // Test 10: PowerMode enum values
    {
        assert(static_cast<uint8_t>(Device::PowerMode::Periodic) == 0);
        assert(static_cast<uint8_t>(Device::PowerMode::Tickless) == 1);
        assert(static_cast<uint8_t>(Device::PowerMode::DeepSleep) == 2);
        std::printf("  [PASS] PowerMode enum values\n");
    }

    // Test 11: CommandEntry default constructor
    {
        Device::CommandEntry entry;
        assert(entry.targetHandler == nullptr);
        assert(entry.command.identifier == -1);
        std::printf("  [PASS] CommandEntry default constructor\n");
    }

    // Test 12: CommandEntry parameterized constructor
    {
        struct FakeHandler : CommandHandler {
            void handle(const Command) override {}
        };
        FakeHandler handler;
        Device::CommandEntry entry(&handler, Command{42});
        assert(entry.targetHandler == &handler);
        assert(entry.command.identifier == 42);
        std::printf("  [PASS] CommandEntry parameterized constructor\n");
    }

    // Test 13: DiagnosticsSnapshot high-priority fields default to zero
    {
        DiagnosticsSnapshot snapshot;
        assert(snapshot.highPriorityEnqueued == 0);
        assert(snapshot.highPriorityDropped == 0);
        assert(snapshot.highPriorityQueueHighWaterMark == 0);
        std::printf("  [PASS] DiagnosticsSnapshot high-priority fields default to zero\n");
    }

    // Test 14: TelemetryPackage high-priority in JSON output
    {
        class HighPriorityTelemetryPackage : public TelemetryPackage {
        public:
            void write(TelemetryWriter& writer) const override {
                writer.field("code", static_cast<int32_t>(42));
            }
        };
        HighPriorityTelemetryPackage highPriority;
        highPriority.setEnvelopeMetadata(1000, 1);
        highPriority.markAsHighPriority();
        String json = highPriority.toJsonString();
        assert(json.find("\"priority\"") != String::npos);
        assert(json.find("\"high\"") != String::npos);
        assert(json.find("\"code\"") != String::npos);
        std::printf("  [PASS] TelemetryPackage high-priority in JSON output\n");
    }

    // Test 15: TelemetryPackage without high-priority has no priority field
    {
        class NormalTelemetryPackage : public TelemetryPackage {
        public:
            void write(TelemetryWriter& writer) const override {
                writer.field("value", static_cast<int32_t>(1));
            }
        };
        NormalTelemetryPackage normal;
        normal.setEnvelopeMetadata(1000, 2);
        String json = normal.toJsonString();
        assert(json.find("\"priority\"") == String::npos);
        std::printf("  [PASS] TelemetryPackage without high-priority has no priority field\n");
    }

    // Test 16: Gateway retry delay is exponential and capped
    {
        assert(getGatewayRetryDelayInMilliseconds(0) == 1000);
        assert(getGatewayRetryDelayInMilliseconds(1) == 2000);
        assert(getGatewayRetryDelayInMilliseconds(2) == 4000);
        assert(getGatewayRetryDelayInMilliseconds(3) == 8000);
        assert(getGatewayRetryDelayInMilliseconds(4) == 16000);
        assert(getGatewayRetryDelayInMilliseconds(5) == 30000);
        assert(getGatewayRetryDelayInMilliseconds(6) == 30000);
        assert(getGatewayRetryDelayInMilliseconds(UINT32_MAX) == 30000);
        std::printf("  [PASS] Gateway retry delay is exponential and capped\n");
    }

    // Test 17: Pending-work snapshots expose volatile and application-owned work separately
    {
        std::vector<int> startupOrder;
        CompositionDevice device(startupOrder);
        const PendingWorkSnapshot emptySnapshot = device.getPendingWorkSnapshot();
        assert(!emptySnapshot.hasVolatileWork());
        assert(emptySnapshot.totalPackets() == 0);

        PendingWorkSnapshot volatileWork;
        volatileWork.standardPriorityPackets = 2;
        volatileWork.highPriorityPackets = 1;
        assert(volatileWork.hasVolatileWork());
        assert(volatileWork.totalPackets() == 3);

        // Durable telemetry is intentionally application-owned and is not included here.
        const uint32_t durablePacketCount = 4;
        assert(volatileWork.totalPackets() + durablePacketCount == 7);
        std::printf("  [PASS] Pending-work snapshots separate volatile and durable counts\n");
    }

    std::printf("All Device tests passed successfully!\n");
    return 0;
}
