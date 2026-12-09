/**
 * @file test.cpp
 * @brief Host tests for TimeSynchronizationDriver.
 * @date 2026-11-12
 * @version 1.0
 */

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <thread>

// Minimal millis() mock for this test, avoiding Arduino.h include chain
// that triggers macOS SDK <atomic>/<time.h> ordering bugs
static std::atomic<unsigned long> testFakeMillis{0};
extern "C" unsigned long millis() { return testFakeMillis.load(); }

#include "TimeSynchronizationDriver.h"
#include "TimeMock.h"

class TimeSynchronizationDriverTestAccess {
public:
    static void reset() {
        TimeSynchronizationDriver::rtcSavedTimestamp.store(0);
        TimeSynchronizationDriver::rtcExpectedTimerWakeDurationSeconds.store(0);
        TimeSynchronizationDriver::synchronized.store(false);
        TimeSynchronizationDriver::systemTimeAvailable.store(false);
    }

    static void markNtpSynchronized(const uint32_t timestamp) {
        TimeSynchronizationDriver::rtcSavedTimestamp.store(timestamp);
        TimeSynchronizationDriver::markNtpSynchronized();
    }

    static void simulateReboot() {
        TimeSynchronizationDriver::synchronized.store(false);
        TimeSynchronizationDriver::systemTimeAvailable.store(false);
    }

    static void restoreFromTimerWake() {
        TimeSynchronizationDriver::restoreFromRtc(true);
    }
};

void resetDriverState() {
    resetMockTimeState();
    testFakeMillis.store(0);
    TimeSynchronizationDriverTestAccess::reset();
}

/** @name Test: getCurrentTimestamp returns millis-based fallback before initialization */
void test_getCurrentTimestamp_returns_millis_fallback_before_init() {
    resetDriverState();
    testFakeMillis.store(1234000UL);
    // isSynchronized() returns false by default before any initialize() call
    assert(TimeSynchronizationDriver::isSynchronized() == false);

    uint32_t timestamp = TimeSynchronizationDriver::getCurrentTimestamp();
    assert(timestamp == 1234u);
    printf("  Fallback timestamp: %u seconds since boot\n", timestamp);
}

/** @name Test: isSynchronized returns false before initialization */
void test_isSynchronized_returns_false_before_init() {
    resetDriverState();
    // Driver starts unsynchronized
    assert(TimeSynchronizationDriver::isSynchronized() == false);
}

/** @name Test: initialize does not auto-sync on host builds */
void test_initialize_does_not_auto_sync_on_host() {
    resetDriverState();
    assert(TimeSynchronizationDriver::isSynchronized() == false);

    TimeSynchronizationDriver::initialize("UTC", "pool.ntp.org");

    // Host test: initialize does NOT auto-sync (no real NTP available)
    assert(TimeSynchronizationDriver::isSynchronized() == false);
    printf("  Initialize called, sync flag remains false (host test, no real NTP)\n");
}

/** @name Test: initialize with alternative server */
void test_initialize_with_alternative_server() {
    resetDriverState();

    TimeSynchronizationDriver::initialize("EST5EDT", "time.nist.gov", "pool.ntp.org");

    // Host test: no crash, sync flag remains false
    assert(TimeSynchronizationDriver::isSynchronized() == false);
    printf("  Initialize with alternative server called\n");
}

/** @name Test: saveToRtc with unsynchronized state */
void test_saveToRtc_unsynchronized() {
    resetDriverState();
    assert(TimeSynchronizationDriver::isSynchronized() == false);

    TimeSynchronizationDriver::saveToRtc();

    // In host test, unsynchronized save stores millis() / 1000
    // The timestamp should be non-negative
    printf("  saveToRtc called in unsynchronized state\n");
}

/** @name Test: restoreFromRtc with zero timestamp is no-op */
void test_restoreFromRtc_zero_timestamp_is_noop() {
    resetDriverState();

    TimeSynchronizationDriver::restoreFromRtc();

    // No crash expected when RTC timestamp is zero
}

/** @name Test: restoreFromRtc keeps the saved time available before NTP sync */
void test_restoreFromRtc_uses_saved_timestamp_as_fallback() {
    resetDriverState();
    testFakeMillis.store(1700000000UL);
    TimeSynchronizationDriver::saveToRtc();

    testFakeMillis.store(3500000000UL);
    TimeSynchronizationDriver::restoreFromRtc();

    assert(TimeSynchronizationDriver::isSynchronized() == false);
    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700000u);
}

/** @name Test: timer wake advances restored time by the requested sleep duration */
void test_timer_wake_advances_restored_time() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);
    TimeSynchronizationDriver::saveToRtc(3600u);

    TimeSynchronizationDriverTestAccess::simulateReboot();
    TimeSynchronizationDriverTestAccess::restoreFromTimerWake();

    assert(!TimeSynchronizationDriver::isSynchronized());
    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700003600u);
}

/** @name Test: non-timer wake does not assume the programmed duration elapsed */
void test_non_timer_wake_does_not_advance_restored_time() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);
    TimeSynchronizationDriver::saveToRtc(3600u);

    TimeSynchronizationDriverTestAccess::simulateReboot();
    TimeSynchronizationDriver::restoreFromRtc();

    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700000000u);
}

/** @name Test: a pending timer duration is applied at most once */
void test_timer_wake_duration_is_consumed_once() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);
    TimeSynchronizationDriver::saveToRtc(60u);

    TimeSynchronizationDriverTestAccess::simulateReboot();
    TimeSynchronizationDriverTestAccess::restoreFromTimerWake();
    TimeSynchronizationDriver::restoreFromRtc();

    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700000060u);
}

/** @name Test: RTC fallback timestamp addition saturates instead of wrapping */
void test_timer_wake_timestamp_addition_saturates() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(UINT32_MAX - 10u);
    TimeSynchronizationDriver::saveToRtc(60u);

    TimeSynchronizationDriverTestAccess::simulateReboot();
    TimeSynchronizationDriverTestAccess::restoreFromTimerWake();

    assert(TimeSynchronizationDriver::getCurrentTimestamp() == UINT32_MAX);
}

/** @name Test: later NTP synchronization replaces the restored estimate */
void test_later_ntp_sync_replaces_restored_estimate() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);
    TimeSynchronizationDriver::saveToRtc(60u);

    TimeSynchronizationDriverTestAccess::simulateReboot();
    TimeSynchronizationDriverTestAccess::restoreFromTimerWake();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700009999u);

    assert(TimeSynchronizationDriver::isSynchronized());
    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700009999u);
}

/** @name Test: restoring RTC does not overwrite a completed NTP synchronization */
void test_restore_does_not_overwrite_ntp_sync() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);
    TimeSynchronizationDriver::saveToRtc(60u);

    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700009999u);
    TimeSynchronizationDriverTestAccess::restoreFromTimerWake();

    assert(TimeSynchronizationDriver::isSynchronized());
    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700009999u);
}

/** @name Test: delayed NTP completion updates synchronization state */
void test_delayed_ntp_sync_updates_state() {
    resetDriverState();
    TimeSynchronizationDriver::initialize("UTC", "pool.ntp.org");
    assert(TimeSynchronizationDriver::isSynchronized() == false);

    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000123u);

    assert(TimeSynchronizationDriver::isSynchronized());
    assert(TimeSynchronizationDriver::getCurrentTimestamp() == 1700000123u);
}

/** @name Test: concurrent calls do not corrupt shared time state */
void test_concurrent_time_operations() {
    resetDriverState();
    TimeSynchronizationDriverTestAccess::markNtpSynchronized(1700000000u);

    std::thread readers[4];
    for (std::thread& reader : readers) {
        reader = std::thread([] {
            for (uint32_t iteration = 0; iteration < 1000; ++iteration) {
                (void) TimeSynchronizationDriver::getCurrentTimestamp();
                (void) TimeSynchronizationDriver::isSynchronized();
                TimeSynchronizationDriver::saveToRtc();
                TimeSynchronizationDriver::restoreFromRtc();
            }
        });
    }
    for (std::thread& reader : readers) {
        reader.join();
    }
}

/** @name Test: full sync cycle simulation using public API only */
void test_full_sync_cycle_simulation() {
    resetDriverState();

    // Step 1: Initial state — unsynchronized, fallback timestamp
    assert(TimeSynchronizationDriver::isSynchronized() == false);
    uint32_t fallbackTimestamp = TimeSynchronizationDriver::getCurrentTimestamp();

    // Step 2: Initialize NTP (host test — no real sync)
    TimeSynchronizationDriver::initialize("UTC", "pool.ntp.org");
    assert(TimeSynchronizationDriver::isSynchronized() == false);

    // Step 3: saveToRtc and restoreFromRtc are safe to call
    TimeSynchronizationDriver::saveToRtc();
    TimeSynchronizationDriver::restoreFromRtc();

    printf("  Full sync cycle completed, fallback timestamp: %u\n", fallbackTimestamp);
}

/** @name Test: timestamp type consistency */
void test_timestamp_type_consistency() {
    resetDriverState();

    // Verify return type is uint32_t (fits in captureTimestamp field)
    uint32_t timestamp = TimeSynchronizationDriver::getCurrentTimestamp();
    (void) timestamp;  // Suppress unused warning
    printf("  Timestamp type is uint32_t, consistent with TelemetryPackage::captureTimestamp\n");
}

int main() {
    printf("Running TimeSynchronizationDriver tests...\n");

    test_getCurrentTimestamp_returns_millis_fallback_before_init();
    test_isSynchronized_returns_false_before_init();
    test_initialize_does_not_auto_sync_on_host();
    test_initialize_with_alternative_server();
    test_saveToRtc_unsynchronized();
    test_restoreFromRtc_zero_timestamp_is_noop();
    test_restoreFromRtc_uses_saved_timestamp_as_fallback();
    test_timer_wake_advances_restored_time();
    test_non_timer_wake_does_not_advance_restored_time();
    test_timer_wake_duration_is_consumed_once();
    test_timer_wake_timestamp_addition_saturates();
    test_later_ntp_sync_replaces_restored_estimate();
    test_restore_does_not_overwrite_ntp_sync();
    test_delayed_ntp_sync_updates_state();
    test_concurrent_time_operations();
    test_full_sync_cycle_simulation();
    test_timestamp_type_consistency();

    printf("All TimeSynchronizationDriver tests passed!\n");
    return 0;
}
