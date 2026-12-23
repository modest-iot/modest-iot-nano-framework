#include "modest-iot/Led.h"

#include "esp_log.h"

namespace modest_iot {

namespace {
constexpr char TAG[] = "modest_iot_led";
}

Led::Led(const gpio_num_t gpio_pin)
        : gpio_pin_(gpio_pin), initialized_(false), active_(false) {}

esp_err_t Led::initialize() {
    if (gpio_pin_ < 0 || gpio_pin_ >= GPIO_NUM_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    if (initialized_) {
        return ESP_ERR_INVALID_STATE;
    }

    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << static_cast<unsigned int>(gpio_pin_);
    config.mode = GPIO_MODE_OUTPUT;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    config.intr_type = GPIO_INTR_DISABLE;

    esp_err_t result = gpio_config(&config);
    if (result != ESP_OK) {
        return result;
    }

    initialized_ = true;
    result = gpio_set_level(gpio_pin_, 0);
    if (result != ESP_OK) {
        const esp_err_t reset_result = gpio_reset_pin(gpio_pin_);
        if (reset_result == ESP_OK) {
            initialized_ = false;
        } else {
            ESP_LOGE(TAG, "GPIO cleanup after initialization failure: %s", esp_err_to_name(reset_result));
        }
        return result;
    }

    active_ = false;
    return ESP_OK;
}

esp_err_t Led::apply(const Command& command) {
    if (!initialized_) {
        return ESP_ERR_INVALID_STATE;
    }

    bool next_state;
    if (command.identifier == TURN_ON_COMMAND_IDENTIFIER) {
        next_state = true;
    } else if (command.identifier == TURN_OFF_COMMAND_IDENTIFIER) {
        next_state = false;
    } else if (command.identifier == TOGGLE_LED_COMMAND_IDENTIFIER) {
        next_state = !active_;
    } else {
        return ESP_ERR_NOT_SUPPORTED;
    }

    const esp_err_t result = gpio_set_level(gpio_pin_, next_state ? 1 : 0);
    if (result == ESP_OK) {
        active_ = next_state;
    }
    return result;
}

esp_err_t Led::shutdown() {
    if (!initialized_) {
        return ESP_OK;
    }

    const esp_err_t level_result = gpio_set_level(gpio_pin_, 0);
    const esp_err_t reset_result = gpio_reset_pin(gpio_pin_);
    if (level_result == ESP_OK) {
        active_ = false;
    }
    if (reset_result == ESP_OK) {
        initialized_ = false;
        active_ = false;
    }
    return level_result != ESP_OK ? level_result : reset_result;
}

}