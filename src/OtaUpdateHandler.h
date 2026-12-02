/**
 * @file OtaUpdateHandler.h
 * @brief Declares the OtaUpdateHandler class for Over-The-Air firmware updates via Wi-Fi
 * @ingroup core_module
 * @copyright (c) 2025-2026 Angel Velasquez
 * @date 2026-11-14
 * @version 1.0
 */

#ifndef MODEST_IOT_NANO_FRAMEWORK_OTA_HANDLER_H
#define MODEST_IOT_NANO_FRAMEWORK_OTA_HANDLER_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>

#if defined(ARDUINO_ARCH_ESP32) && defined(UPDATE_SIGN)
class UpdaterVerifyClass;
#endif

/**
 * @brief OTA update status codes for tracking the current state of an update.
 */
enum class OtaUpdateStatus : uint8_t {
    Idle,         ///< No update in progress; ready to accept a new update.
    Starting,     ///< Update has been initiated; waiting for data.
    Running,      ///< Firmware data is being received and written.
    Finished,     ///< Update completed successfully; device should restart.
    Error         ///< Update failed; error code available via getLastError().
};

/**
 * @brief Result of validating the running image during its first boot after OTA.
 */
enum class OtaBootValidationResult : uint8_t {
    NotPendingVerification, ///< No pending first-boot image requires validation.
    Confirmed,              ///< Health checks passed and the bootloader accepted the image.
    RollbackRequested,      ///< Health checks failed and rollback was requested.
    Unsupported,            ///< ESP32 application rollback is unavailable in this build.
    Failed                  ///< The bootloader could not validate or reject the running image.
};

/**
 * @brief Callback type for reporting OTA update progress.
 *
 * @param progressInNumberOfBytesWritten Bytes written so far.
 * @param totalNumberOfBytes Total bytes expected.
 */
using OtaProgressCallback = std::function<void(uint32_t progressInNumberOfBytesWritten, uint32_t totalNumberOfBytes)>;

/**
 * @brief Callback type for reporting OTA update errors.
 *
 * @param errorCode Numeric error code from the underlying OTA library.
 */
using OtaErrorCallback = std::function<void(int errorCode)>;

/**
 * @brief Callback type for when an OTA update starts.
 */
using OtaStartCallback = std::function<void()>;

/**
 * @brief Callback type for when an OTA update ends.
 */
using OtaEndCallback = std::function<void()>;

/**
 * @brief Manages Over-The-Air (OTA) firmware updates via Wi-Fi.
 *
 * Wraps the ESP32 ArduinoOTA library to provide a simple, static API for
 * receiving signed firmware updates over the network. Supports hostname
 * configuration, password protection, signature verification, and callbacks.
 *
 * All methods are static — the component is a singleton infrastructure service.
 * On ESP32, the listener will not start until a sufficiently long password and
 * an image-signature verifier are configured. The build must enable `UPDATE_SIGN`.
 *
 * @par Example
 * @code
 * #if !defined(ARDUINO_ARCH_ESP32) || !defined(UPDATE_SIGN)
 * #error "Signed OTA requires ESP32 and UPDATE_SIGN support"
 * #endif
 * #include <Updater_Signing.h>
 * #include "public_key.h"
 * static UpdaterRSAVerifier signatureVerifier(PUBLIC_KEY, PUBLIC_KEY_LEN, HASH_SHA256);
 * static constexpr char OTA_PASSWORD[] = "replace-with-a-unique-device-password";
 *
 * bool configureOtaUpdates() {
 *     if (!OtaUpdateHandler::configureSignatureVerification(signatureVerifier)) {
 *         return false;
 *     }
 *     OtaUpdateHandler::setPassword(OTA_PASSWORD);
 *     OtaUpdateHandler::onProgress([](uint32_t bytesWritten, uint32_t totalBytes) {
 *         const float percent = 100.0f * bytesWritten / totalBytes;
 *         Serial.printf("OTA Progress: %.1f%% complete", percent);
 *     });
 *     return OtaUpdateHandler::begin("my-device-name");
 * }
 *
 * @endcode
 *
 * Replace the password placeholder with a unique provisioned secret; do not commit a
 * production password. Register callbacks and configure the verifier before begin().
 * Call `OtaUpdateHandler::service()` from your `Device::maintainNetworkServices()` override.
 *
 * @par Threading
 * @runs_on{network} — `service()` should be called from the network dispatcher task
 * via `maintainNetworkServices()` to process incoming OTA update requests.
 * Status and progress accessors are safe to read from other tasks. User callbacks
 * are copied under synchronization and invoked from the network dispatcher context;
 * register them before `begin()` so they are available for the first update event.
 */
class OtaUpdateHandler {
public:
    static constexpr size_t MINIMUM_PASSWORD_LENGTH_IN_BYTES = 16; ///< Minimum accepted OTA password length.

    /**
     * @brief Initializes the OTA update service.
     * @param hostname Device hostname for OTA discovery (default: "modest-iot").
     * @return `true` if the OTA service started successfully; `false` if the
     *         password, signature verifier, or signed-update build support is missing.
     *
     * Configures the device hostname and starts the OTA update listener.
     * The device will be discoverable on the network for OTA updates.
     *
     * @note Must be called after Wi-Fi is connected. Call once during device setup.
     * The hostname is used by the Arduino IDE to identify the device when
     * selecting the OTA port for uploading firmware.
     * @note Calling begin() multiple times resets the status to Idle and clears
     * any error code, but does not reset callbacks registered via onProgress(),
     * onError(), onStart(), or onEnd(). Callbacks persist across re-initialization.
     */
    static bool begin(const char* hostname = "modest-iot");

#if defined(ARDUINO_ARCH_ESP32) && defined(UPDATE_SIGN)
    /**
     * @brief Configures the verifier required to accept signed OTA images.
     * @param verifier Public-key verifier used by the ESP32 Arduino Update library.
     * @return `true` when registered before the OTA listener starts.
     *
     * The verifier is non-owning and must remain alive for the lifetime of the
     * listener. Call this before `begin()`; an unconfigured verifier prevents
     * the listener from starting.
     */
    static bool configureSignatureVerification(UpdaterVerifyClass& verifier);
#endif

    /**
     * @brief Confirms a pending OTA image after application health checks, or requests rollback.
     * @param applicationHealthChecksPassed True only after required startup checks have passed.
     * @return The result of checking or updating the ESP-IDF OTA image state.
     *
     * When ESP-IDF application rollback is enabled and the running image is pending verification,
     * a passing health check marks it valid. A failed check marks it invalid and requests an
     * immediate rollback/reboot. Call once during startup, after application-specific checks.
     * This does not enable bootloader rollback or verify image signatures by itself.
     */
    [[nodiscard]] static OtaBootValidationResult validateRunningFirmware(bool applicationHealthChecksPassed);

    /**
     * @brief Sets the password required for OTA updates.
     * @param password Password string for authenticating OTA update requests.
     * @note Must be called with a password at least MINIMUM_PASSWORD_LENGTH_IN_BYTES bytes long before begin().
     *       Null or shorter values are ignored so a weak or unprotected OTA listener cannot start.
     */
    static void setPassword(const char* password);

    /**
     * @brief Registers a callback for reporting update progress.
     * @param callback Function called periodically during an update with progress data.
     * @note The callback receives the number of bytes written and the total bytes expected.
     *       Use this to display progress indicators on an LCD or LED.
     */
    static void onProgress(OtaProgressCallback callback);

    /**
     * @brief Registers a callback for reporting update errors.
     * @param callback Function called when an OTA error occurs.
     * @note The callback receives the numeric error code from the underlying OTA library.
     */
    static void onError(OtaErrorCallback callback);

    /**
     * @brief Registers a callback for when an update starts.
     * @param callback Function called when an OTA update begins.
     * @note Use this to pause non-essential tasks or log the start of an update.
     */
    static void onStart(OtaStartCallback callback);

    /**
     * @brief Registers a callback for when an update ends.
     * @param callback Function called when an OTA update completes (success or failure).
     * @note Use this to log completion status or trigger a restart.
     */
    static void onEnd(OtaEndCallback callback);

    /**
     * @brief Processes incoming OTA update requests.
     *
     * Must be called periodically from the network dispatcher task via
     * `Device::maintainNetworkServices()` to handle incoming OTA update
     * connections and data transfers.
     *
     * @note This is a non-blocking call that returns immediately.
     *       During an active update, it handles the data transfer internally.
     */
    static void service();

    /**
     * @brief Returns the OTA hostname.
     * @return The hostname set during begin(), or nullptr if not set.
     * @note Returns the hostname used for device discovery on the network.
     */
    [[nodiscard]] static const char* getHostname();

    /**
     * @brief Returns the current OTA update status.
     * @return OtaUpdateStatus enum value indicating the current state.
     */
    [[nodiscard]] static OtaUpdateStatus getStatus();

    /**
     * @brief Returns the last OTA error code.
     * @return Error code from the last failed OTA update, or 0 if no error.
     * @note Check this after getStatus() returns OtaUpdateStatus::Error.
     */
    [[nodiscard]] static int getLastError();

    /**
     * @brief Returns the current update progress percentage.
     * @return Progress from 0.0 (not started) to 100.0 (complete).
     * @note Returns 0.0 when no update is in progress.
     */
    [[nodiscard]] static float getProgressInPercentage();

    /**
     * @brief Checks whether the OTA service has been initialized.
     * @return `true` if begin() has been called successfully.
     */
    [[nodiscard]] static bool isInitialized();

private:
    static std::atomic<bool> initialized; ///< Tracks whether begin() was called successfully.
    static std::atomic<bool> passwordConfigured; ///< Tracks whether a non-empty OTA password was configured.
    static std::atomic<const char*> hostname; ///< OTA hostname for device discovery.
    static std::atomic<OtaUpdateStatus> status; ///< Current OTA update status.
    static std::atomic<int> lastError; ///< Last OTA error code.
    static std::atomic<uint32_t> progressInNumberOfBytes; ///< Bytes written during current update.
    static std::atomic<uint32_t> totalNumberOfBytes; ///< Total bytes expected for current update.
    static std::function<void(uint32_t, uint32_t)> progressCallback; ///< User-provided progress callback.
    static std::function<void(int)> errorCallback; ///< User-provided error callback.
};

#endif // MODEST_IOT_NANO_FRAMEWORK_OTA_HANDLER_H
