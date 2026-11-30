#include <Arduino.h>
#include <Wire.h>
#include <esp_sleep.h>
#include <SmartBoxCore.h>
#include "AppConfig.h"
#include "DeviceConfig.h"
#include "SensorService.h"
#include "DisplayService.h"
#include "NetworkService.h"

namespace {
SensorService sensors;
DisplayService screen;
NetworkService network;
smartbox::Monitor monitor{config::kLimits};
smartbox::DebouncedButton button{config::kButtonDebounceMs};
uint32_t lastSampleMs = 0;
uint32_t lastLogMs = 0;
uint32_t sequence = 0;
smartbox::Status previousStatus = smartbox::Status::WaitingForData;

void logTelemetry(uint32_t now) {
    char payload[1024];
    if (smartbox::writeTelemetry(monitor, now, payload, sizeof(payload))) { Serial.println(payload); }
    else { Serial.println("# Telemetry serialization failed"); }
}
} // namespace

void setup() {
    Serial.begin(115200);
    Serial.println("# SmartBox 0.1.0 - storage conditions prototype");
    pinMode(pins::kButton, INPUT_PULLUP);
    Wire.begin(pins::kSda, pins::kScl, device::kI2cClockHz);
    Wire.setTimeOut(device::kI2cTimeoutMs);
    sensors.begin(millis());
    screen.begin(millis());
    network.begin();
    // First read is immediate; an absent sensor produces a fault, not fake data.
    lastSampleMs = millis() - config::kSamplePeriodMs;
    lastLogMs = millis() - config::kLogPeriodMs;
}

void loop() {
    uint32_t now = millis();
    if (button.update(digitalRead(pins::kButton) == LOW, now)) { screen.wake(now); }
    if (smartbox::due(now, lastSampleMs, config::kSamplePeriodMs)) {
        lastSampleMs = now;
        const auto sample = sensors.read(now, ++sequence);
        monitor.ingest(sample);
    }
    // Refresh time after I2C calls so stale-data checks include acquisition time.
    now = millis();
    monitor.tick(now);
    const bool changed = monitor.status() != previousStatus;
    if (changed) { previousStatus = monitor.status(); screen.wake(now); }
    if (changed || smartbox::due(now, lastLogMs, config::kLogPeriodMs)) {
        logTelemetry(now); lastLogMs = now;
    }
    screen.tick(monitor, now);
    network.tick(monitor, now);
#if SMARTBOX_LIGHT_SLEEP
    // Light sleep retains Monitor state and qualification timers in RAM.
    // ESP-IDF advances esp_timer (and Arduino millis) by elapsed sleep time.
    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(config::kIdleSleepMs) * 1000ULL);
    esp_light_sleep_start();
#else
    delay(1); // Yield to the SDK; no unbounded connection or sensor wait loops.
#endif
}
