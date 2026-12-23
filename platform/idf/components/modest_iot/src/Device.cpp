#include <modest-iot/Device.h>

#include "esp_log.h"

namespace ModestIoT {

namespace {
constexpr char TAG[] = "modest_iot_device";
}

Device::Device(const gpio_num_t ledGpio, const uint32_t intervalInMilliseconds)
        : ledGpio(ledGpio),
          led(ledGpio),
          intervalInMilliseconds(intervalInMilliseconds),
          intervalTicks(0),
          task(nullptr),
          stoppedSignal(nullptr),
          taskError(ESP_OK) {}

Device::~Device() {
    const esp_err_t result = stop();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Runtime shutdown failed: %s", esp_err_to_name(result));
    }
    if (stoppedSignal != nullptr) {
        vSemaphoreDelete(stoppedSignal);
    }
}

esp_err_t Device::start() {
    if (task != nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (intervalInMilliseconds == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    intervalTicks = pdMS_TO_TICKS(intervalInMilliseconds);
    if (intervalTicks == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (stoppedSignal == nullptr) {
        stoppedSignal = xSemaphoreCreateBinary();
        if (stoppedSignal == nullptr) {
            return ESP_ERR_NO_MEM;
        }
    }

    esp_err_t result = led.initialize();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "LED GPIO initialization failed: %s", esp_err_to_name(result));
        const esp_err_t cleanup_result = led.shutdown();
        if (cleanup_result != ESP_OK) {
            ESP_LOGE(TAG, "GPIO cleanup after initialization failure: %s", esp_err_to_name(cleanup_result));
        }
        return result;
    }

    taskError = ESP_OK;
    if (xTaskCreate(taskEntry, "modest_iot", TASK_STACK_SIZE, this, TASK_PRIORITY, &task) != pdPASS) {
        task = nullptr;
        const esp_err_t cleanup_result = led.shutdown();
        if (cleanup_result != ESP_OK) {
            ESP_LOGE(TAG, "GPIO cleanup after task creation failure: %s", esp_err_to_name(cleanup_result));
        }
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Runtime started on GPIO %d with a %lu millisecond interval",
             static_cast<int>(ledGpio), static_cast<unsigned long>(intervalInMilliseconds));
    return ESP_OK;
}

esp_err_t Device::stop() {
    if (task == nullptr) {
        return ESP_OK;
    }
    if (xTaskGetCurrentTaskHandle() == task) {
        return ESP_ERR_INVALID_STATE;
    }

    xTaskNotifyGive(task);
    if (xSemaphoreTake(stoppedSignal, portMAX_DELAY) != pdTRUE) {
        return ESP_FAIL;
    }

    task = nullptr;
    const esp_err_t result = taskError;
    taskError = ESP_OK;
    return result;
}

void Device::taskEntry(void* context) {
    static_cast<Device*>(context)->run();
}

void Device::run() {
    while (ulTaskNotifyTake(pdTRUE, intervalTicks) == 0) {
        if (taskError != ESP_OK) {
            continue;
        }

        const Event event(PERIODIC_EVENT_IDENTIFIER);
        const Command command = on(event);
        taskError = led.apply(command);
        if (taskError != ESP_OK) {
            ESP_LOGE(TAG, "Command execution failed: %s", esp_err_to_name(taskError));
        }
    }

    const esp_err_t cleanup_result = led.shutdown();
    if (taskError == ESP_OK) {
        taskError = cleanup_result;
    } else if (cleanup_result != ESP_OK) {
        ESP_LOGE(TAG, "GPIO cleanup after runtime failure: %s", esp_err_to_name(cleanup_result));
    }

    xSemaphoreGive(stoppedSignal);
    vTaskDelete(nullptr);
}

}
