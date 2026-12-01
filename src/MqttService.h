#pragma once
#include <cstddef>

// Sends ONE telemetry message per wake-up to the backend (MQTT, backend format v0.2):
//
//   Wi-Fi on -> connect to the broker -> publish with QoS 1 -> wait for PUBACK
//   -> disconnect -> Wi-Fi off
//
// QoS 1 = the broker answers with PUBACK ("I have stored it"). Only after that do we
// know the message arrived, so the box waits for it before going back to deep sleep.
// Every step has a time limit: without network the box gives up and sleeps (battery).
class MqttService {
public:
    // Box ID from the ESP32's Wi-Fi MAC address, e.g. "p11-box-24A1609C2B3C".
    // The MAC never changes, so the ID stays the same after every reset / power loss.
    static void deviceId(char* out, size_t capacity);

    // Returns true only if the broker acknowledged the message (PUBACK received).
    bool sendOnce(const char* deviceId, const char* payload);
};
