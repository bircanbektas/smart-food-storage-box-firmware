// SmartBox v0.2 - main program (ESP32-WROOM-32)
//
// Normal profiles (esp32-sim, esp32-hardware): ONE measurement cycle per wake-up,
// then deep sleep (team decision, Week 3-4 reports):
//
//   wake up -> read sensors (gas on every 2nd wake) -> evaluate
//           -> show on the OLED (~10 s, on button press) -> send (MQTT) -> deep sleep (30 min)
//
// In deep sleep the ESP32 is almost off and its normal RAM is erased. When the
// timer wakes it up, the program starts again from setup(). loop() is never
// reached in these profiles.
//
// esp32-wifi-demo profile: stays awake and serves the local read-only HTTP API
// with simulated data (from v0.1). Only for demonstrations - not battery friendly.

#include <Arduino.h>
#include <Wire.h>
#include <esp_sleep.h>
#include <driver/rtc_io.h>
#include <sys/time.h>
#include <SmartBoxCore.h>
#include "AppConfig.h"
#include "DeviceConfig.h"
#include "SensorService.h"
#include "DisplayService.h"
#include "NetworkService.h"
#include "MqttService.h"

namespace {
SensorService sensors;
DisplayService screen;
#if SMARTBOX_WIFI
NetworkService network; // local HTTP API, only in the Wi-Fi demo profile
#endif
smartbox::Monitor monitor{config::kLimits};

// I2C bus recovery: if a sensor was left in the middle of a byte (for example
// after a reset), it can hold the data line and block the bus. Nine clock
// pulses and a STOP condition free it. Then a short "warm-up" transfer to each
// known address, because the first transfer after Wire.begin() sometimes fails
// (bench test 01.12.2026).
void startI2c() {
    pinMode(pins::kSda, INPUT_PULLUP);
    pinMode(pins::kScl, OUTPUT_OPEN_DRAIN);
    digitalWrite(pins::kScl, HIGH);
    delayMicroseconds(10);
    for (int i = 0; i < 9; ++i) {
        digitalWrite(pins::kScl, LOW);  delayMicroseconds(10);
        digitalWrite(pins::kScl, HIGH); delayMicroseconds(10);
    }
    pinMode(pins::kSda, OUTPUT_OPEN_DRAIN); // STOP: data line low -> high while clock is high
    digitalWrite(pins::kSda, LOW);  delayMicroseconds(10);
    digitalWrite(pins::kSda, HIGH); delayMicroseconds(10);
    pinMode(pins::kSda, INPUT);
    pinMode(pins::kScl, INPUT);
    Wire.begin(pins::kSda, pins::kScl, device::kI2cClockHz);
    Wire.setTimeOut(device::kI2cTimeoutMs);
    for (uint8_t address : {device::kAhtAddress, device::kBmpAlternateAddress, device::kBmpPrimaryAddress, device::kOledAddress}) {
        Wire.beginTransmission(address);
        Wire.endTransmission(); // result ignored: this transfer only "wakes up" the bus
    }
}

#if SMARTBOX_WIFI
// Wi-Fi demo: prints the current reading as one JSON line on the USB serial port.
void printTelemetry(uint32_t now) {
    char payload[1024];
    if (smartbox::writeTelemetry(monitor, now, payload, sizeof(payload))) { Serial.println(payload); }
    else { Serial.println("# Telemetry serialization failed"); }
}
#else
MqttService mqtt;
int64_t nowUs(); // RTC clock, defined below

// Readings that could not be sent (no Wi-Fi / broker) wait here for the next wake-up.
// RTC memory: kept during deep sleep, emptied by a reset or power loss.
RTC_DATA_ATTR smartbox::OfflineQueue offlineQueue;

// Builds the message in the backend format v0.2 (with device_id and trigger), prints it
// on the USB serial port and, with SMARTBOX_MQTT = 1, sends it to the broker together
// with any stored readings. The serial line is exactly the MQTT payload.
void sendTelemetry(const char* trigger) {
    char id[32];
    MqttService::deviceId(id, sizeof(id));
    char payload[1024];
    if (!smartbox::writeTelemetry(monitor, millis(), smartbox::MessageInfo{id, trigger}, payload, sizeof(payload))) {
        Serial.println("# Telemetry serialization failed");
        return;
    }
    Serial.println(payload);
    if (SMARTBOX_MQTT) {
        // When the reading was taken, on the RTC clock (the gas heating can take ~90 s
        // between reading the sensors and sending).
        const int64_t now = nowUs();
        const int64_t capturedUs = now - static_cast<int64_t>(smartbox::elapsed(millis(), monitor.sample().capturedAtMs)) * 1000LL;
        mqtt.sendWithQueue(id, payload, capturedUs, offlineQueue, now);
    }
}
#endif

#if !SMARTBOX_WIFI
// RTC_DATA_ATTR stores the variable in RTC memory. Normal RAM is erased during
// deep sleep, RTC memory is kept, so this counter survives between wake-ups.
RTC_DATA_ATTR uint32_t wakeCount = 0;
// The alarm counters ("2 readings in a row") must also survive deep sleep.
RTC_DATA_ATTR smartbox::MonitorMemory savedAlarms;
// When the next regular (timer) wake-up is due. The system clock keeps running
// during deep sleep, so after a button wake-up we can sleep only the rest of
// the 30 min and the regular schedule is not changed.
RTC_DATA_ATTR int64_t nextScheduledUs = 0;

int64_t nowUs() {
    timeval tv{};
    gettimeofday(&tv, nullptr);
    return static_cast<int64_t>(tv.tv_sec) * 1000000LL + tv.tv_usec;
}

bool wokenByButton() {
    return SMARTBOX_BUTTON && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
}

// Keeps the OLED on for kScreenOnMs, then DisplayService turns it off.
void showOnScreen() {
    if (!screen.ready()) { return; } // no OLED connected (or simulation profile)
    const uint32_t start = millis();
    screen.wake(start);
    while (!smartbox::due(millis(), start, config::kScreenOnMs)) {
        screen.tick(monitor, millis());
        delay(100);
    }
    screen.tick(monitor, millis()); // time is over -> display off
}

// A button press: measure now and show the values, but do NOT count this extra
// reading for the "2 readings in a row" rule and do NOT heat the gas sensor.
void runButtonCheck() {
    Serial.println("# Button pressed: reading now (not counted for warnings)");
    sensors.begin(millis());
    screen.begin(millis());
    delay(100);
    smartbox::Sample sample = sensors.read(millis(), wakeCount);
    if (SMARTBOX_SIMULATION || SMARTBOX_MQ135) {
        sample.gasState = smartbox::GasState::Skipped;
        sample.gasValid = false;
    }
    monitor.restore(savedAlarms);   // current warnings are shown ...
    monitor.ingest(sample);
    monitor.tick(sample.capturedAtMs);
    // ... but savedAlarms is NOT updated: the regular schedule decides the warnings.
    showOnScreen();
    sendTelemetry("button");
}

void runOneCycle() {
    ++wakeCount;
    Serial.printf("# Wake-up #%lu\n", static_cast<unsigned long>(wakeCount));

    // 1) Prepare the sensors and the display (I2C bus was started in setup()).
    sensors.begin(millis());
    screen.begin(millis());
    delay(100); // give the sensors time for their first measurement after power-up

    // 2) Read temperature, humidity and pressure.
    smartbox::Sample sample = sensors.read(millis(), wakeCount);

    // 3) Gas sensor only on every Nth wake-up (N = 2 -> every 60 min).
    //    Wake-ups 1, 3, 5, ... read the gas sensor (heater on for ~90 s).
    const bool gasDue = ((wakeCount - 1U) % config::kGasEveryNthWake) == 0U;
    if (gasDue) {
        // nowUs() counts from power-on and keeps running in deep sleep.
        const bool warmingUp = nowUs() < static_cast<int64_t>(config::kGasWarmupMinutes) * 60LL * 1000000LL;
        sensors.readGas(sample, warmingUp);
    } else if (SMARTBOX_SIMULATION || SMARTBOX_MQ135) {
        sample.gasState = smartbox::GasState::Skipped;   // gas sensor exists, just not this time
        sample.gasValid = false;
    }                                                    // MQ-135 disabled: state stays "disabled"

    // 4) Evaluate the reading at the time it was taken (status and alarms).
    //    restore() brings back the counters of the previous wake-ups,
    //    memory() saves the updated counters for the next wake-up.
    monitor.restore(savedAlarms);
    monitor.ingest(sample);
    monitor.tick(sample.capturedAtMs);
    savedAlarms = monitor.memory();

    // 5) Show the values on the OLED for ~10 s. With a button the display is shown
    //    only when the user presses it (saves battery); without one, every time.
    if (!SMARTBOX_BUTTON) { showOnScreen(); }

    // 6) Send: one JSON line on the USB serial port and, with SMARTBOX_MQTT = 1,
    //    the same JSON to the broker (QoS 1, wait for PUBACK, then Wi-Fi off).
    sendTelemetry("timer");
}

void goToDeepSleep(bool afterButton) {
    // The heater must be off while sleeping. A pull-down resistor on the
    // switch input is still needed: pins float during deep sleep and reset.
    digitalWrite(pins::kMqHeaterEnable, LOW);

    // Regular wake-up: next one in kSleepSeconds. After a button press: only the
    // rest of the current period, so the 30 min schedule stays the same.
    int64_t sleepUs = static_cast<int64_t>(config::kSleepSeconds) * 1000000LL;
    if (afterButton) {
        sleepUs = nextScheduledUs - nowUs();
        if (sleepUs < 1000000LL) { sleepUs = 1000000LL; } // at least 1 s
    } else {
        nextScheduledUs = nowUs() + sleepUs;
    }

#if SMARTBOX_BUTTON
    // Wait until the button is released (max. 3 s), otherwise we wake up at once.
    pinMode(pins::kButton, INPUT_PULLUP);
    const uint32_t start = millis();
    while (digitalRead(pins::kButton) == LOW && millis() - start < 3000U) { delay(10); }
    // Wake up when GPIO33 goes LOW (button pressed). The RTC pull-up keeps the
    // pin HIGH during deep sleep.
    const gpio_num_t button = static_cast<gpio_num_t>(pins::kButton);
    rtc_gpio_pullup_en(button);
    rtc_gpio_pulldown_dis(button);
    esp_sleep_enable_ext0_wakeup(button, 0);
#endif

    Serial.printf("# Deep sleep for %lu s\n", static_cast<unsigned long>(sleepUs / 1000000LL));
    Serial.flush(); // finish sending the text before the chip sleeps
    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(sleepUs));
    esp_deep_sleep_start(); // never returns; the next wake-up starts at setup()
}
#else
// ---- Wi-Fi demo profile: continuous loop from v0.1 ----
uint32_t lastSampleMs = 0;
uint32_t lastLogMs = 0;
uint32_t sequence = 0;
smartbox::Status previousStatus = smartbox::Status::WaitingForData;
#endif
} // namespace

void setup() {
    Serial.begin(115200);
    Serial.printf("# SmartBox %s - storage conditions prototype\n", smartbox::kFirmwareVersion);
    startI2c();
#if SMARTBOX_WIFI
    sensors.begin(millis());
    screen.begin(millis());
    network.begin();
    lastSampleMs = millis() - config::kSamplePeriodMs; // first reading immediately
    lastLogMs = millis() - config::kLogPeriodMs;
#else
    const bool button = wokenByButton();
    if (button) { runButtonCheck(); } else { runOneCycle(); }
    goToDeepSleep(button);
#endif
}

void loop() {
#if SMARTBOX_WIFI
    uint32_t now = millis();
    if (smartbox::due(now, lastSampleMs, config::kSamplePeriodMs)) {
        lastSampleMs = now;
        monitor.ingest(sensors.read(now, ++sequence));
    }
    now = millis();
    monitor.tick(now);
    const bool changed = monitor.status() != previousStatus;
    if (changed) { previousStatus = monitor.status(); screen.wake(now); }
    if (changed || smartbox::due(now, lastLogMs, config::kLogPeriodMs)) {
        printTelemetry(now);
        lastLogMs = now;
    }
    screen.tick(monitor, now);
    network.tick(monitor, now);
    delay(1);
#endif
}
