#ifndef MODEST_IOT_TEST_FAKE_PLATFORM_H
#define MODEST_IOT_TEST_FAKE_PLATFORM_H

#include <cstddef>
#include <vector>

#include "driver/gpio.h"

namespace fake {

struct GpioSetCall {
    gpio_num_t gpioPin;
    std::uint32_t level;
    esp_err_t result;
};

void reset();
void setGpioConfigResult(esp_err_t result);
void enqueueGpioSetLevelResult(esp_err_t result);
void enqueueGpioResetResult(esp_err_t result);
void failNextSemaphoreCreation();
void failNextTaskCreation();
int gpioConfigCallCount();
int gpioResetCallCount();
int taskCreateCallCount();
std::vector<GpioSetCall> gpioSetCalls();
bool waitForGpioSetCallCount(std::size_t count, std::uint32_t timeoutInMilliseconds);

}

#endif // MODEST_IOT_TEST_FAKE_PLATFORM_H