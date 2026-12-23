#include "modest-iot/Device.h"

#include "esp_log.h"

namespace modest_iot {

namespace {
constexpr char TAG[] = "modest_iot_device";
}

Device::Device(const gpio_num_t led_gpio, const uint32_t interval_ms)
        : led_gpio_(led_gpio),
          led_(led_gpio),
          interval_ms_(interval_ms),
          interval_ticks_(0),
          task_(nullptr),
          stopped_signal_(nullptr),
          task_error_(ESP_OK) {}

Device::~Device() {
    const esp_err_t result = stop();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Runtime shutdown failed: %s", esp_err_to_name(result));
    }
    if (stopped_signal_ != nullptr) {
        vSemaphoreDelete(stopped_signal_);
    }
}

esp_err_t Device::start() {
    if (task_ != nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (interval_ms_ == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    interval_ticks_ = pdMS_TO_TICKS(interval_ms_);
    if (interval_ticks_ == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (stopped_signal_ == nullptr) {
        stopped_signal_ = xSemaphoreCreateBinary();
        if (stopped_signal_ == nullptr) {
            return ESP_ERR_NO_MEM;
        }
    }

    esp_err_t result = led_.initialize();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "LED GPIO initialization failed: %s", esp_err_to_name(result));
        const esp_err_t cleanup_result = led_.shutdown();
        if (cleanup_result != ESP_OK) {
            ESP_LOGE(TAG, "GPIO cleanup after initialization failure: %s", esp_err_to_name(cleanup_result));
        }
        return result;
    }

    task_error_ = ESP_OK;
    if (xTaskCreate(taskEntry, "modest_iot", TASK_STACK_SIZE, this, TASK_PRIORITY, &task_) != pdPASS) {
        task_ = nullptr;
        const esp_err_t cleanup_result = led_.shutdown();
        if (cleanup_result != ESP_OK) {
            ESP_LOGE(TAG, "GPIO cleanup after task creation failure: %s", esp_err_to_name(cleanup_result));
        }
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Runtime started on GPIO %d with a %lu ms interval",
             static_cast<int>(led_gpio_), static_cast<unsigned long>(interval_ms_));
    return ESP_OK;
}

esp_err_t Device::stop() {
    if (task_ == nullptr) {
        return ESP_OK;
    }
    if (xTaskGetCurrentTaskHandle() == task_) {
        return ESP_ERR_INVALID_STATE;
    }

    xTaskNotifyGive(task_);
    if (xSemaphoreTake(stopped_signal_, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }

    task_ = nullptr;
    const esp_err_t result = task_error_;
    task_error_ = ESP_OK;
    return result;
}

void Device::taskEntry(void* context) {
    static_cast<Device*>(context)->run();
}

void Device::run() {
    while (ulTaskNotifyTake(pdTRUE, interval_ticks_) == 0) {
        if (task_error_ != ESP_OK) {
            continue;
        }

        const Event event(PERIODIC_EVENT_IDENTIFIER);
        const Command command = on(event);
        task_error_ = led_.apply(command);
        if (task_error_ != ESP_OK) {
            ESP_LOGE(TAG, "Command execution failed: %s", esp_err_to_name(task_error_));
        }
    }

    const esp_err_t cleanup_result = led_.shutdown();
    if (task_error_ == ESP_OK) {
        task_error_ = cleanup_result;
    } else if (cleanup_result != ESP_OK) {
        ESP_LOGE(TAG, "GPIO cleanup after runtime failure: %s", esp_err_to_name(cleanup_result));
    }

    xSemaphoreGive(stopped_signal_);
    vTaskDelete(nullptr);
}

}