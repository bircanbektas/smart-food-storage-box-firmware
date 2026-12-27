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

#if SMARTBOX_MQTT
namespace {
// One broker session: Wi-Fi on -> TLS -> MQTT connect ... publish ... -> disconnect -> Wi-Fi off.
class BrokerSession {
public:
    // Steps 1-3. Returns false (Wi-Fi already off again) if any step fails.
    bool open(const char* id) {
        if (kWifiSsid[0] == '\0' || kMqttHost[0] == '\0') {
            Serial.println("# MQTT: not configured (copy config/secrets.example.h to config/secrets.h)");
            return false;
        }
        if (!connectWifi()) { wifiOff(); return false; }

        // Step 2: network connection to the broker. With a CA certificate the connection is
        // encrypted (TLS, port 8883) and the box checks that it talks to the real broker.
        // Without one: plain TCP, only for a local test broker (port 1883).
        const bool tls = kMqttCaCert[0] != '\0';
        Client* net = &plain_;
        if (tls) {
            secure_.setCACert(kMqttCaCert);
            secure_.setHandshakeTimeout(10); // seconds
            net = &secure_;
        }

        // Step 3: MQTT session. Clean session (nothing stored between wake-ups);
        // keep-alive 10 s is enough because the box stays connected only a few seconds.
        mqtt_.begin(kMqttHost, kMqttPort, *net);
        mqtt_.setOptions(10, true, static_cast<int>(config::kMqttTimeoutMs));
        const char* user = kMqttUser[0] != '\0' ? kMqttUser : nullptr;
        const char* pass = kMqttPassword[0] != '\0' ? kMqttPassword : nullptr;
        Serial.printf("# MQTT: connecting to %s:%u (%s) as %s\n", kMqttHost, static_cast<unsigned>(kMqttPort),
                      tls ? "TLS" : "no TLS, local test only", id);
        if (!mqtt_.connect(id, user, pass)) {
            // lastError: network/timeout problem; returnCode: broker refused (e.g. 5 = wrong password)
            Serial.printf("# MQTT: connect failed (error %d, broker code %d)\n",
                          static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()));
            wifiOff();
            return false;
        }
        std::snprintf(topic_, sizeof(topic_), "p11/box/%s/telemetry", id);
        open_ = true;
        return true;
    }

    // Step 4: publish on p11/box/{device_id}/telemetry with QoS 1, not retained.
    // publish() returns true only after the broker's PUBACK has arrived.
    bool publish(const char* payload) {
        if (!open_) { return false; }
        const bool acknowledged = mqtt_.publish(topic_, payload, static_cast<int>(std::strlen(payload)), false, 1);
        if (acknowledged) { Serial.printf("# MQTT: published to %s, PUBACK received\n", topic_); }
        else { Serial.printf("# MQTT: publish to %s failed, no PUBACK (error %d)\n", topic_, static_cast<int>(mqtt_.lastError())); }
        return acknowledged;
    }

    // Step 5: close everything before deep sleep.
    void close() {
        if (!open_) { return; }
        mqtt_.disconnect(); // normal disconnect: the broker does not send a "last will"
        wifiOff();
        open_ = false;
    }

private:
    WiFiClient plain_;
    WiFiClientSecure secure_;
    MQTTClient mqtt_{1024}; // buffer must hold the whole JSON (~520 bytes)
    char topic_[96] = {};
    bool open_ = false;
};
} // namespace
#endif

bool MqttService::sendOnce(const char* id, const char* payload) {
#if SMARTBOX_MQTT
    BrokerSession session;
    if (!session.open(id)) { return false; }
    const bool acknowledged = session.publish(payload);
    session.close();
    return acknowledged;
#else
    (void)id;
    (void)payload;
    return false;
#endif
}

bool MqttService::sendWithQueue(const char* id, const char* payload, int64_t capturedUs,
                                smartbox::OfflineQueue& queue, int64_t nowUs) {
#if SMARTBOX_MQTT
    BrokerSession session;
    if (!session.open(id)) {
        // No connection: keep the new reading for the next wake-up.
        if (smartbox::queuePush(queue, payload, capturedUs)) {
            Serial.printf("# Queue: reading stored, %u waiting (%lu dropped so far)\n",
                          static_cast<unsigned>(queue.count), static_cast<unsigned long>(queue.dropped));
        }
        return false;
    }

    // 1) Stored readings, oldest first. Each gets its real age, so the backend can place
    //    it at the time it was measured. Stop at the first failure and keep the rest.
    unsigned sent = 0;
    bool linkOk = true;
    while (!smartbox::queueEmpty(queue)) {
        const smartbox::QueuedReading& oldest = smartbox::queueOldest(queue);
        const int64_t ageUs = nowUs - oldest.capturedUs;
        const uint32_t ageMs = ageUs > 0 ? static_cast<uint32_t>(ageUs / 1000LL) : 0U;
        char aged[smartbox::kQueuedJsonMax + 16];
        if (!smartbox::withAge(oldest.json, ageMs, aged, sizeof(aged))) {
            smartbox::queuePop(queue); // damaged entry: drop it instead of blocking the queue
            continue;
        }
        if (!session.publish(aged)) { linkOk = false; break; }
        smartbox::queuePop(queue);
        ++sent;
    }
    if (sent > 0U) { Serial.printf("# Queue: %u stored reading(s) sent, %u still waiting\n", sent, static_cast<unsigned>(queue.count)); }

    // 2) The new reading last, so the app's "latest value" is the newest one.
    const bool acknowledged = linkOk && session.publish(payload);
    session.close();
    if (!acknowledged && smartbox::queuePush(queue, payload, capturedUs)) {
        Serial.printf("# Queue: reading stored, %u waiting\n", static_cast<unsigned>(queue.count));
    }
    return acknowledged;
#else
    (void)id; (void)payload; (void)capturedUs; (void)queue; (void)nowUs;
    return false;
#endif
}
