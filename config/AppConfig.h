#pragma once
#include <SmartBoxCore.h>
#include "DeviceConfig.h"

namespace config {
// Engineering examples for a refrigerated-container demonstration.
// These are NOT food-specific spoilage or consumption-safety limits.
inline constexpr smartbox::Limits kLimits{
    0.0F, 8.0F, 0.5F,     // temperature low, high, hysteresis [deg C]
    20.0F, 95.0F, 3.0F,   // RH low, high, hysteresis [%RH]
    2U, 2U,               // readings in a row to RAISE / to CLEAR a warning (team decision: 2)
    15000U,               // stale-data timeout [ms] (used by the Wi-Fi demo loop)
    // "Gas rising" (MQ-135, Week 6): raw value compared with the box's own learned baseline.
    0.30F,                // warning when raw > baseline + 30 % (bench: alcohol gave ~+40 %)
    0.20F,                // warning clears when raw <= baseline + 20 %
    3U,                   // first 3 gas readings (~3 h) only learn the baseline
    0.125F                // baseline follows slow changes: += 1/8 x (raw - baseline)
};
// The gas warning also needs 2 gas readings in a row (= ~2 h, gas is read every 60 min).
// With a 30 min cycle, 2 readings in a row = the limit was exceeded for ~30 min.
// Change the two numbers above to make the warning faster (1) or slower (3 = ~60 min).
// --- Deep-sleep cycle (team decision, Week 3-4; values from the power budget) ---
inline constexpr uint32_t kWakeIntervalMinutes = 30U; // wake up, measure, send, sleep
inline constexpr uint32_t kGasEveryNthWake = 2U;      // MQ-135 every 2nd wake = every 60 min
// Gas sensor warm-up after power-on: right after the MQ-135 gets power its value is far
// too high and falls for many minutes (bench test 22.12.2026: 1360 at start, still ~400
// after 18 min; clean air ~70). Gas readings in this time are marked "warming": they are
// NOT learned as the normal level and NOT used for the warning. Counted from power-on of
// the board (the RTC clock keeps running during deep sleep, a reset starts it at 0).
#if defined(SMARTBOX_MQ_WARMUP_MIN)
inline constexpr uint32_t kGasWarmupMinutes = SMARTBOX_MQ_WARMUP_MIN;
#else
inline constexpr uint32_t kGasWarmupMinutes = 30U;
#endif
inline constexpr uint32_t kScreenOnMs = 10000U;       // OLED shows values ~10 s after each measurement
#if defined(SMARTBOX_SLEEP_SECONDS)
// Set by a profile in platformio.ini (esp32-bench-mqtt: 60 s, so the broker is not flooded).
inline constexpr uint32_t kSleepSeconds = SMARTBOX_SLEEP_SECONDS;
#elif SMARTBOX_SIMULATION || SMARTBOX_BENCH
// Simulation / bench test: sleep only 10 s so the cycle can be watched on the serial monitor.
inline constexpr uint32_t kSleepSeconds = 10U;
#else
inline constexpr uint32_t kSleepSeconds = kWakeIntervalMinutes * 60U;
#endif

// --- MQTT sending (SMARTBOX_MQTT = 1), backend format v0.2 ---
// Every wait has a limit, so a missing network can never keep the box awake (battery).
inline constexpr uint32_t kWifiConnectTimeoutMs = 15000U; // give up joining the Wi-Fi after 15 s
inline constexpr uint32_t kMqttTimeoutMs = 5000U;         // max. wait for each broker answer (CONNACK, PUBACK)

// --- Wi-Fi demo profile only (stays awake, continuous loop from v0.1) ---
inline constexpr uint32_t kSamplePeriodMs = 5000U;
inline constexpr uint32_t kLogPeriodMs = 5000U;
inline constexpr uint32_t kSensorRetryMs = 30000U;
inline constexpr uint32_t kWifiRetryMs = 30000U;
static_assert(kSamplePeriodMs < kLimits.staleAfterMs,
              "Sample period must be shorter than stale-data timeout");
} // namespace config
