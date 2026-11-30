#include "NetworkService.h"
#include "AppConfig.h"
#include <Arduino.h>
#include <WiFi.h>
#if __has_include("secrets.h")
#include "secrets.h"
#else
namespace { constexpr char kWifiSsid[] = ""; constexpr char kWifiPassword[] = ""; }
#endif

void NetworkService::begin() {
#if SMARTBOX_WIFI
    configured_ = kWifiSsid[0] != '\0';
    if (!configured_) { Serial.println("# Wi-Fi disabled: config/secrets.h has no SSID"); WiFi.mode(WIFI_OFF); return; }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false); // One bounded retry policy, owned here.
    WiFi.setSleep(true);
    server_.on("/", HTTP_GET, [this]() {
        server_.send(200, "text/plain; charset=utf-8",
                     "SmartBox v0.1 local read-only API\nGET /api/v1/status\nGET /health\n");
    });
    server_.on("/api/v1/status", HTTP_GET, [this]() {
        char payload[1024];
        if (!monitor_ || !smartbox::writeTelemetry(*monitor_, millis(), payload, sizeof(payload))) {
            server_.send(503, "application/json", "{\"error\":\"telemetry_unavailable\"}"); return;
        }
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(200, "application/json", payload);
    });
    server_.on("/health", HTTP_GET, [this]() {
        const bool healthy = monitor_ && (monitor_->status() == smartbox::Status::Monitoring ||
                                          monitor_->status() == smartbox::Status::Warning);
        server_.send(healthy ? 200 : 503, "application/json",
                     healthy ? "{\"device\":\"running\",\"data\":\"available\"}" :
                               "{\"device\":\"running\",\"data\":\"unavailable\"}");
    });
    server_.onNotFound([this]() { server_.send(404, "application/json", "{\"error\":\"not_found\"}"); });
#else
    WiFi.mode(WIFI_OFF);
#endif
}

void NetworkService::tick(const smartbox::Monitor& monitor, uint32_t now) {
#if SMARTBOX_WIFI
    monitor_ = &monitor;
    if (!configured_) { return; }
    if (WiFi.status() == WL_CONNECTED) {
        if (!serving_) {
            server_.begin(); serving_ = true;
            Serial.print("# Local API: http://"); Serial.print(WiFi.localIP()); Serial.println("/api/v1/status");
        }
        server_.handleClient();
        return;
    }
    if (serving_) { server_.stop(); serving_ = false; }
    if (!connecting_ || smartbox::due(now, lastAttemptMs_, config::kWifiRetryMs)) {
        WiFi.disconnect();
        WiFi.begin(kWifiSsid, kWifiPassword);
        lastAttemptMs_ = now;
        connecting_ = true;
    }
#else
    (void)monitor; (void)now;
#endif
}
