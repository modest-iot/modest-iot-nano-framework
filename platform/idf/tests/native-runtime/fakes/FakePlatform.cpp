#include "FakePlatform.h"

#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <deque>
#include <mutex>
#include <new>
#include <thread>

#include "esp_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

struct FakeTask {
    FakeTask(const TaskFunction_t function, void* taskContext) : taskFunction(function), context(taskContext) {}

    TaskFunction_t taskFunction;
    void* context;
    std::mutex mutex;
    std::condition_variable condition;
    std::uint32_t notifications = 0;
};

struct FakeSemaphore {
    std::mutex mutex;
    std::condition_variable condition;
    bool available = false;
};

namespace {

std::mutex platformMutex;
std::condition_variable platformCondition;
esp_err_t gpioConfigResult = ESP_OK;
std::deque<esp_err_t> gpioSetLevelResults;
std::deque<esp_err_t> gpioResetResults;
std::vector<fake::GpioSetCall> setCalls;
int gpioConfigCalls = 0;
int gpioResetCalls = 0;
int taskCreateCalls = 0;
bool failSemaphoreCreation = false;
bool failTaskCreation = false;
thread_local TaskHandle_t currentTask = nullptr;

std::chrono::milliseconds ticksToDuration(const TickType_t ticks) {
    return std::chrono::milliseconds(static_cast<std::uint64_t>(ticks) * portTICK_PERIOD_MS);
}

}

namespace fake {

void reset() {
    std::lock_guard<std::mutex> lock(platformMutex);
    gpioConfigResult = ESP_OK;
    gpioSetLevelResults.clear();
    gpioResetResults.clear();
    setCalls.clear();
    gpioConfigCalls = 0;
    gpioResetCalls = 0;
    taskCreateCalls = 0;
    failSemaphoreCreation = false;
    failTaskCreation = false;
}

void setGpioConfigResult(const esp_err_t result) {
    std::lock_guard<std::mutex> lock(platformMutex);
    gpioConfigResult = result;
}

void enqueueGpioSetLevelResult(const esp_err_t result) {
    std::lock_guard<std::mutex> lock(platformMutex);
    gpioSetLevelResults.push_back(result);
}

void enqueueGpioResetResult(const esp_err_t result) {
    std::lock_guard<std::mutex> lock(platformMutex);
    gpioResetResults.push_back(result);
}

void failNextSemaphoreCreation() {
    std::lock_guard<std::mutex> lock(platformMutex);
    failSemaphoreCreation = true;
}

void failNextTaskCreation() {
    std::lock_guard<std::mutex> lock(platformMutex);
    failTaskCreation = true;
}

int gpioConfigCallCount() {
    std::lock_guard<std::mutex> lock(platformMutex);
    return gpioConfigCalls;
}

int gpioResetCallCount() {
    std::lock_guard<std::mutex> lock(platformMutex);
    return gpioResetCalls;
}

int taskCreateCallCount() {
    std::lock_guard<std::mutex> lock(platformMutex);
    return taskCreateCalls;
}

std::vector<GpioSetCall> gpioSetCalls() {
    std::lock_guard<std::mutex> lock(platformMutex);
    return setCalls;
}

bool waitForGpioSetCallCount(const std::size_t count, const std::uint32_t timeoutInMilliseconds) {
    std::unique_lock<std::mutex> lock(platformMutex);
    return platformCondition.wait_for(lock, std::chrono::milliseconds(timeoutInMilliseconds), [count] {
        return setCalls.size() >= count;
    });
}

}

const char* esp_err_to_name(const esp_err_t error) {
    switch (error) {
        case ESP_OK:
            return "ESP_OK";
        case ESP_FAIL:
            return "ESP_FAIL";
        case ESP_ERR_NO_MEM:
            return "ESP_ERR_NO_MEM";
        case ESP_ERR_INVALID_ARG:
            return "ESP_ERR_INVALID_ARG";
        case ESP_ERR_INVALID_STATE:
            return "ESP_ERR_INVALID_STATE";
        case ESP_ERR_NOT_SUPPORTED:
            return "ESP_ERR_NOT_SUPPORTED";
        default:
            return "ESP_ERR_UNKNOWN";
    }
}

void fakeEspLog(const char*, const char*, ...) {}

esp_err_t gpio_config(const gpio_config_t*) {
    std::lock_guard<std::mutex> lock(platformMutex);
    ++gpioConfigCalls;
    return gpioConfigResult;
}

esp_err_t gpio_set_level(const gpio_num_t gpioPin, const std::uint32_t level) {
    esp_err_t result;
    {
        std::lock_guard<std::mutex> lock(platformMutex);
        result = gpioSetLevelResults.empty() ? ESP_OK : gpioSetLevelResults.front();
        if (!gpioSetLevelResults.empty()) {
            gpioSetLevelResults.pop_front();
        }
        setCalls.push_back({gpioPin, level, result});
    }
    platformCondition.notify_all();
    return result;
}

esp_err_t gpio_reset_pin(const gpio_num_t) {
    std::lock_guard<std::mutex> lock(platformMutex);
    ++gpioResetCalls;
    const esp_err_t result = gpioResetResults.empty() ? ESP_OK : gpioResetResults.front();
    if (!gpioResetResults.empty()) {
        gpioResetResults.pop_front();
    }
    return result;
}

SemaphoreHandle_t xSemaphoreCreateBinary() {
    {
        std::lock_guard<std::mutex> lock(platformMutex);
        if (failSemaphoreCreation) {
            failSemaphoreCreation = false;
            return nullptr;
        }
    }
    return new (std::nothrow) FakeSemaphore;
}

BaseType_t xSemaphoreTake(const SemaphoreHandle_t semaphore, const TickType_t ticksToWait) {
    if (semaphore == nullptr) {
        return pdFALSE;
    }

    std::unique_lock<std::mutex> lock(semaphore->mutex);
    if (ticksToWait == portMAX_DELAY) {
        semaphore->condition.wait(lock, [semaphore] { return semaphore->available; });
    } else if (!semaphore->condition.wait_for(lock, ticksToDuration(ticksToWait),
                                              [semaphore] { return semaphore->available; })) {
        return pdFALSE;
    }
    semaphore->available = false;
    return pdTRUE;
}

BaseType_t xSemaphoreGive(const SemaphoreHandle_t semaphore) {
    if (semaphore == nullptr) {
        return pdFALSE;
    }

    {
        std::lock_guard<std::mutex> lock(semaphore->mutex);
        semaphore->available = true;
    }
    semaphore->condition.notify_one();
    return pdTRUE;
}

void vSemaphoreDelete(const SemaphoreHandle_t semaphore) {
    delete semaphore;
}

BaseType_t xTaskCreate(const TaskFunction_t taskFunction, const char*, const std::uint32_t,
                       void* context, const UBaseType_t, TaskHandle_t* const createdTask) {
    {
        std::lock_guard<std::mutex> lock(platformMutex);
        ++taskCreateCalls;
        if (failTaskCreation) {
            failTaskCreation = false;
            return pdFAIL;
        }
    }

    TaskHandle_t task = new (std::nothrow) FakeTask(taskFunction, context);
    if (task == nullptr) {
        return pdFAIL;
    }
    *createdTask = task;

    try {
        std::thread([task] {
            currentTask = task;
            task->taskFunction(task->context);
        }).detach();
    } catch (...) {
        *createdTask = nullptr;
        delete task;
        return pdFAIL;
    }
    return pdPASS;
}

TaskHandle_t xTaskGetCurrentTaskHandle() {
    return currentTask;
}

BaseType_t xTaskNotifyGive(const TaskHandle_t task) {
    if (task == nullptr) {
        return pdFAIL;
    }

    {
        std::lock_guard<std::mutex> lock(task->mutex);
        ++task->notifications;
    }
    task->condition.notify_one();
    return pdPASS;
}

std::uint32_t ulTaskNotifyTake(const BaseType_t clearCountOnExit, const TickType_t ticksToWait) {
    if (currentTask == nullptr) {
        return 0;
    }

    std::unique_lock<std::mutex> lock(currentTask->mutex);
    if (ticksToWait == portMAX_DELAY) {
        currentTask->condition.wait(lock, [] { return currentTask->notifications > 0; });
    } else if (!currentTask->condition.wait_for(lock, ticksToDuration(ticksToWait),
                                                 [] { return currentTask->notifications > 0; })) {
        return 0;
    }

    const std::uint32_t notifications = currentTask->notifications;
    if (clearCountOnExit == pdTRUE) {
        currentTask->notifications = 0;
    } else {
        --currentTask->notifications;
    }
    return notifications;
}

void vTaskDelete(const TaskHandle_t task) {
    if (task == nullptr) {
        TaskHandle_t finishedTask = currentTask;
        currentTask = nullptr;
        delete finishedTask;
    }
}