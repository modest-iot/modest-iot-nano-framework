#ifndef HOME_SECURITY_TELEMETRY_PACKAGES_H
#define HOME_SECURITY_TELEMETRY_PACKAGES_H

/**
 * @file SecurityTelemetryPackages.h
 * @brief Declares the HomeSecurityDevice telemetry payload schemas.
 */

#include <cstring>
#include "TelemetryPackage.h"

namespace HomeSecurityTelemetry {
static constexpr const char* ALERT_TYPE_WATER_LEAK = "water_leak";
static constexpr const char* ALERT_TYPE_DOOR_OPENED = "door_opened";

static constexpr const char* JSON_KEY_ALERT_TYPE = "alertType";
static constexpr const char* JSON_KEY_ALERT_STATE = "alertState";
static constexpr const char* JSON_KEY_DOOR_OPEN = "doorOpen";
static constexpr const char* JSON_KEY_MOTION_DETECTED = "motionDetected";
static constexpr const char* JSON_KEY_WATER_LEAK = "waterLeak";
}

/**
 * @brief Routine HomeSecurityDevice state telemetry.
 */
class SecurityStatusTelemetryPackage : public TelemetryPackage {
private:
    bool doorOpen;
    bool motionDetected;
    bool waterLeak;

public:
    static constexpr const char* SCHEMA_VERSION = "1.0";

    SecurityStatusTelemetryPackage(const bool door, const bool motion, const bool leak)
        : doorOpen(door),
          motionDetected(motion),
          waterLeak(leak)
    {
        schemaVersionValue = String(SCHEMA_VERSION);
    }

    ~SecurityStatusTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(HomeSecurityTelemetry::JSON_KEY_DOOR_OPEN, doorOpen);
        writer.field(HomeSecurityTelemetry::JSON_KEY_MOTION_DETECTED, motionDetected);
        writer.field(HomeSecurityTelemetry::JSON_KEY_WATER_LEAK, waterLeak);
    }
};

/**
 * @brief High-priority HomeSecurityDevice alert telemetry.
 */
class SecurityAlertTelemetryPackage : public TelemetryPackage {
private:
    const char* alertType;
    bool alertState;

public:
    static constexpr const char* SCHEMA_VERSION = "1.0";

    SecurityAlertTelemetryPackage(const char* type, const bool state)
        : alertType(type == nullptr ? "" : type),
          alertState(state)
    {
        schemaVersionValue = String(SCHEMA_VERSION);
    }

    ~SecurityAlertTelemetryPackage() override = default;

    void write(TelemetryWriter& writer) const override {
        writer.field(HomeSecurityTelemetry::JSON_KEY_ALERT_TYPE, alertType);
        if (std::strcmp(alertType, HomeSecurityTelemetry::ALERT_TYPE_DOOR_OPENED) == 0) {
            writer.field(HomeSecurityTelemetry::JSON_KEY_DOOR_OPEN, alertState);
        } else if (std::strcmp(alertType, HomeSecurityTelemetry::ALERT_TYPE_WATER_LEAK) == 0) {
            writer.field(HomeSecurityTelemetry::JSON_KEY_WATER_LEAK, alertState);
        } else {
            writer.field(HomeSecurityTelemetry::JSON_KEY_ALERT_STATE, alertState);
        }
    }
};

#endif // HOME_SECURITY_TELEMETRY_PACKAGES_H