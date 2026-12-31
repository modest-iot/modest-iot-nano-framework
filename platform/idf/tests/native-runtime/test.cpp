#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "FakePlatform.h"
#include "modest-iot/Device.h"
#include "modest-iot/Led.h"

namespace {

using namespace std::chrono_literals;

void check(const bool condition, const char* expression, const int line) {
    if (!condition) {
        throw std::runtime_error(std::string("line ") + std::to_string(line) + ": " + expression);
    }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

class RecordingDevice final : public ModestIoT::Device {
public:
    RecordingDevice(const gpio_num_t gpioPin, const std::uint32_t intervalInMilliseconds, const int commandIdentifier)
            : Device(gpioPin, intervalInMilliseconds), command(commandIdentifier) {}

    ~RecordingDevice() override {
        (void) stop();
    }

    void blockHandler() {
        std::lock_guard<std::mutex> lock(mutex);
        handlerBlocked = true;
    }

    void requestStopFromHandler() {
        std::lock_guard<std::mutex> lock(mutex);
        stopFromHandlerRequested = true;
    }

    bool waitForEventCount(const std::size_t count, const std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        return condition.wait_for(lock, timeout, [this, count] { return eventIdentifiers.size() >= count; });
    }

    bool waitForBlockedHandler(const std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        return condition.wait_for(lock, timeout, [this] { return handlerEntered; });
    }

    bool waitForHandlerStopResult(const esp_err_t expected, const std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(mutex);
        return condition.wait_for(lock, timeout, [this, expected] {
            return stopResultFromHandler.load() == expected;
        });
    }

    void releaseHandler() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            handlerReleased = true;
        }
        condition.notify_all();
    }

    std::size_t eventCount() {
        std::lock_guard<std::mutex> lock(mutex);
        return eventIdentifiers.size();
    }

    esp_err_t handlerStopResult() const {
        return stopResultFromHandler.load();
    }

    std::vector<int> events() {
        std::lock_guard<std::mutex> lock(mutex);
        return eventIdentifiers;
    }

protected:
    Command on(const Event event) override {
        bool attemptStop;
        {
            std::unique_lock<std::mutex> lock(mutex);
            eventIdentifiers.push_back(event.identifier);
            handlerEntered = true;
            condition.notify_all();
            if (handlerBlocked) {
                condition.wait(lock, [this] { return handlerReleased; });
            }
            attemptStop = stopFromHandlerRequested;
        }
        if (attemptStop) {
            const esp_err_t result = stop();
            {
                std::lock_guard<std::mutex> lock(mutex);
                stopResultFromHandler.store(result);
            }
            condition.notify_all();
        }
        return command;
    }

private:
    const Command command;
    std::mutex mutex;
    std::condition_variable condition;
    std::vector<int> eventIdentifiers;
    bool handlerBlocked = false;
    bool handlerEntered = false;
    bool handlerReleased = false;
    bool stopFromHandlerRequested = false;
    std::atomic<esp_err_t> stopResultFromHandler{ESP_FAIL};
};

void ledValidatesCommandsAndPropagatesGpioFailures() {
    fake::reset();

    ModestIoT::Led invalidLed(-1);
    CHECK(invalidLed.initialize() == ESP_ERR_INVALID_ARG);
    CHECK(fake::gpioConfigCallCount() == 0);

    ModestIoT::Led led(2);
    CHECK(led.apply(Command(ModestIoT::Led::TURN_ON_COMMAND_IDENTIFIER)) == ESP_ERR_INVALID_STATE);

    fake::setGpioConfigResult(ESP_FAIL);
    CHECK(led.initialize() == ESP_FAIL);
    fake::setGpioConfigResult(ESP_OK);
    CHECK(led.initialize() == ESP_OK);

    CHECK(led.apply(Command(-1)) == ESP_ERR_NOT_SUPPORTED);
    fake::enqueueGpioSetLevelResult(ESP_FAIL);
    CHECK(led.apply(Command(ModestIoT::Led::TURN_ON_COMMAND_IDENTIFIER)) == ESP_FAIL);
    CHECK(led.apply(Command(ModestIoT::Led::TOGGLE_LED_COMMAND_IDENTIFIER)) == ESP_OK);

    std::vector<fake::GpioSetCall> calls = fake::gpioSetCalls();
    CHECK(calls.size() == 3);
    CHECK(calls[0].level == 0);
    CHECK(calls[1].level == 1);
    CHECK(calls[1].result == ESP_FAIL);
    CHECK(calls[2].level == 1);

    fake::enqueueGpioSetLevelResult(ESP_FAIL);
    CHECK(led.shutdown() == ESP_FAIL);
    CHECK(fake::gpioResetCallCount() == 1);
    CHECK(led.initialize() == ESP_OK);
    CHECK(led.shutdown() == ESP_OK);

    CHECK(led.initialize() == ESP_OK);
    fake::enqueueGpioResetResult(ESP_FAIL);
    CHECK(led.shutdown() == ESP_FAIL);
    CHECK(led.apply(Command(ModestIoT::Led::TURN_ON_COMMAND_IDENTIFIER)) == ESP_OK);
    CHECK(led.shutdown() == ESP_OK);
}

void ledInitializationFailureAttemptsRollback() {
    fake::reset();
    ModestIoT::Led led(2);

    fake::enqueueGpioSetLevelResult(ESP_FAIL);
    CHECK(led.initialize() == ESP_FAIL);
    CHECK(fake::gpioResetCallCount() == 1);
    CHECK(led.initialize() == ESP_OK);
    CHECK(led.shutdown() == ESP_OK);

    fake::reset();
    ModestIoT::Led cleanupFailureLed(2);
    fake::enqueueGpioSetLevelResult(ESP_FAIL);
    fake::enqueueGpioResetResult(ESP_FAIL);
    CHECK(cleanupFailureLed.initialize() == ESP_FAIL);
    CHECK(cleanupFailureLed.shutdown() == ESP_OK);
    CHECK(fake::gpioResetCallCount() == 2);
}

void deviceValidatesStartAndCanRestart() {
    fake::reset();
    RecordingDevice zeroInterval(2, 0, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
    CHECK(zeroInterval.start() == ESP_ERR_INVALID_ARG);
    CHECK(zeroInterval.stop() == ESP_OK);

    RecordingDevice intervalBelowOneTick(2, 1, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
    CHECK(intervalBelowOneTick.start() == ESP_ERR_INVALID_ARG);

    RecordingDevice device(2, 10, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
    CHECK(device.start() == ESP_OK);
    CHECK(device.start() == ESP_ERR_INVALID_STATE);
    CHECK(device.stop() == ESP_OK);
    CHECK(device.stop() == ESP_OK);
    CHECK(device.start() == ESP_OK);
    CHECK(device.stop() == ESP_OK);
}

void deviceCleansUpAfterStartupFailuresAndRecovers() {
    fake::reset();
    RecordingDevice device(2, 10, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);

    fake::failNextSemaphoreCreation();
    CHECK(device.start() == ESP_ERR_NO_MEM);

    fake::setGpioConfigResult(ESP_FAIL);
    CHECK(device.start() == ESP_FAIL);
    fake::setGpioConfigResult(ESP_OK);

    fake::failNextTaskCreation();
    CHECK(device.start() == ESP_ERR_NO_MEM);
    CHECK(fake::taskCreateCallCount() == 1);
    CHECK(fake::gpioResetCallCount() == 1);

    CHECK(device.start() == ESP_OK);
    CHECK(device.stop() == ESP_OK);
}

void deviceStopWaitsForHandlerAndDispatchesPeriodicEvents() {
    fake::reset();
    RecordingDevice device(2, 10, ModestIoT::Led::TOGGLE_LED_COMMAND_IDENTIFIER);
    device.blockHandler();

    CHECK(device.start() == ESP_OK);
    CHECK(device.waitForBlockedHandler(2s));

    std::atomic<bool> stopFinished = false;
    esp_err_t stopResult = ESP_FAIL;
    std::thread stopper([&] {
        stopResult = device.stop();
        stopFinished.store(true);
    });
    std::this_thread::sleep_for(30ms);
    const bool stopWaitedForHandler = !stopFinished.load();
    device.releaseHandler();
    stopper.join();

    CHECK(stopWaitedForHandler);
    CHECK(stopResult == ESP_OK);
    CHECK(device.events() == std::vector<int>{ModestIoT::Device::PERIODIC_EVENT_IDENTIFIER});
    CHECK(fake::gpioResetCallCount() == 1);
    std::this_thread::sleep_for(30ms);
    CHECK(device.eventCount() == 1);
}

void deviceReturnsRuntimeCommandFailureAndStillCleansUp() {
    fake::reset();
    RecordingDevice device(2, 10, ModestIoT::Led::TURN_ON_COMMAND_IDENTIFIER);

    fake::enqueueGpioSetLevelResult(ESP_OK);
    fake::enqueueGpioSetLevelResult(ESP_FAIL);
    CHECK(device.start() == ESP_OK);
    CHECK(fake::waitForGpioSetCallCount(2, 2000));
    CHECK(device.waitForEventCount(1, 2s));
    std::this_thread::sleep_for(30ms);
    CHECK(device.eventCount() == 1);

    CHECK(device.stop() == ESP_FAIL);
    CHECK(fake::gpioResetCallCount() == 1);
    CHECK(device.start() == ESP_OK);
    CHECK(device.stop() == ESP_OK);
    CHECK(fake::gpioResetCallCount() == 2);
}

void deviceRejectsStopFromItsWorkerTask() {
    fake::reset();
    RecordingDevice device(2, 10, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
    device.requestStopFromHandler();

    CHECK(device.start() == ESP_OK);
    CHECK(device.waitForEventCount(1, 2s));
    CHECK(device.waitForHandlerStopResult(ESP_ERR_INVALID_STATE, 2s));
    CHECK(device.handlerStopResult() == ESP_ERR_INVALID_STATE);
    CHECK(device.stop() == ESP_OK);
}

void derivedDestructorStopsWorkerAndCleansUpGpio() {
    fake::reset();
    {
        RecordingDevice device(2, 1000, ModestIoT::Led::TURN_OFF_COMMAND_IDENTIFIER);
        CHECK(device.start() == ESP_OK);
    }
    CHECK(fake::gpioResetCallCount() == 1);
}

}

int main() {
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
            {"LED validation and GPIO failures", ledValidatesCommandsAndPropagatesGpioFailures},
            {"LED initialization rollback", ledInitializationFailureAttemptsRollback},
            {"Device start validation and restart", deviceValidatesStartAndCanRestart},
            {"Device startup failure cleanup", deviceCleansUpAfterStartupFailuresAndRecovers},
            {"Device periodic dispatch and synchronized stop", deviceStopWaitsForHandlerAndDispatchesPeriodicEvents},
            {"Device runtime command failure", deviceReturnsRuntimeCommandFailureAndStillCleansUp},
            {"Device rejects self-stop", deviceRejectsStopFromItsWorkerTask},
            {"Derived destructor cleanup", derivedDestructorStopsWorkerAndCleansUpGpio},
    };

    int failures = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "[PASS] " << test.first << '\n';
        } catch (const std::exception& exception) {
            ++failures;
            std::cerr << "[FAIL] " << test.first << ": " << exception.what() << '\n';
        }
    }

    std::cout << tests.size() - static_cast<std::size_t>(failures) << '/' << tests.size()
              << " native runtime tests passed\n";
    return failures == 0 ? 0 : 1;
}