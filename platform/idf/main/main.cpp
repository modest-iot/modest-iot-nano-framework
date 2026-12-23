#include <cstdint>

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include <ModestIoT.h>

namespace {

constexpr char TAG[] = "modest_iot_example";
constexpr std::uint32_t EVENT_INTERVAL_IN_MILLISECONDS = 1000;

class BlinkDevice final : public ModestIoT::Device {
public:
    explicit BlinkDevice(const gpio_num_t gpio)
            : Device(gpio, EVENT_INTERVAL_IN_MILLISECONDS) {}

    ~BlinkDevice() override {
        const esp_err_t result = stop();
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "Could not stop native runtime: %s", esp_err_to_name(result));
        }
    }

protected:
    Command on(Event event) override {
        ESP_LOGI(TAG, "Received periodic event %d", event.identifier);
        return Command(ModestIoT::Led::TOGGLE_LED_COMMAND_IDENTIFIER);
    }
};

BlinkDevice device(static_cast<gpio_num_t>(CONFIG_MODEST_IOT_LED_GPIO));

}

extern "C" void app_main(void) {
    const esp_err_t result = device.start();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Could not start native runtime: %s", esp_err_to_name(result));
    }
}