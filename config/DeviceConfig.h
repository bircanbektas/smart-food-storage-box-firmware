#pragma once
#include <cstdint>

#ifndef SMARTBOX_SIMULATION
#define SMARTBOX_SIMULATION 1
#endif
#ifndef SMARTBOX_OLED
#define SMARTBOX_OLED 0
#endif
#ifndef SMARTBOX_WIFI
#define SMARTBOX_WIFI 0
#endif
#ifndef SMARTBOX_MQ135
#define SMARTBOX_MQ135 0
#endif
#ifndef SMARTBOX_MQ_WIRING_CONFIRMED
#define SMARTBOX_MQ_WIRING_CONFIRMED 0
#endif
#ifndef SMARTBOX_BATTERY_ADC
#define SMARTBOX_BATTERY_ADC 0
#endif
#ifndef SMARTBOX_LIGHT_SLEEP
#define SMARTBOX_LIGHT_SLEEP 0
#endif

#if SMARTBOX_MQ135 && !SMARTBOX_MQ_WIRING_CONFIRMED
#error "Confirm MQ135 AO divider, 5V heater supply and dedicated load switch first"
#endif
#if SMARTBOX_LIGHT_SLEEP && (SMARTBOX_WIFI || SMARTBOX_MQ135)
#error "v0.1 light-sleep profile requires Wi-Fi and MQ135 to be disabled"
#endif

namespace pins {
inline constexpr int kSda = 21;
inline constexpr int kScl = 22;
// No push button: removed in the Week 4 team meeting (24.11.2026).
inline constexpr int kMqAnalog = 34; // ADC1; input-only, external divider (values set by circuit schematic)
inline constexpr int kBatteryAnalog = 35; // ADC1; input-only (optional battery measurement)
inline constexpr int kMqHeaterEnable = 25; // active-HIGH external heater switch (pin from the Week 4 pin assignment)
} // namespace pins

namespace device {
inline constexpr uint8_t kOledAddress = 0x3C;
inline constexpr uint8_t kAhtAddress = 0x38;
inline constexpr uint8_t kBmpPrimaryAddress = 0x76;
inline constexpr uint8_t kBmpAlternateAddress = 0x77;
inline constexpr uint32_t kI2cClockHz = 100000U;
inline constexpr uint16_t kI2cTimeoutMs = 50U;
// Heater time before each gas reading (power budget: 90 s every 60 min).
// A new MQ-135 needs a one-time 24-48 h burn-in BEFORE use (done on the bench,
// not in this firmware). Whether 90 s is enough for a stable reading must be
// checked in the testing phase.
inline constexpr uint32_t kMqHeatBeforeReadMs = 90UL * 1000UL;
inline constexpr unsigned kAdcSamples = 16;
// VBAT -> 220k -> ADC35 -> 100k -> GND. Verify actual resistor values.
inline constexpr float kBatteryDividerRatio = 3.2F;
} // namespace device
