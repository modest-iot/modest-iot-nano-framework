#ifndef MODEST_IOT_IDF_DEVICE_H
#define MODEST_IOT_IDF_DEVICE_H

#include <cstdint>

#include "modest-iot/Command.h"
#include "modest-iot/Event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "modest-iot/Led.h"

namespace ModestIoT {

/**
 * Periodic event producer whose handler runs in its own FreeRTOS task.
 * Derived classes must call stop() before tearing down state used by on().
 */
class Device {
public:
    static constexpr int PERIODIC_EVENT_IDENTIFIER = 1;

    Device(gpio_num_t ledGpio, uint32_t intervalInMilliseconds);
    virtual ~Device();

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    esp_err_t start();
    esp_err_t stop();

protected:
    virtual Command on(Event event) = 0;

private:
    static constexpr uint32_t TASK_STACK_SIZE = 4096;
    static constexpr UBaseType_t TASK_PRIORITY = tskIDLE_PRIORITY + 1;

    static void taskEntry(void* context);
    void run();

    gpio_num_t ledGpio;
    Led led;
    uint32_t intervalInMilliseconds;
    TickType_t intervalTicks;
    TaskHandle_t task;
    SemaphoreHandle_t stoppedSignal;
    esp_err_t taskError;
};

}

#endif // MODEST_IOT_IDF_DEVICE_H
