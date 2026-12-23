#include <modest-iot/Led.h>

#include "esp_log.h"

namespace ModestIoT {

namespace {
constexpr char TAG[] = "modest_iot_led";
}

Led::Led(const gpio_num_t gpioPin)
        : gpioPin(gpioPin), initialized(false), active(false) {}

esp_err_t Led::initialize() {
    if (gpioPin < 0 || gpioPin >= GPIO_NUM_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    gpio_config_t config;
    config.pin_bit_mask = 1ULL << static_cast<unsigned int>(gpioPin);
    config.mode = GPIO_MODE_OUTPUT;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    config.intr_type = GPIO_INTR_DISABLE;

    esp_err_t result = gpio_config(&config);
    if (result != ESP_OK) {
        return result;
    }

    initialized = true;
    result = gpio_set_level(gpioPin, 0);
    if (result != ESP_OK) {
        const esp_err_t resetResult = gpio_reset_pin(gpioPin);
        if (resetResult == ESP_OK) {
            initialized = false;
        } else {
            ESP_LOGE(TAG, "GPIO cleanup after initialization failure: %s", esp_err_to_name(resetResult));
        }
        return result;
    }

    active = false;
    return ESP_OK;
}

esp_err_t Led::apply(const Command& command) {
    if (!initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    bool nextState;
    if (command.identifier == TURN_ON_COMMAND_IDENTIFIER) {
        nextState = true;
    } else if (command.identifier == TURN_OFF_COMMAND_IDENTIFIER) {
        nextState = false;
    } else if (command.identifier == TOGGLE_LED_COMMAND_IDENTIFIER) {
        nextState = !active;
    } else {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const esp_err_t result = gpio_set_level(gpioPin, nextState ? 1 : 0);
    if (result == ESP_OK) {
        active = nextState;
    }
    return result;
}

esp_err_t Led::shutdown() {
    if (!initialized) {
        return ESP_OK;
    }

    const esp_err_t levelResult = gpio_set_level(gpioPin, 0);
    const esp_err_t resetResult = gpio_reset_pin(gpioPin);
    if (levelResult == ESP_OK) {
        active = false;
    }
    if (resetResult == ESP_OK) {
        initialized = false;
        active = false;
    }
    return levelResult != ESP_OK ? levelResult : resetResult;
}

}
