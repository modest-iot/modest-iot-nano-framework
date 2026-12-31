#ifndef MODEST_IOT_TEST_DRIVER_GPIO_H
#define MODEST_IOT_TEST_DRIVER_GPIO_H

#include <cstdint>

#include "esp_err.h"

typedef int gpio_num_t;

constexpr gpio_num_t GPIO_NUM_MAX = 40;
constexpr int GPIO_MODE_OUTPUT = 1;
constexpr int GPIO_PULLUP_DISABLE = 0;
constexpr int GPIO_PULLDOWN_DISABLE = 0;
constexpr int GPIO_INTR_DISABLE = 0;

typedef struct {
    std::uint64_t pin_bit_mask;
    int mode;
    int pull_up_en;
    int pull_down_en;
    int intr_type;
} gpio_config_t;

esp_err_t gpio_config(const gpio_config_t* config);
esp_err_t gpio_set_level(gpio_num_t gpioPin, std::uint32_t level);
esp_err_t gpio_reset_pin(gpio_num_t gpioPin);

#endif // MODEST_IOT_TEST_DRIVER_GPIO_H