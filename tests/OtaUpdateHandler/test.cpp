#include <time.h>
/**
 * @file test.cpp
 * @brief Host unit tests for OtaUpdateHandler (W28).
 *
 * Validates OTA update initialization, status tracking, progress reporting,
 * error handling, and callback registration.
 */

#include "Arduino.h"
#include "ArduinoOTA.h"
#include "OtaUpdateHandler.h"
#include <esp_ota_ops.h>
#include <cassert>
#include <cstdio>
#include <cmath>

class FakeSignatureVerifier : public UpdaterVerifyClass {};

int main() {
    std::printf("Running OtaUpdateHandler tests...\n");

    // =========================================================================
    // Test 1: OtaUpdateHandler not initialized by default
    // =========================================================================
    {
        assert(OtaUpdateHandler::isInitialized() == false);
        std::printf("  [PASS] OtaUpdateHandler not initialized by default\n");
    }

    // =========================================================================
    // Test 2: begin() refuses to start without a password
    // =========================================================================
    {
        assert(OtaUpdateHandler::begin("test-device") == false);
        assert(OtaUpdateHandler::isInitialized() == false);
        OtaUpdateHandler::setPassword("short-password");
        assert(OtaUpdateHandler::begin("test-device") == false);
        assert(OtaUpdateHandler::isInitialized() == false);
        OtaUpdateHandler::setPassword("test-device-specific-password");
        assert(OtaUpdateHandler::begin("test-device") == false);
        assert(OtaUpdateHandler::isInitialized() == false);
        static FakeSignatureVerifier signatureVerifier;
        assert(OtaUpdateHandler::configureSignatureVerification(signatureVerifier));
        bool startCallbackInvoked = false;
        OtaUpdateHandler::onStart([&startCallbackInvoked]() {
            startCallbackInvoked = true;
        });
        ArduinoOTA.invokeStartCallbackDuringBegin = true;
        assert(OtaUpdateHandler::begin("test-device") == true);
        ArduinoOTA.invokeStartCallbackDuringBegin = false;
        OtaUpdateHandler::onStart({});
        assert(OtaUpdateHandler::isInitialized() == true);
        assert(ArduinoOTA.signatureVerifier == &signatureVerifier);
        assert(!OtaUpdateHandler::configureSignatureVerification(signatureVerifier));
        assert(startCallbackInvoked);
        std::printf("  [PASS] begin() initializes OtaUpdateHandler\n");
    }

    // =========================================================================
    // Test 3: Default status is Idle after initialization
    // =========================================================================
    {
        assert(OtaUpdateHandler::getStatus() == OtaUpdateStatus::Idle);
        std::printf("  [PASS] Default status is Idle\n");
    }

    // =========================================================================
    // Test 4: Default error code is 0
    // =========================================================================
    {
        assert(OtaUpdateHandler::getLastError() == 0);
        std::printf("  [PASS] Default error code is 0\n");
    }

    // =========================================================================
    // Test 5: Progress percentage is 0.0 when not started
    // =========================================================================
    {
        assert(std::fabs(OtaUpdateHandler::getProgressInPercentage() - 0.0f) < 0.1f);
        std::printf("  [PASS] Progress percentage is 0.0 when not started\n");
    }

    // =========================================================================
    // Test 5b: service() is safe to call multiple times (no-op when idle)
    // =========================================================================
    {
        // service() is a no-op when no OTA update is in progress.
        // Multiple calls should be safe and not change state.
        OtaUpdateHandler::service();
        OtaUpdateHandler::service();
        assert(OtaUpdateHandler::getStatus() == OtaUpdateStatus::Idle);
        std::printf("  [PASS] service() is safe to call multiple times (no-op when idle)\n");
    }

    // =========================================================================
    // Test 6: setPassword() is safe to call
    // =========================================================================
    {
        OtaUpdateHandler::setPassword("secret123");
        std::printf("  [PASS] setPassword() is safe to call\n");
    }

    // =========================================================================
    // Test 7: Callback registration is safe
    // =========================================================================
    {
        bool progressCalled = false;
        bool errorCalled = false;
        bool startCalled = false;
        bool endCalled = false;

        OtaUpdateHandler::onProgress([&progressCalled](uint32_t, uint32_t) {
            progressCalled = true;
        });

        OtaUpdateHandler::onError([&errorCalled](int) {
            errorCalled = true;
        });

        OtaUpdateHandler::onStart([&startCalled]() {
            startCalled = true;
        });

        OtaUpdateHandler::onEnd([&endCalled]() {
            endCalled = true;
        });

        std::printf("  [PASS] Callback registration is safe\n");
    }

    // =========================================================================
    // Test 8: service() is safe to call when initialized
    // =========================================================================
    {
        OtaUpdateHandler::service();
        std::printf("  [PASS] service() is safe to call when initialized\n");
    }

    // =========================================================================
    // Test 9: OtaUpdateStatus enum values are correct
    // =========================================================================
    {
        assert(static_cast<uint8_t>(OtaUpdateStatus::Idle) == 0);
        assert(static_cast<uint8_t>(OtaUpdateStatus::Starting) == 1);
        assert(static_cast<uint8_t>(OtaUpdateStatus::Running) == 2);
        assert(static_cast<uint8_t>(OtaUpdateStatus::Finished) == 3);
        assert(static_cast<uint8_t>(OtaUpdateStatus::Error) == 4);
        std::printf("  [PASS] OtaUpdateStatus enum values are correct\n");
    }

    // =========================================================================
    // Test 10: begin() with default hostname
    // =========================================================================
    {
        // Reset initialized state for this test
        OtaUpdateHandler::begin();
        assert(OtaUpdateHandler::isInitialized() == true);
        std::printf("  [PASS] begin() with default hostname works\n");
    }

    // =========================================================================
    // Test 11: getHostname() returns the hostname set during begin()
    // =========================================================================
    {
        // Test 10 called begin() with default hostname, so getHostname() should return it
        const char* hostname = OtaUpdateHandler::getHostname();
        assert(hostname != nullptr);
        std::printf("  [PASS] getHostname() returns: %s\n", hostname);
    }

    // =========================================================================
    // Test 12: service() is safe to call multiple times
    // =========================================================================
    {
        // Already initialized from previous tests, but service() should be safe
        OtaUpdateHandler::service();
        OtaUpdateHandler::service();
        OtaUpdateHandler::service();
        std::printf("  [PASS] service() is safe to call multiple times\n");
    }

    // =========================================================================
    // Test 13: setPassword() with nullptr is safe
    // =========================================================================
    {
        OtaUpdateHandler::setPassword(nullptr);
        std::printf("  [PASS] setPassword(nullptr) is safe\n");
    }

    // =========================================================================
    // Test 14: begin() with nullptr hostname is safe
    // =========================================================================
    {
        OtaUpdateHandler::begin(nullptr);
        assert(OtaUpdateHandler::isInitialized() == true);
        std::printf("  [PASS] begin(nullptr) is safe\n");
    }

    // =========================================================================
    // Test 15: OtaProgressCallback type alias is compatible
    // =========================================================================
    {
        bool callbackInvoked = false;
        OtaProgressCallback cb = [&callbackInvoked](uint32_t progressInNumberOfBytesWritten, uint32_t totalNumberOfBytes) {
            (void)progressInNumberOfBytesWritten;
            (void)totalNumberOfBytes;
            callbackInvoked = true;
        };
        // Verify the callback type is callable
        cb(100, 200);
        assert(callbackInvoked == true);
        std::printf("  [PASS] OtaProgressCallback type alias is compatible\n");
    }

    // =========================================================================
    // Test 16: OtaErrorCallback type alias is compatible
    // =========================================================================
    {
        int capturedErrorCode = 0;
        OtaErrorCallback cb = [&capturedErrorCode](int errorCode) {
            capturedErrorCode = errorCode;
        };
        // Verify the callback type is callable and captures the error code
        cb(42);
        assert(capturedErrorCode == 42);
        std::printf("  [PASS] OtaErrorCallback type alias is compatible\n");
    }

    // =========================================================================
    // Test 17: OtaStartCallback type alias is compatible
    // =========================================================================
    {
        bool callbackInvoked = false;
        OtaStartCallback cb = [&callbackInvoked]() {
            callbackInvoked = true;
        };
        // Verify the callback type is callable
        cb();
        assert(callbackInvoked == true);
        std::printf("  [PASS] OtaStartCallback type alias is compatible\n");
    }

    // =========================================================================
    // Test 18: OtaEndCallback type alias is compatible
    // =========================================================================
    {
        bool callbackInvoked = false;
        OtaEndCallback cb = [&callbackInvoked]() {
            callbackInvoked = true;
        };
        // Verify the callback type is callable
        cb();
        assert(callbackInvoked == true);
        std::printf("  [PASS] OtaEndCallback type alias is compatible\n");
    }

    // =========================================================================
    // Test 19: setPassword() before begin() is safe
    // =========================================================================
    {
        // A non-empty password can be configured before initialization.
        OtaUpdateHandler::setPassword("pre-begin-password");
        OtaUpdateHandler::begin("ordered-device");
        assert(OtaUpdateHandler::isInitialized() == true);
        std::printf("  [PASS] setPassword() before begin() is safe\n");
    }

    // =========================================================================
    // Test 20: Re-initialization with begin() is safe
    // =========================================================================
    {
        // Calling begin() again after already initialized should be safe
        assert(OtaUpdateHandler::isInitialized() == true);
        OtaUpdateHandler::begin("re-init-device");
        assert(OtaUpdateHandler::isInitialized() == true);
        assert(OtaUpdateHandler::getStatus() == OtaUpdateStatus::Idle);
        std::printf("  [PASS] Re-initialization with begin() is safe\n");
    }

    // =========================================================================
    // Test 21: Status and error are reset after re-initialization
    // =========================================================================
    {
        // After begin(), status should be Idle and error should be 0
        assert(OtaUpdateHandler::getStatus() == OtaUpdateStatus::Idle);
        assert(OtaUpdateHandler::getLastError() == 0);
        std::printf("  [PASS] Status and error are reset after re-initialization\n");
    }

    // =========================================================================
    // Test 22: Boot validation confirms or rejects pending OTA images
    // =========================================================================
    {
        FakeOtaOperations::reset();
        assert(OtaUpdateHandler::validateRunningFirmware(true) ==
               OtaBootValidationResult::NotPendingVerification);
        assert(FakeOtaOperations::markValidCalls == 0);

        FakeOtaOperations::imageState = ESP_OTA_IMG_PENDING_VERIFY;
        assert(OtaUpdateHandler::validateRunningFirmware(true) == OtaBootValidationResult::Confirmed);
        assert(FakeOtaOperations::markValidCalls == 1);

        FakeOtaOperations::imageState = ESP_OTA_IMG_PENDING_VERIFY;
        assert(OtaUpdateHandler::validateRunningFirmware(false) == OtaBootValidationResult::RollbackRequested);
        assert(FakeOtaOperations::markInvalidCalls == 1);
        std::printf("  [PASS] Boot validation confirms healthy images and requests rollback for unhealthy images\n");
    }

    // =========================================================================
    // Test 23: Boot validation surfaces ESP-IDF state and confirmation errors
    // =========================================================================
    {
        FakeOtaOperations::reset();
        FakeOtaOperations::stateResult = ESP_ERR_NOT_FOUND;
        assert(OtaUpdateHandler::validateRunningFirmware(true) ==
               OtaBootValidationResult::NotPendingVerification);

        FakeOtaOperations::reset();
        FakeOtaOperations::stateResult = ESP_FAIL;
        assert(OtaUpdateHandler::validateRunningFirmware(true) == OtaBootValidationResult::Failed);

        FakeOtaOperations::reset();
        FakeOtaOperations::imageState = ESP_OTA_IMG_PENDING_VERIFY;
        FakeOtaOperations::markValidResult = ESP_FAIL;
        assert(OtaUpdateHandler::validateRunningFirmware(true) == OtaBootValidationResult::Failed);

        FakeOtaOperations::reset();
        FakeOtaOperations::imageState = ESP_OTA_IMG_PENDING_VERIFY;
        FakeOtaOperations::markInvalidResult = ESP_FAIL;
        assert(OtaUpdateHandler::validateRunningFirmware(false) == OtaBootValidationResult::Failed);
        std::printf("  [PASS] Boot validation reports ESP-IDF errors\n");
    }

    std::printf("All OtaUpdateHandler tests passed!\n");
    return 0;
}
