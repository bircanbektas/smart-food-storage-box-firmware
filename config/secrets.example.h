#pragma once
// Copy this file to config/secrets.h and fill it in locally.
// secrets.h is in .gitignore: NEVER commit real passwords and never post them in a group chat.
#include <cstdint>

// Wi-Fi the box joins (2.4 GHz WPA2-Personal, e.g. a phone hotspot; eduroam does not work).
inline constexpr char kWifiSsid[] = "";
inline constexpr char kWifiPassword[] = "";

// MQTT broker (from the backend team: Umut / Mert).
inline constexpr char kMqttHost[] = "";        // e.g. "xxxx.s1.eu.hivemq.cloud" or a PC's IP "192.168.1.20"
inline constexpr uint16_t kMqttPort = 8883;    // 8883 = TLS; 1883 = local test broker without TLS
inline constexpr char kMqttUser[] = "";        // empty = no username
inline constexpr char kMqttPassword[] = "";

// CA certificate of the broker in PEM format (the text from -----BEGIN CERTIFICATE----- to
// -----END CERTIFICATE-----). Empty = NO TLS: only for a local test broker on port 1883.
inline constexpr char kMqttCaCert[] = "";
