#pragma once
#include <SmartBoxCore.h>
#include "DeviceConfig.h"

namespace config {
// Engineering examples for a refrigerated-container demonstration.
// These are NOT food-specific spoilage or consumption-safety limits.
inline constexpr smartbox::Limits kLimits{
    0.0F, 8.0F, 0.5F,     // temperature low, high, hysteresis [deg C]
    20.0F, 95.0F, 3.0F,   // RH low, high, hysteresis [%RH]
    15000U, 10000U, 15000U // assertion, recovery, stale-data timeout [ms]
};
// --- Deep-sleep cycle (team decision, Week 3-4; values from the power budget) ---
inline constexpr uint32_t kWakeIntervalMinutes = 30U; // wake up, measure, send, sleep
inline constexpr uint32_t kGasEveryNthWake = 2U;      // MQ-135 every 2nd wake = every 60 min
inline constexpr uint32_t kScreenOnMs = 10000U;       // OLED shows values ~10 s after each measurement
#if SMARTBOX_SIMULATION
// Simulation: sleep only 10 s so the cycle can be watched on the serial monitor.
inline constexpr uint32_t kSleepSeconds = 10U;
#else
inline constexpr uint32_t kSleepSeconds = kWakeIntervalMinutes * 60U;
#endif

// --- Wi-Fi demo profile only (stays awake, continuous loop from v0.1) ---
inline constexpr uint32_t kSamplePeriodMs = 5000U;
inline constexpr uint32_t kLogPeriodMs = 5000U;
inline constexpr uint32_t kSensorRetryMs = 30000U;
inline constexpr uint32_t kWifiRetryMs = 30000U;
static_assert(kSamplePeriodMs < kLimits.staleAfterMs,
              "Sample period must be shorter than stale-data timeout");
} // namespace config
