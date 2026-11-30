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
inline constexpr int kButton = 33; // normally-open contact to GND
inline constexpr int kMqAnalog = 34; // ADC1; input-only, external 1:2 divider
inline constexpr int kBatteryAnalog = 35; // ADC1; input-only
inline constexpr int kMqHeaterEnable = 27; // active-HIGH EXTERNAL load switch
} // namespace pins

namespace device {
inline constexpr uint8_t kOledAddress = 0x3C;
inline constexpr uint8_t kAhtAddress = 0x38;
inline constexpr uint8_t kBmpPrimaryAddress = 0x76;
inline constexpr uint8_t kBmpAlternateAddress = 0x77;
inline constexpr uint32_t kI2cClockHz = 100000U;
inline constexpr uint16_t kI2cTimeoutMs = 50U;
// Conservative startup qualification on EVERY boot. No heater duty-cycling.
// Shorten only after a documented stability experiment for the actual sensor.
inline constexpr uint32_t kMqWarmupMs = 48UL * 60UL * 60UL * 1000UL;
inline constexpr unsigned kAdcSamples = 16;
// VBAT -> 220k -> ADC35 -> 100k -> GND. Verify actual resistor values.
inline constexpr float kBatteryDividerRatio = 3.2F;
} // namespace device
