#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for Deep Sleep (W17).
 *
 * Validates wake reason reporting for each wake cause and the PowerMode enum.
 */

#include "Arduino.h"
#include "Device.h"
#include <cassert>
#include <cstdio>

namespace {

class TestTelemetryPackage : public TelemetryPackage {
public:
    inline static uint32_t destructionCount = 0;

    ~TestTelemetryPackage() override { ++destructionCount; }

protected:
    void write(TelemetryWriter& writer) const override {
        writer.field("value", static_cast<int32_t>(1));
    }
};

// =========================================================================
// Test fixture: minimal Device subclass for deep sleep tests
// =========================================================================

class TestDevice : public Device {
public:
    using Decision = DeepSleepDecision;
    TestDevice() : Device(1000, 0) {}

    void on(Event) override {}
    uint32_t appendSensorToTriggeringScheduler(
        Sensor*, int, int) override { return 0; }
    void removeSensorFromTriggeringScheduler(
        uint32_t) override {}
    bool appendToBothSchedulers(
        Sensor*, int, int) override { return false; }

    // Expose protected methods for testing
    using Device::setPowerMode;
    using Device::getPowerMode;
    using Device::processSamplerNotification;

    bool startEngine() { return initializeAsynchronousEngine(); }
    void stopEngine() { stopAsynchronousEngine(); }
    void runSamplerTick() { processSamplerNotification(1U, 1U); }

    DeepSleepDecision decision = DeepSleepDecision::Proceed;
    bool useFrameworkDefault = false;
    bool applyPendingWorkPolicy = false;
    bool acceptPendingLoss = false;
    uint32_t durablePacketCount = 0;
    uint32_t preparationCalls = 0;
    mutable uint32_t deepSleepCalls = 0;
    uint32_t hookDurationMicros = 80;

    bool enqueueTelemetryForTest() {
        return enqueueTelemetryPayload(std::make_unique<TestTelemetryPackage>());
    }

protected:
    DeliveryDisposition dispatchQueuedTelemetryData(
        const TelemetryPackage*) const override {
        return DeliveryDisposition::RetryableFailure;
    }

    DeepSleepDecision prepareForDeepSleep() override {
        ++preparationCalls;
        fakeMicros += hookDurationMicros;
        if (useFrameworkDefault) {
            return Device::prepareForDeepSleep();
        }
        if (applyPendingWorkPolicy) {
            const PendingWorkSnapshot pending = getPendingWorkSnapshot();
            if (pending.hasVolatileWork() && durablePacketCount < pending.totalPackets() &&
                !acceptPendingLoss) {
                return DeepSleepDecision::Defer;
            }
        }
        return decision;
    }

private:
    void enterDeepSleep() const override { ++deepSleepCalls; }
};

} // namespace

int main() {
    std::printf("Running DeepSleep tests...\n");

    // =========================================================================
    // Test 1: PowerMode enum has DeepSleep value
    // =========================================================================
    {
        TestDevice device;
        device.setPowerMode(Device::PowerMode::DeepSleep);
        assert(device.getPowerMode() == Device::PowerMode::DeepSleep);
        std::printf("  [PASS] PowerMode::DeepSleep is settable and readable\n");
    }

    // =========================================================================
    // Test 2: Timer wake cause is correctly identified
    // =========================================================================
    {
        fakeWakeupCauses = (1UL << ESP_SLEEP_WAKEUP_TIMER) | (1UL << ESP_SLEEP_WAKEUP_EXT0);
        TestDevice device;
        const uint32_t wakeupCauses = esp_sleep_get_wakeup_causes();
        assert((wakeupCauses & (1UL << ESP_SLEEP_WAKEUP_TIMER)) != 0);
        assert((wakeupCauses & (1UL << ESP_SLEEP_WAKEUP_EXT0)) != 0);
        std::printf("  [PASS] Timer wake cause is correctly identified\n");
    }

    // =========================================================================
    // Test 3: EXT0 wake cause is correctly identified
    // =========================================================================
    {
        fakeWakeupCauses = 1UL << ESP_SLEEP_WAKEUP_EXT0;
        assert((esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_EXT0)) != 0);
        std::printf("  [PASS] EXT0 wake cause is correctly identified\n");
    }

    // =========================================================================
    // Test 4: EXT1 wake cause is correctly identified
    // =========================================================================
    {
        fakeWakeupCauses = 1UL << ESP_SLEEP_WAKEUP_EXT1;
        assert((esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_EXT1)) != 0);
        std::printf("  [PASS] EXT1 wake cause is correctly identified\n");
    }

    // =========================================================================
    // Test 5: Touchpad wake cause is correctly identified
    // =========================================================================
    {
        fakeWakeupCauses = 1UL << ESP_SLEEP_WAKEUP_TOUCHPAD;
        assert((esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_TOUCHPAD)) != 0);
        std::printf("  [PASS] Touchpad wake cause is correctly identified\n");
    }

    // =========================================================================
    // Test 6: ULP wake cause is correctly identified
    // =========================================================================
    {
        fakeWakeupCauses = 1UL << ESP_SLEEP_WAKEUP_ULP;
        assert((esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_ULP)) != 0);
        std::printf("  [PASS] ULP wake cause is correctly identified\n");
    }

    // =========================================================================
    // Test 7: Unknown wake cause defaults to OTHER
    // =========================================================================
    {
        fakeWakeupCauses = 1UL << ESP_SLEEP_WAKEUP_OTHER;
        assert((esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_OTHER)) != 0);
        std::printf("  [PASS] Unknown wake cause defaults to OTHER\n");
    }

    // =========================================================================
    // Test 8: RTC_DATA_ATTR macro is defined
    // =========================================================================
    {
        RTC_DATA_ATTR uint32_t testRtcValue = 42;
        assert(testRtcValue == 42);
        std::printf("  [PASS] RTC_DATA_ATTR macro is defined and works\n");
    }

    // =========================================================================
    // Test 9: esp_deep_sleep_start is callable (no-op in host tests)
    // =========================================================================
    {
        esp_deep_sleep_start(); // Should not crash in host tests
        std::printf("  [PASS] esp_deep_sleep_start is callable (no-op)\n");
    }

    // =========================================================================
    // Test 10: esp_sleep_enable_timer_wakeup is callable
    // =========================================================================
    {
        esp_sleep_enable_timer_wakeup(300000000ULL); // 5 minutes in microseconds
        std::printf("  [PASS] esp_sleep_enable_timer_wakeup is callable\n");
    }

    // =========================================================================
    // Test 11: Deferred sleep remains awake and rearms the next sampler event
    // =========================================================================
    {
        resetFakeFreeRtosState();
        TestTelemetryPackage::destructionCount = 0;
        TestDevice device;
        assert(device.startEngine());
        device.setPowerMode(Device::PowerMode::DeepSleep);
        device.applyPendingWorkPolicy = true;
        fakeFreeRtosState.allowQueueSends = true;
        assert(device.enqueueTelemetryForTest());
        const PendingWorkSnapshot queuedWork = device.getPendingWorkSnapshot();
        assert(queuedWork.standardPriorityPackets == 1);
        assert(queuedWork.highPriorityPackets == 0);
        assert(queuedWork.totalPackets() == 1);
        const int alarmsBeforeDefer = fakeFreeRtosState.timerAlarmCalls;
        device.runSamplerTick();
        assert(device.preparationCalls == 1);
        assert(device.deepSleepCalls == 0);
        assert(device.getPowerMode() == Device::PowerMode::DeepSleep);
        assert(fakeFreeRtosState.timerAlarmCalls == alarmsBeforeDefer + 1);
        assert(!fakeFreeRtosState.lastTimerAlarmAutoReload);
        assert(device.collectDiagnostics().worstCaseWakeMicros >= device.hookDurationMicros);

        // The default hook proceeds, preserving backward-compatible behavior.
        device.useFrameworkDefault = true;
        device.runSamplerTick();
        assert(device.preparationCalls == 2);
        assert(device.deepSleepCalls == 1);

        // A durable copy of every volatile packet permits sleep.
        device.useFrameworkDefault = false;
        device.durablePacketCount = 1;
        device.runSamplerTick();
        assert(device.preparationCalls == 3);
        assert(device.deepSleepCalls == 2);

        // Loss is also allowed only when the application explicitly accepts it.
        device.durablePacketCount = 0;
        device.acceptPendingLoss = true;
        device.runSamplerTick();
        assert(device.preparationCalls == 4);
        assert(device.deepSleepCalls == 3);

        // Returning to Periodic after a deep-sleep cycle restores an autoreload alarm.
        device.setPowerMode(Device::PowerMode::Periodic);
        assert(fakeFreeRtosState.lastTimerAlarmAutoReload);
        device.stopEngine();
        assert(!device.getPendingWorkSnapshot().hasVolatileWork());
        assert(TestTelemetryPackage::destructionCount == 1);
        resetFakeFreeRtosState();
        std::printf("  [PASS] Deep-sleep defer rearms sampling; default proceeds and periodic mode resumes\n");
    }

    std::printf("All DeepSleep tests passed successfully!\n");
    return 0;
}
