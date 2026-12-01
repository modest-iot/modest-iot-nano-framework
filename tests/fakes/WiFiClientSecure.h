#ifndef FAKE_WIFI_CLIENT_SECURE_H
#define FAKE_WIFI_CLIENT_SECURE_H

#include "WiFi.h"

class NetworkClientSecure : public NetworkClient {
public:
    inline static const char* lastCaCertificate = nullptr;
    inline static bool insecureModeEnabled = false;

    static void resetMockState() {
        lastCaCertificate = nullptr;
        insecureModeEnabled = false;
    }

    void setCACert(const char* caCertificate) {
        lastCaCertificate = caCertificate;
        insecureModeEnabled = false;
    }

    void setInsecure() {
        lastCaCertificate = nullptr;
        insecureModeEnabled = true;
    }
};

using WiFiClientSecure = NetworkClientSecure;

#endif // FAKE_WIFI_CLIENT_SECURE_H
