#ifndef BLE_VITALS_TELEMETRY_SNAPSHOT_CADENCE_H
#define BLE_VITALS_TELEMETRY_SNAPSHOT_CADENCE_H

#include <cstdint>

/**
 * @brief Limits how often a fast sensor event can enqueue a telemetry snapshot.
 */
class TelemetrySnapshotCadence {
private:
    const uint32_t intervalInMilliseconds;
    uint32_t lastQueuedAtMilliseconds = 0;
    bool hasQueuedSnapshot = false;

public:
    explicit constexpr TelemetrySnapshotCadence(const uint32_t intervalInMilliseconds)
        : intervalInMilliseconds(intervalInMilliseconds) {}

    [[nodiscard]] bool isDue(const uint32_t nowInMilliseconds) const {
        return !hasQueuedSnapshot ||
               static_cast<uint32_t>(nowInMilliseconds - lastQueuedAtMilliseconds) >=
                   intervalInMilliseconds;
    }

    void recordQueuedAt(const uint32_t nowInMilliseconds) {
        lastQueuedAtMilliseconds = nowInMilliseconds;
        hasQueuedSnapshot = true;
    }
};

#endif // BLE_VITALS_TELEMETRY_SNAPSHOT_CADENCE_H