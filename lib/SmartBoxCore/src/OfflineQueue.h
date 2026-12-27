#pragma once
// Offline queue: readings that could not be sent (no Wi-Fi, phone hotspot out of range,
// broker not reachable) are kept and sent at the next successful connection.
//
// On the ESP32 the queue lives in RTC memory (RTC_DATA_ATTR), which keeps its content
// during deep sleep. A reset or power loss empties it.
//
//   reading taken -> send fails -> push() into the queue -> deep sleep
//   next wake-up  -> connected  -> send the stored readings, oldest first,
//                                 then the new one
//
// Each stored message keeps its JSON. Only "sample_age_ms" is rewritten at send time
// (withAge), so it says how old the reading really is. The backend can then work out
// when it was measured: measured_at = received_at - sample_age_ms.
//
// Plain data (no constructor), so it can sit in RTC memory and starts as all zeros.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace smartbox {
inline constexpr size_t kQueueSlots = 6;        // 6 readings: 3 h with the 30 min cycle
inline constexpr size_t kQueuedJsonMax = 600;  // one MQTT message is about 520 characters

struct QueuedReading {
    int64_t capturedUs;          // RTC clock (us since power-on) when the reading was taken
    char json[kQueuedJsonMax];   // the MQTT message as it was built
};

struct OfflineQueue {
    uint8_t first;     // slot of the oldest stored reading
    uint8_t count;     // how many readings are stored
    uint32_t dropped;  // readings lost because the queue was full (oldest ones)
    QueuedReading slots[kQueueSlots];
};

// Stores a reading. If the queue is full, the OLDEST reading is dropped, because the
// newest data matters most. Returns false only if the message is too long to store.
inline bool queuePush(OfflineQueue& q, const char* json, int64_t capturedUs) {
    const size_t length = std::strlen(json);
    if (length >= kQueuedJsonMax) { return false; }
    if (q.count == kQueueSlots) {           // full: forget the oldest
        q.first = static_cast<uint8_t>((q.first + 1U) % kQueueSlots);
        --q.count;
        ++q.dropped;
    }
    QueuedReading& slot = q.slots[(q.first + q.count) % kQueueSlots];
    slot.capturedUs = capturedUs;
    std::memcpy(slot.json, json, length + 1U);
    ++q.count;
    return true;
}

inline bool queueEmpty(const OfflineQueue& q) { return q.count == 0U; }

// The oldest stored reading (only valid while the queue is not empty).
inline const QueuedReading& queueOldest(const OfflineQueue& q) { return q.slots[q.first]; }

// Removes the oldest reading after the broker confirmed it (PUBACK).
inline void queuePop(OfflineQueue& q) {
    if (q.count == 0U) { return; }
    q.first = static_cast<uint8_t>((q.first + 1U) % kQueueSlots);
    --q.count;
}

// Copies json to out and replaces the value of "sample_age_ms" with ageMs.
// Returns false if the field is missing or out is too small.
inline bool withAge(const char* json, uint32_t ageMs, char* out, size_t capacity) {
    static constexpr char kKey[] = "\"sample_age_ms\":";
    const char* key = std::strstr(json, kKey);
    if (key == nullptr) { return false; }
    const char* value = key + (sizeof(kKey) - 1U);
    const char* rest = value;
    while (*rest != '\0' && *rest != ',' && *rest != '}') { ++rest; } // old number or null
    const int n = std::snprintf(out, capacity, "%.*s%lu%s", static_cast<int>(value - json), json,
                                static_cast<unsigned long>(ageMs), rest);
    if (n < 0 || static_cast<size_t>(n) >= capacity) {
        if (capacity > 0U) { out[0] = '\0'; }
        return false;
    }
    return true;
}
} // namespace smartbox
