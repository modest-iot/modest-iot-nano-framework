#ifndef FAKE_ESP_OTA_OPS_H
#define FAKE_ESP_OTA_OPS_H

using esp_err_t = int;
static constexpr esp_err_t ESP_OK = 0;
static constexpr esp_err_t ESP_FAIL = -1;
static constexpr esp_err_t ESP_ERR_NOT_FOUND = 0x105;

struct esp_partition_t {
    int unused;
};

enum esp_ota_img_states_t {
    ESP_OTA_IMG_NEW,
    ESP_OTA_IMG_PENDING_VERIFY,
    ESP_OTA_IMG_VALID,
    ESP_OTA_IMG_INVALID,
    ESP_OTA_IMG_ABORTED,
    ESP_OTA_IMG_UNDEFINED
};

namespace FakeOtaOperations {
    inline esp_partition_t runningPartition{};
    inline esp_ota_img_states_t imageState = ESP_OTA_IMG_VALID;
    inline esp_err_t stateResult = ESP_OK;
    inline esp_err_t markValidResult = ESP_OK;
    inline esp_err_t markInvalidResult = ESP_OK;
    inline int markValidCalls = 0;
    inline int markInvalidCalls = 0;

    inline void reset() {
        imageState = ESP_OTA_IMG_VALID;
        stateResult = ESP_OK;
        markValidResult = ESP_OK;
        markInvalidResult = ESP_OK;
        markValidCalls = 0;
        markInvalidCalls = 0;
    }
}

inline const esp_partition_t* esp_ota_get_running_partition() {
    return &FakeOtaOperations::runningPartition;
}

inline esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* imageState) {
    if (FakeOtaOperations::stateResult == ESP_OK) {
        *imageState = FakeOtaOperations::imageState;
    }
    return FakeOtaOperations::stateResult;
}

inline esp_err_t esp_ota_mark_app_valid_cancel_rollback() {
    FakeOtaOperations::markValidCalls++;
    return FakeOtaOperations::markValidResult;
}

inline esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot() {
    FakeOtaOperations::markInvalidCalls++;
    return FakeOtaOperations::markInvalidResult;
}

#endif // FAKE_ESP_OTA_OPS_H
