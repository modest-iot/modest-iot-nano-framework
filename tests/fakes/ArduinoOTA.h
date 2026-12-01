#ifndef FAKE_ARDUINO_OTA_H
#define FAKE_ARDUINO_OTA_H

#include <functional>

#ifdef UPDATE_SIGN
class UpdaterVerifyClass {
public:
    virtual ~UpdaterVerifyClass() = default;
};
#endif

class ArduinoOTAClass {
public:
    bool invokeStartCallbackDuringBegin = false;
    std::function<void()> startCallback;
#ifdef UPDATE_SIGN
    UpdaterVerifyClass* signatureVerifier = nullptr;
#endif

    void setHostname(const char*) {}
    void setPassword(const char*) {}
#ifdef UPDATE_SIGN
    ArduinoOTAClass& setSignature(UpdaterVerifyClass* verifier) {
        signatureVerifier = verifier;
        return *this;
    }
#endif

    template <typename Callback>
    void onStart(Callback callback) { startCallback = callback; }

    template <typename Callback>
    void onEnd(Callback) {}

    template <typename Callback>
    void onProgress(Callback) {}

    template <typename Callback>
    void onError(Callback) {}

    void begin() {
        if (invokeStartCallbackDuringBegin && startCallback) {
            startCallback();
        }
    }
    void handle() {}
};

inline ArduinoOTAClass ArduinoOTA;

#endif // FAKE_ARDUINO_OTA_H
