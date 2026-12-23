#ifndef MODEST_IOT_IDF_DEVICE_H
#define MODEST_IOT_IDF_DEVICE_H

#include <cstdint>

#include "Command.h"
#include "Event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "modest-iot/Led.h"

namespace modest_iot {

/**
 * Periodic event producer whose handler runs in its own FreeRTOS task.
 * Derived classes must call stop() before tearing down state used by on().
 */
class Device {
public:
    static constexpr int PERIODIC_EVENT_IDENTIFIER = 1;

    Device(gpio_num_t led_gpio, uint32_t interval_ms);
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

    gpio_num_t led_gpio_;
    Led led_;
    uint32_t interval_ms_;
    TickType_t interval_ticks_;
    TaskHandle_t task_;
    SemaphoreHandle_t stopped_signal_;
    esp_err_t task_error_;
};

}

#endif // MODEST_IOT_IDF_DEVICE_H