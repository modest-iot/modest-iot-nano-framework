#include <ModestIoT.h>

namespace {

class PackageConsumer final : public ModestIoT::Device {
public:
    PackageConsumer() : Device(GPIO_NUM_2, 1000) {}

protected:
    Command on(Event) override {
        return Command(ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
    }
};

}

extern "C" void app_main(void) {
    static PackageConsumer device;
    (void) device.start();
}
