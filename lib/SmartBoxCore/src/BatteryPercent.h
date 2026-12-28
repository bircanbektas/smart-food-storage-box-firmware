#pragma once
// Approximate battery level from the cell voltage, only for the OLED (28.12.2026).
//
// A Li-ion cell does not lose voltage in a straight line, so we use a table of
// voltage -> charge points (typical SOC-OCV values, not measured on our cells) and
// interpolate between them. The result is rounded to 5 % steps, like in the app.
// While charging, the voltage and therefore the percentage read too high.
#include <cstddef>

namespace smartbox {
struct BatteryPoint { float volts; float percent; };
inline constexpr BatteryPoint kBatteryTable[] = {
    {3.27F, 0.0F},  {3.61F, 5.0F},  {3.69F, 10.0F}, {3.73F, 20.0F}, {3.77F, 30.0F}, {3.80F, 40.0F},
    {3.84F, 50.0F}, {3.87F, 60.0F}, {3.95F, 70.0F}, {4.02F, 80.0F}, {4.10F, 90.0F}, {4.20F, 100.0F}};

// 0..100 in steps of 5. Check validBattery() first.
inline int batteryPercent(float volts) {
    constexpr size_t n = sizeof(kBatteryTable) / sizeof(kBatteryTable[0]);
    if (!(volts > kBatteryTable[0].volts)) { return 0; }
    if (volts >= kBatteryTable[n - 1].volts) { return 100; }
    size_t i = 1;
    while (volts > kBatteryTable[i].volts) { ++i; }
    const BatteryPoint& a = kBatteryTable[i - 1];
    const BatteryPoint& b = kBatteryTable[i];
    const float percent = a.percent + (volts - a.volts) / (b.volts - a.volts) * (b.percent - a.percent);
    return static_cast<int>(percent / 5.0F + 0.5F) * 5;
}
} // namespace smartbox
