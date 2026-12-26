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
#ifndef SMARTBOX_BUTTON
#define SMARTBOX_BUTTON 1 // push button on GPIO33 (team decision 01.12.2026: button is back; 0 = no button)
#endif
#ifndef SMARTBOX_MQTT
#define SMARTBOX_MQTT 0 // 1 = send each reading over Wi-Fi + MQTT (needs config/secrets.h)
#endif
#ifndef SMARTBOX_BENCH
#define SMARTBOX_BENCH 0 // 1 = bench test: real sensors, but sleep only 10 s
#endif

#if SMARTBOX_MQ135 && !SMARTBOX_MQ_WIRING_CONFIRMED
#error "Confirm MQ135 AO divider, 5V heater supply and dedicated load switch first"
#endif
#if SMARTBOX_WIFI && SMARTBOX_MQTT
#error "Wi-Fi demo profile (local HTTP API) and MQTT sending are separate profiles"
#endif
#if SMARTBOX_WIFI && SMARTBOX_MQ135
#error "Wi-Fi demo profile stays awake; MQ-135 is only supported in the deep-sleep cycle"
#endif

namespace pins {
inline constexpr int kSda = 21;
inline constexpr int kScl = 22;
// Push button (SMARTBOX_BUTTON = 1): one leg to GPIO33, the other to GND.
// GPIO33 is an RTC pin, so it can wake the ESP32 from deep sleep. Internal pull-up:
// not pressed = HIGH, pressed = LOW. (Removed in Week 4, back by team decision 01.12.2026.)
inline constexpr int kButton = 33;
inline constexpr int kMqAnalog = 34; // ADC1; input-only, external divider (values set by circuit schematic)
inline constexpr int kBatteryAnalog = 35; // ADC1; input-only (optional battery measurement)
inline constexpr int kMqHeaterEnable = 25; // active-HIGH external heater switch (pin from the Week 4 pin assignment)
} // namespace pins

namespace device {
inline constexpr uint8_t kOledAddress = 0x3C;
// Display used on the bench: 0.91" SSD1306 = 128 x 32 pixels.
// (A 0.96" SSD1306 is 128 x 64: change kOledHeight to 64.)
inline constexpr int kOledWidth = 128;
inline constexpr int kOledHeight = 32;
inline constexpr uint8_t kAhtAddress = 0x38;
inline constexpr uint8_t kBmpPrimaryAddress = 0x76;
inline constexpr uint8_t kBmpAlternateAddress = 0x77;
inline constexpr uint32_t kI2cClockHz = 100000U;
inline constexpr uint16_t kI2cTimeoutMs = 50U;
// Heater time before each gas reading (power budget: 90 s every 60 min).
// A new MQ-135 needs a one-time burn-in (> 48 h, Winsen manual) BEFORE use (done on the bench,
// not in this firmware). Whether 90 s is enough for a stable reading must be
// checked in the testing phase.
#ifndef SMARTBOX_MQ_HEAT_MS
#define SMARTBOX_MQ_HEAT_MS 90000UL // bench profile: heater is always on, so only 2 s
#endif
inline constexpr uint32_t kMqHeatBeforeReadMs = SMARTBOX_MQ_HEAT_MS;
inline constexpr unsigned kAdcSamples = 16;
// Battery (+) -> R -> GPIO35 -> R -> GND, two EQUAL resistors (built 22.12.2026;
// planned earlier: 220k / 120k). Ratio = (R + R) / R = 2.0: GPIO35 sees half of the
// battery voltage. Two 21700 cells in PARALLEL (1S, TP4056): 4.2 V full -> 2.1 V at GPIO35.
// Never use this divider for cells in series (8.4 V -> 4.2 V > 3.3 V pin limit).
// If other resistors are used: ratio = (top + bottom) / bottom.
// Fine-tune by comparing battery_v with a multimeter reading.
// Calibrated 26.12.2026 (2 x 220k): multimeter battery 3.487 V, GPIO35 1.728 V (real ratio
// 2.018); the ESP32 ADC read 1.777 V (+2.8 %). 3.487 / 1.777 = 1.96 corrects both errors.
inline constexpr float kBatteryDividerRatio = 1.96F;
} // namespace device
