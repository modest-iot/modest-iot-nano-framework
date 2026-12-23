#ifndef MODEST_IOT_IDF_LED_H
#define MODEST_IOT_IDF_LED_H

#include "Command.h"
#include "driver/gpio.h"
#include "esp_err.h"

namespace modest_iot {

class Led {
public:
    static constexpr int TURN_ON_COMMAND_IDENTIFIER = 100;
    static constexpr int TURN_OFF_COMMAND_IDENTIFIER = 101;
    static constexpr int TOGGLE_LED_COMMAND_IDENTIFIER = 102;

    explicit Led(gpio_num_t gpio_pin);

    Led(const Led&) = delete;
    Led& operator=(const Led&) = delete;

    esp_err_t initialize();
    esp_err_t apply(const Command& command);
    esp_err_t shutdown();

private:
    gpio_num_t gpio_pin_;
    bool initialized_;
    bool active_;
};

}

#endif // MODEST_IOT_IDF_LED_H