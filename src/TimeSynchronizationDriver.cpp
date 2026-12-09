/**
 * @file TimeSynchronizationDriver.cpp
 * @brief Implements NTP-based time synchronization with RTC fallback.
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-12
 * @version 1.0
 */

#include "TimeSynchronizationDriver.h"

#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#pragma clang system_header
#include <time.h>
#pragma clang system_header
#include <sys/time.h>
#pragma clang system_header
#include <esp_sntp.h>
#pragma clang system_header
#include <esp_attr.h>
#pragma clang system_header
#include "esp_sleep.h"
#endif

#if !defined(ARDUINO_ARCH_ESP32)
// Host test: declare millis() from the test fake without pulling in Arduino.h
// (which triggers macOS SDK <atomic>/<time.h> include order bugs)
extern "C" unsigned long millis();
#endif

/** @name Static Member Definitions */
//@{

#if defined(ARDUINO_ARCH_ESP32)
RTC_DATA_ATTR std::atomic<uint32_t> TimeSynchronizationDriver::rtcSavedTimestamp{0};
RTC_DATA_ATTR std::atomic<uint32_t> TimeSynchronizationDriver::rtcExpectedTimerWakeDurationSeconds{0};
#else
std::atomic<uint32_t> TimeSynchronizationDriver::rtcSavedTimestamp{0};
std::atomic<uint32_t> TimeSynchronizationDriver::rtcExpectedTimerWakeDurationSeconds{0};
#endif
std::mutex TimeSynchronizationDriver::rtcStateMutex;
std::atomic<bool> TimeSynchronizationDriver::synchronized{false};
std::atomic<bool> TimeSynchronizationDriver::systemTimeAvailable{false};

//@}

void TimeSynchronizationDriver::initialize(const char* tz, const char* defaultNtpServer,
                                            const char* alternativeNtpServer) {
#if defined(ARDUINO_ARCH_ESP32)
    sntp_set_time_sync_notification_cb([](struct timeval* synchronizedTime) {
        (void) synchronizedTime;
        TimeSynchronizationDriver::markNtpSynchronized();
    });
    // Map framework's intention-revealing parameter names to ESP32's server1/server2
    configTzTime(tz, defaultNtpServer, alternativeNtpServer);
    // Keep the initial wait bounded; the callback records syncs that complete later.
    struct tm tp;
    (void) getLocalTime(&tp, 5000);
#else
    (void) tz;
    (void) defaultNtpServer;
    (void) alternativeNtpServer;
#endif
}

void TimeSynchronizationDriver::markNtpSynchronized() {
    std::lock_guard<std::mutex> stateLock(rtcStateMutex);
    systemTimeAvailable.store(true);
    synchronized.store(true);
}

uint32_t TimeSynchronizationDriver::getCurrentTimestamp() {
#if defined(ARDUINO_ARCH_ESP32)
    if (systemTimeAvailable.load()) {
        return static_cast<uint32_t>(time(nullptr));
    }
#else
    if (systemTimeAvailable.load()) {
        // Host test: return simulated time
        return rtcSavedTimestamp.load();
    }
#endif
    // Fallback: return seconds since boot (not milliseconds) for type consistency
    return static_cast<uint32_t>(millis() / 1000);
}

bool TimeSynchronizationDriver::isSynchronized() {
    return synchronized.load();
}

void TimeSynchronizationDriver::saveToRtc() {
    saveToRtc(0);
}

void TimeSynchronizationDriver::saveToRtc(const uint64_t expectedTimerWakeDurationSeconds) {
    std::lock_guard<std::mutex> stateLock(rtcStateMutex);
    const uint32_t retainedTimerWakeDurationSeconds =
        expectedTimerWakeDurationSeconds > UINT32_MAX
            ? UINT32_MAX
            : static_cast<uint32_t>(expectedTimerWakeDurationSeconds);
#if defined(ARDUINO_ARCH_ESP32)
    if (!systemTimeAvailable.load()) {
        rtcExpectedTimerWakeDurationSeconds.store(0);
        return;
    }
    rtcSavedTimestamp.store(static_cast<uint32_t>(time(nullptr)));
#else
    // Host test: save current simulated time or uptime fallback.
    const uint32_t timestamp = systemTimeAvailable.load()
                                   ? rtcSavedTimestamp.load()
                                   : static_cast<uint32_t>(millis() / 1000);
    rtcSavedTimestamp.store(timestamp);
#endif
    rtcExpectedTimerWakeDurationSeconds.store(retainedTimerWakeDurationSeconds);
}

void TimeSynchronizationDriver::restoreFromRtc() {
#if defined(ARDUINO_ARCH_ESP32)
    const uint32_t wakeupCauses = esp_sleep_get_wakeup_causes();
    restoreFromRtc((wakeupCauses & BIT(ESP_SLEEP_WAKEUP_TIMER)) != 0);
#else
    restoreFromRtc(false);
#endif
}

void TimeSynchronizationDriver::restoreFromRtc(const bool timerWakeup) {
    std::lock_guard<std::mutex> stateLock(rtcStateMutex);
    if (synchronized.load()) {
        rtcExpectedTimerWakeDurationSeconds.store(0);
        return;
    }

    const uint32_t savedTimestamp = rtcSavedTimestamp.load();
    if (savedTimestamp == 0) {
        rtcExpectedTimerWakeDurationSeconds.store(0);
        return;
    }

    uint32_t restoredTimestamp = savedTimestamp;
    const uint32_t expectedTimerWakeDurationSeconds =
        rtcExpectedTimerWakeDurationSeconds.load();
    if (timerWakeup) {
        restoredTimestamp = expectedTimerWakeDurationSeconds > UINT32_MAX - savedTimestamp
                                ? UINT32_MAX
                                : savedTimestamp + expectedTimerWakeDurationSeconds;
    }

#if defined(ARDUINO_ARCH_ESP32)
    // Restore system time from RTC memory
    struct timeval tv;
    tv.tv_sec = static_cast<time_t>(restoredTimestamp);
    tv.tv_usec = 0;
    if (settimeofday(&tv, nullptr) != 0) return;
    // Mark as not fully synchronized — this is approximate time until next NTP sync
#endif
    rtcSavedTimestamp.store(restoredTimestamp);
    rtcExpectedTimerWakeDurationSeconds.store(0);
    synchronized.store(false);
    systemTimeAvailable.store(true);
}
