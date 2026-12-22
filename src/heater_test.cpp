// Heater switch bench test (profile esp32-heater-test only; not part of the box firmware).
//
// Circuit (Sefa Bahceci): GPIO25 -> 1k -> BC547 (NPN) -> 330 -> BC327 (PNP, high side)
// -> MQ-135 module 5 V. 10k pull-down on the input and 10k base pull-up on the PNP keep
// the switch OFF during reset and deep sleep.
//
// Cycle: heater OFF 30 s -> ON 180 s -> OFF 60 s -> ... and the MQ-135 value every 5 s.
// What we want to see:
//   - the module LED is on only while the heater is ON (the switch really cuts the supply),
//   - how the gas value changes during the first 90 s (planned heating time per reading).
// Safety: any character received on the serial port switches the heater OFF for good.
#include <Arduino.h>
#include "DeviceConfig.h"

namespace {
// Phase lengths in seconds; a profile can change them (esp32-heater-repeat: ON 90 s, OFF 15 min).
#ifndef HEATER_TEST_ON_S
#define HEATER_TEST_ON_S 180
#endif
#ifndef HEATER_TEST_OFF_S
#define HEATER_TEST_OFF_S 60
#endif
constexpr uint32_t kOffFirstMs = 30000U;
constexpr uint32_t kOnMs = HEATER_TEST_ON_S * 1000UL;
constexpr uint32_t kOffMs = HEATER_TEST_OFF_S * 1000UL;
constexpr uint32_t kPrintEveryMs = 5000U;

bool heaterOn = false;
bool stopped = false;
uint32_t phaseStartMs = 0;
uint32_t phaseLengthMs = kOffFirstMs;
uint32_t lastPrintMs = 0;

void setHeater(bool on) {
    heaterOn = on;
    digitalWrite(pins::kMqHeaterEnable, on ? HIGH : LOW);
    phaseStartMs = millis();
    phaseLengthMs = on ? kOnMs : kOffMs;
    Serial.printf("# HEATER %s\n", on ? "ON" : "OFF");
}

void printGas() {
    uint32_t raw = 0, mv = 0;
    for (int i = 0; i < 16; ++i) {
        raw += analogRead(pins::kMqAnalog);
        mv += analogReadMilliVolts(pins::kMqAnalog);
    }
    const uint32_t t = (millis() - phaseStartMs) / 1000U;
    Serial.printf("heater=%s t=%lus raw=%lu pin_mV=%lu\n", heaterOn ? "ON " : "OFF",
                  static_cast<unsigned long>(t), static_cast<unsigned long>(raw / 16U),
                  static_cast<unsigned long>(mv / 16U));
}
} // namespace

void setup() {
    pinMode(pins::kMqHeaterEnable, OUTPUT);
    digitalWrite(pins::kMqHeaterEnable, LOW); // OFF before anything else
    Serial.begin(115200);
    analogReadResolution(12);
    analogSetPinAttenuation(pins::kMqAnalog, ADC_11db);
    Serial.printf("# Heater switch test: OFF 30 s, then ON %lu s / OFF %lu s, ... (send any key = OFF)\n", static_cast<unsigned long>(kOnMs / 1000U), static_cast<unsigned long>(kOffMs / 1000U));
    heaterOn = false;
    phaseStartMs = millis();
    phaseLengthMs = kOffFirstMs;
    Serial.println("# HEATER OFF");
}

void loop() {
    if (!stopped && Serial.available() > 0) {
        while (Serial.available() > 0) { Serial.read(); }
        stopped = true;
        setHeater(false);
        Serial.println("# STOPPED by serial command: heater stays OFF");
    }
    if (!stopped && millis() - phaseStartMs >= phaseLengthMs) { setHeater(!heaterOn); }
    if (millis() - lastPrintMs >= kPrintEveryMs) {
        lastPrintMs = millis();
        printGas();
    }
    delay(20);
}
