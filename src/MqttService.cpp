#include "MqttService.h"
#include "AppConfig.h"
#include <Arduino.h>
#include <cstdio>
#include <cstring>

#if __has_include("secrets.h")
#include "secrets.h"
#else
// No config/secrets.h yet: the box measures normally but does not send (prints a note).
namespace {
constexpr char kWifiSsid[] = "";
constexpr char kWifiPassword[] = "";
constexpr char kMqttHost[] = "";
constexpr uint16_t kMqttPort = 8883;
constexpr char kMqttUser[] = "";
constexpr char kMqttPassword[] = "";
constexpr char kMqttCaCert[] = "";
} // namespace
#endif

#if SMARTBOX_MQTT
#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <MQTT.h>
#include <esp_mac.h>
#endif

void MqttService::deviceId(char* out, size_t capacity) {
#if SMARTBOX_MQTT
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA); // same MAC the router sees
    std::snprintf(out, capacity, "p11-box-%02X%02X%02X%02X%02X%02X",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
#else
    std::snprintf(out, capacity, "p11-box-offline");
#endif
}

#if SMARTBOX_MQTT
namespace {
void wifiOff() {
    WiFi.disconnect(true); // true = also switch the radio off
    WiFi.mode(WIFI_OFF);
}

// Step 1: join the Wi-Fi network (max. kWifiConnectTimeoutMs).
bool connectWifi() {
    const uint32_t start = millis();
    WiFi.mode(WIFI_STA);
    WiFi.begin(kWifiSsid, kWifiPassword);
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > config::kWifiConnectTimeoutMs) {
            Serial.printf("# Wi-Fi: no connection to \"%s\" after %lu s\n", kWifiSsid,
                          static_cast<unsigned long>(config::kWifiConnectTimeoutMs / 1000U));
            return false;
        }
        delay(100);
    }
    Serial.printf("# Wi-Fi: connected, IP %s (%lu ms)\n", WiFi.localIP().toString().c_str(),
                  static_cast<unsigned long>(millis() - start));
    return true;
}
} // namespace
#endif

bool MqttService::sendOnce(const char* id, const char* payload) {
#if SMARTBOX_MQTT
    if (kWifiSsid[0] == '\0' || kMqttHost[0] == '\0') {
        Serial.println("# MQTT: not configured (copy config/secrets.example.h to config/secrets.h)");
        return false;
    }
    if (!connectWifi()) { wifiOff(); return false; }

    // Step 2: network connection to the broker. With a CA certificate the connection is
    // encrypted (TLS, port 8883) and the box checks that it talks to the real broker.
    // Without one: plain TCP, only for a local test broker (port 1883).
    WiFiClient plain;
    WiFiClientSecure secure;
    const bool tls = kMqttCaCert[0] != '\0';
    Client* net = &plain;
    if (tls) {
        secure.setCACert(kMqttCaCert);
        secure.setHandshakeTimeout(10); // seconds
        net = &secure;
    }

    // Step 3: MQTT session. Clean session (nothing stored between wake-ups);
    // keep-alive 10 s is enough because the box stays connected only a few seconds.
    MQTTClient mqtt(1024); // buffer must hold the whole JSON (~500 bytes)
    mqtt.begin(kMqttHost, kMqttPort, *net);
    mqtt.setOptions(10, true, static_cast<int>(config::kMqttTimeoutMs));
    const char* user = kMqttUser[0] != '\0' ? kMqttUser : nullptr;
    const char* pass = kMqttPassword[0] != '\0' ? kMqttPassword : nullptr;
    Serial.printf("# MQTT: connecting to %s:%u (%s) as %s\n", kMqttHost, static_cast<unsigned>(kMqttPort),
                  tls ? "TLS" : "no TLS, local test only", id);
    if (!mqtt.connect(id, user, pass)) {
        // lastError: network/timeout problem; returnCode: broker refused (e.g. 5 = wrong password)
        Serial.printf("# MQTT: connect failed (error %d, broker code %d)\n",
                      static_cast<int>(mqtt.lastError()), static_cast<int>(mqtt.returnCode()));
        wifiOff();
        return false;
    }

    // Step 4: publish on p11/box/{device_id}/telemetry with QoS 1, not retained.
    // publish() returns true only after the broker's PUBACK has arrived.
    char topic[96];
    std::snprintf(topic, sizeof(topic), "p11/box/%s/telemetry", id);
    const bool acknowledged = mqtt.publish(topic, payload, static_cast<int>(std::strlen(payload)), false, 1);
    if (acknowledged) { Serial.printf("# MQTT: published to %s, PUBACK received\n", topic); }
    else { Serial.printf("# MQTT: publish to %s failed, no PUBACK (error %d)\n", topic, static_cast<int>(mqtt.lastError())); }

    // Step 5: close everything before deep sleep.
    mqtt.disconnect(); // normal disconnect: the broker does not send a "last will"
    wifiOff();
    return acknowledged;
#else
    (void)id;
    (void)payload;
    return false;
#endif
}
