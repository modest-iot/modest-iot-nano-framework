/**
 * @file OtaUpdateHandler.cpp
 * @brief Implements the OtaUpdateHandler class for Over-The-Air firmware updates via Wi-Fi.
 * @ingroup core_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-14
 * @version 1.0
 */

#include "OtaUpdateHandler.h"
#include <cstring>
#include <mutex>

#ifdef ARDUINO_ARCH_ESP32
#include <ArduinoOTA.h>
#include <esp_ota_ops.h>
#endif

// Static member definitions
std::atomic<bool> OtaUpdateHandler::initialized{false};
std::atomic<bool> OtaUpdateHandler::passwordConfigured{false};
std::atomic<const char*> OtaUpdateHandler::hostname{nullptr};
std::atomic<OtaUpdateStatus> OtaUpdateHandler::status{OtaUpdateStatus::Idle};
std::atomic<int> OtaUpdateHandler::lastError{0};
std::atomic<uint32_t> OtaUpdateHandler::progressInNumberOfBytes{0};
std::atomic<uint32_t> OtaUpdateHandler::totalNumberOfBytes{0};
std::function<void(uint32_t, uint32_t)> OtaUpdateHandler::progressCallback;
std::function<void(int)> OtaUpdateHandler::errorCallback;

namespace {
    std::function<void()> startCallback;
    std::function<void()> endCallback;
    std::mutex callbackMutex;
#if defined(ARDUINO_ARCH_ESP32) && defined(UPDATE_SIGN)
    std::atomic<UpdaterVerifyClass*> signatureVerifier{nullptr};
#endif
}

#if defined(ARDUINO_ARCH_ESP32) && defined(UPDATE_SIGN)
bool OtaUpdateHandler::configureSignatureVerification(UpdaterVerifyClass& verifier) {
    if (initialized.load(std::memory_order_acquire)) {
        return false;
    }
    signatureVerifier.store(&verifier, std::memory_order_release);
    return true;
}
#endif

bool OtaUpdateHandler::begin(const char* hostnameParam) {
    if (!passwordConfigured.load(std::memory_order_acquire)) {
        return false;
    }
#ifdef ARDUINO_ARCH_ESP32
#ifdef UPDATE_SIGN
    UpdaterVerifyClass* verifier = signatureVerifier.load(std::memory_order_acquire);
    if (verifier == nullptr) {
        return false;
    }
    ArduinoOTA.setSignature(verifier);
#else
    return false;
#endif

    if (hostnameParam != nullptr) {
        ArduinoOTA.setHostname(hostnameParam);
        hostname.store(hostnameParam, std::memory_order_release);
    }

    ArduinoOTA.onStart([&] {
        status.store(OtaUpdateStatus::Starting, std::memory_order_relaxed);
        progressInNumberOfBytes.store(0, std::memory_order_relaxed);
        totalNumberOfBytes.store(0, std::memory_order_relaxed);
        OtaStartCallback callback;
        {
            std::lock_guard<std::mutex> lock(callbackMutex);
            callback = startCallback;
        }
        if (callback) {
            callback();
        }
    });

    ArduinoOTA.onEnd([&] {
        if (status.load(std::memory_order_relaxed) == OtaUpdateStatus::Running) {
            status.store(OtaUpdateStatus::Finished, std::memory_order_relaxed);
        }
        OtaEndCallback callback;
        {
            std::lock_guard<std::mutex> lock(callbackMutex);
            callback = endCallback;
        }
        if (callback) {
            callback();
        }
    });

    ArduinoOTA.onProgress([&](const uint32_t progress, const uint32_t total) {
        status.store(OtaUpdateStatus::Running, std::memory_order_relaxed);
        progressInNumberOfBytes.store(progress, std::memory_order_relaxed);
        totalNumberOfBytes.store(total, std::memory_order_relaxed);
        OtaProgressCallback callback;
        {
            std::lock_guard<std::mutex> lock(callbackMutex);
            callback = progressCallback;
        }
        if (callback) {
            callback(progress, total);
        }
    });

    ArduinoOTA.onError([&](const int errorCode) {
        status.store(OtaUpdateStatus::Error, std::memory_order_relaxed);
        lastError.store(errorCode, std::memory_order_relaxed);
        OtaErrorCallback callback;
        {
            std::lock_guard<std::mutex> lock(callbackMutex);
            callback = errorCallback;
        }
        if (callback) {
            callback(errorCode);
        }
    });

    ArduinoOTA.begin();
    status.store(OtaUpdateStatus::Idle, std::memory_order_relaxed);
    initialized.store(true, std::memory_order_release);
    return true;
#else
    if (hostnameParam != nullptr) {
        hostname.store(hostnameParam, std::memory_order_release);
    }
    status.store(OtaUpdateStatus::Idle, std::memory_order_relaxed);
    initialized.store(true, std::memory_order_release);
    return true;
#endif
}

OtaBootValidationResult OtaUpdateHandler::validateRunningFirmware(const bool applicationHealthChecksPassed) {
#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE)
    const esp_partition_t* runningPartition = esp_ota_get_running_partition();
    if (runningPartition == nullptr) {
        return OtaBootValidationResult::Failed;
    }

    esp_ota_img_states_t imageState;
    const esp_err_t stateResult = esp_ota_get_state_partition(runningPartition, &imageState);
    if (stateResult == ESP_ERR_NOT_FOUND) {
        return OtaBootValidationResult::NotPendingVerification;
    }
    if (stateResult != ESP_OK) {
        return OtaBootValidationResult::Failed;
    }
    if (imageState != ESP_OTA_IMG_PENDING_VERIFY) {
        return OtaBootValidationResult::NotPendingVerification;
    }

    if (applicationHealthChecksPassed) {
        return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK
                   ? OtaBootValidationResult::Confirmed
                   : OtaBootValidationResult::Failed;
    }

    return esp_ota_mark_app_invalid_rollback_and_reboot() == ESP_OK
               ? OtaBootValidationResult::RollbackRequested
               : OtaBootValidationResult::Failed;
#else
    static_cast<void>(applicationHealthChecksPassed);
    return OtaBootValidationResult::Unsupported;
#endif
}

void OtaUpdateHandler::setPassword(const char* password) {
    if (password == nullptr || strlen(password) < MINIMUM_PASSWORD_LENGTH_IN_BYTES) {
        return;
    }
#ifdef ARDUINO_ARCH_ESP32
    ArduinoOTA.setPassword(password);
#endif
    passwordConfigured.store(true, std::memory_order_release);
}

void OtaUpdateHandler::onProgress(OtaProgressCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex);
    progressCallback = std::move(callback);
}

void OtaUpdateHandler::onError(OtaErrorCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex);
    errorCallback = std::move(callback);
}

void OtaUpdateHandler::onStart(OtaStartCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex);
    startCallback = std::move(callback);
}

void OtaUpdateHandler::onEnd(OtaEndCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex);
    endCallback = std::move(callback);
}

void OtaUpdateHandler::service() {
#ifdef ARDUINO_ARCH_ESP32
    if (initialized.load(std::memory_order_acquire)) {
        ArduinoOTA.handle();
    }
#endif
}

const char* OtaUpdateHandler::getHostname() {
    return hostname.load(std::memory_order_acquire);
}

OtaUpdateStatus OtaUpdateHandler::getStatus() {
    return status.load(std::memory_order_relaxed);
}

int OtaUpdateHandler::getLastError() {
    return lastError.load(std::memory_order_relaxed);
}

float OtaUpdateHandler::getProgressInPercentage() {
    const uint32_t total = totalNumberOfBytes.load(std::memory_order_relaxed);
    if (total == 0) {
        return 0.0f;
    }
    const uint32_t progress = progressInNumberOfBytes.load(std::memory_order_relaxed);
    return static_cast<float>(progress) / static_cast<float>(total) * 100.0f;
}

bool OtaUpdateHandler::isInitialized() {
    return initialized.load(std::memory_order_acquire);
}
