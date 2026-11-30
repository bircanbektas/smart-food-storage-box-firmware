#pragma once
#include <SmartBoxCore.h>

namespace config {
// Engineering examples for a refrigerated-container demonstration.
// These are NOT food-specific spoilage or consumption-safety limits.
inline constexpr smartbox::Limits kLimits{
    0.0F, 8.0F, 0.5F,     // temperature low, high, hysteresis [deg C]
    20.0F, 95.0F, 3.0F,   // RH low, high, hysteresis [%RH]
    15000U, 10000U, 15000U // assertion, recovery, stale-data timeout [ms]
};
inline constexpr uint32_t kSamplePeriodMs = 5000U;
inline constexpr uint32_t kLogPeriodMs = 5000U;
inline constexpr uint32_t kSensorRetryMs = 30000U;
inline constexpr uint32_t kScreenOnMs = 15000U;
inline constexpr uint32_t kButtonDebounceMs = 30U;
inline constexpr uint32_t kWifiRetryMs = 30000U;
inline constexpr uint32_t kIdleSleepMs = 50U;
static_assert(kSamplePeriodMs < kLimits.staleAfterMs,
              "Sample period must be shorter than stale-data timeout");
} // namespace config
