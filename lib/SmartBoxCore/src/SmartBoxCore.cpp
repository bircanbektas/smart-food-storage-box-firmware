#include "SmartBoxCore.h"
#include <cmath>

namespace smartbox {
namespace {
bool inRange(const Reading& r, float low, float high) {
    return r.valid && std::isfinite(r.value) && r.value >= low && r.value <= high;
}
} // namespace

bool validTemperature(const Reading& r) { return inRange(r, -40.0F, 85.0F); }
bool validHumidity(const Reading& r) { return inRange(r, 0.0F, 100.0F); }
bool validPressure(const Reading& r) { return inRange(r, 300.0F, 1100.0F); }
bool validBattery(const Reading& r) { return inRange(r, 2.0F, 4.3F); }

bool validLimits(const Limits& l) {
    return std::isfinite(l.temperatureLowC) && std::isfinite(l.temperatureHighC) &&
           std::isfinite(l.temperatureHysteresisC) &&
           std::isfinite(l.humidityLowRh) && std::isfinite(l.humidityHighRh) &&
           std::isfinite(l.humidityHysteresisRh) &&
           l.temperatureLowC >= -40.0F && l.temperatureHighC <= 85.0F &&
           l.temperatureLowC < l.temperatureHighC &&
           l.temperatureHysteresisC > 0.0F &&
           2.0F * l.temperatureHysteresisC < l.temperatureHighC - l.temperatureLowC &&
           l.humidityLowRh >= 0.0F && l.humidityHighRh <= 100.0F &&
           l.humidityLowRh < l.humidityHighRh && l.humidityHysteresisRh > 0.0F &&
           2.0F * l.humidityHysteresisRh < l.humidityHighRh - l.humidityLowRh &&
           l.readingsToRaise >= 1U && l.readingsToRaise <= 100U &&
           l.readingsToClear >= 1U && l.readingsToClear <= 100U &&
           l.staleAfterMs > 0 && l.staleAfterMs < kHalfTimerRange &&
           std::isfinite(l.gasRiseRatio) && std::isfinite(l.gasClearRatio) &&
           std::isfinite(l.gasBaselineWeight) &&
           l.gasRiseRatio > 0.0F && l.gasRiseRatio <= 10.0F &&
           l.gasClearRatio >= 0.0F && l.gasClearRatio < l.gasRiseRatio &&
           l.gasLearnReadings >= 1U && l.gasLearnReadings <= 50U &&
           l.gasBaselineWeight > 0.0F && l.gasBaselineWeight <= 1.0F;
}

void PersistentCondition::update(bool trigger, bool clear,
                                 uint32_t readingsToRaise, uint32_t readingsToClear) {
    // While the warning is off we look for "trigger", while it is on for "clear".
    const bool changeRequested = active() ? clear : trigger;
    if (!changeRequested) { memory_.count = 0U; return; } // streak broken -> start again
    if (memory_.count < 255U) { ++memory_.count; }
    const uint32_t needed = active() ? readingsToClear : readingsToRaise;
    if (memory_.count >= needed) {
        memory_.active = active() ? 0U : 1U; // switch the warning on or off
        memory_.count = 0U;
    }
}

Monitor::Monitor(Limits limits) : limits_(limits), configurationValid_(validLimits(limits)) {
    if (!configurationValid_) { status_ = Status::ConfigurationFault; }
}

uint8_t Monitor::alarms() const {
    uint8_t bits = 0;
    for (unsigned i = 0; i < kAlarmCount; ++i) {
        if (conditions_[i].active()) { bits |= static_cast<uint8_t>(1U << i); }
    }
    return bits;
}

MonitorMemory Monitor::memory() const {
    MonitorMemory m{};
    for (unsigned i = 0; i < kAlarmCount; ++i) { m.conditions[i] = conditions_[i].memory(); }
    m.gasBaseline = gasBaseline_;
    m.gasLearned = static_cast<uint8_t>(gasLearned_ > 255U ? 255U : gasLearned_);
    return m;
}

void Monitor::restore(const MonitorMemory& memory) {
    for (unsigned i = 0; i < kAlarmCount; ++i) { conditions_[i].restore(memory.conditions[i]); }
    gasBaseline_ = memory.gasBaseline;
    gasLearned_ = memory.gasLearned;
    // Damaged or empty RTC memory: learn the baseline again instead of using a wrong one.
    if (!std::isfinite(gasBaseline_) || gasBaseline_ <= 0.0F || gasBaseline_ > 4095.0F) {
        gasBaseline_ = 0.0F;
        gasLearned_ = 0U;
    }
}

// "Gas rising" rule. The MQ-135 value alone means little (every sensor and every box is
// different), so each box learns its own normal level (baseline) and warns when the
// value is clearly ABOVE it, again only after N readings in a row.
void Monitor::ingestGas() {
    // Gas not read on this wake-up (every 2nd wake only) or sensor not fitted:
    // nothing new, so the streak is kept.
    if (sample_.gasState == GasState::Skipped || sample_.gasState == GasState::Disabled) { return; }
    const bool measured = sample_.gasState == GasState::RawOnly && sample_.gasValid &&
                          sample_.gasAdc > 0U && sample_.gasAdc < 4095U;
    if (!measured) { conditions_[4].cancelPending(); return; } // fault / warming: streak broken
    const float raw = static_cast<float>(sample_.gasAdc);

    // 1) Learning: the first readings only build the baseline (plain average).
    if (gasLearned_ < limits_.gasLearnReadings) {
        gasBaseline_ = (gasBaseline_ * static_cast<float>(gasLearned_) + raw) / static_cast<float>(gasLearned_ + 1U);
        ++gasLearned_;
        return;
    }
    // 2) Compare with the baseline: +30 % raises (after N in a row), <= +20 % clears.
    const float riseLevel = gasBaseline_ * (1.0F + limits_.gasRiseRatio);
    const float clearLevel = gasBaseline_ * (1.0F + limits_.gasClearRatio);
    conditions_[4].update(raw > riseLevel, raw <= clearLevel, limits_.readingsToRaise, limits_.readingsToClear);

    // 3) The baseline slowly follows normal changes (room temperature, sensor ageing),
    //    but it is FROZEN while gas is high, so spoilage gas never becomes "normal".
    if (!conditions_[4].active() && raw <= riseLevel) {
        gasBaseline_ += limits_.gasBaselineWeight * (raw - gasBaseline_);
    }
}

void Monitor::ingest(const Sample& sample) {
    sample_ = sample;
    hasSample_ = true;
    if (!configurationValid_) { return; }
    ingestGas(); // independent of temperature/humidity
    if (!validTemperature(sample_.temperatureC) || !validHumidity(sample_.humidityRh)) {
        // A missing reading breaks every temperature/humidity streak, but never clears
        // an active warning.
        for (unsigned i = 0; i < 4; ++i) { conditions_[i].cancelPending(); }
        return;
    }
    const float t = sample_.temperatureC.value;
    const float h = sample_.humidityRh.value;
    const auto update = [&](unsigned index, bool trigger, bool clear) {
        conditions_[index].update(trigger, clear, limits_.readingsToRaise, limits_.readingsToClear);
    };
    // Hysteresis: a warning clears only when the value is back by the hysteresis margin.
    update(0, t < limits_.temperatureLowC, t >= limits_.temperatureLowC + limits_.temperatureHysteresisC);
    update(1, t > limits_.temperatureHighC, t <= limits_.temperatureHighC - limits_.temperatureHysteresisC);
    update(2, h < limits_.humidityLowRh, h >= limits_.humidityLowRh + limits_.humidityHysteresisRh);
    update(3, h > limits_.humidityHighRh, h <= limits_.humidityHighRh - limits_.humidityHysteresisRh);
}

void Monitor::tick(uint32_t now) {
    if (!configurationValid_) { status_ = Status::ConfigurationFault; return; }
    if (!hasSample_) { status_ = Status::WaitingForData; return; }
    if (!validTemperature(sample_.temperatureC) || !validHumidity(sample_.humidityRh) ||
        elapsed(now, sample_.capturedAtMs) > limits_.staleAfterMs) {
        status_ = Status::SensorFault; // active warnings are kept (see alarms())
        return;
    }
    status_ = alarms() ? Status::Warning : Status::Monitoring;
}

const char* statusName(Status s) {
    switch (s) {
    case Status::WaitingForData: return "waiting_for_data";
    case Status::Monitoring: return "monitoring";
    case Status::Warning: return "condition_warning";
    case Status::SensorFault: return "sensor_fault";
    case Status::ConfigurationFault: return "configuration_fault";
    }
    return "configuration_fault";
}
const char* gasStateName(GasState s) {
    switch (s) {
    case GasState::Disabled: return "disabled";
    case GasState::Warming: return "warming";
    case GasState::RawOnly: return "raw_only";
    case GasState::Fault: return "fault";
    case GasState::Skipped: return "not_measured_this_cycle";
    }
    return "fault";
}

Sample simulatedSample(uint32_t now, uint32_t sequence) {
    Sample s;
    s.capturedAtMs = now; s.sequence = sequence; s.simulated = true;
    s.temperatureC = {4.0F, true}; s.humidityRh = {65.0F, true};
    s.pressureHpa = {1013.25F, true}; s.batteryV = {3.85F, true};
    s.gasState = GasState::RawOnly; s.gasValid = true; s.gasAdc = 800;
    // The demo scenario advances by READING (one reading per wake-up), not by time.
    // It repeats every 16 readings (with 2 readings to raise / 2 to clear):
    //   step 2       one hot reading (10 C)  -> ignored (short spike)
    //   steps 4-6    hot (10 C)              -> warning at step 5
    //   steps 7-8    back to 4 C             -> warning clears at step 8
    //   step 9       temperature missing     -> sensor_fault
    //   steps 11-13  humidity 98 %           -> warning at step 12
    //   steps 14-15  humidity 65 %           -> warning clears at step 15
    const uint32_t step = (sequence - 1U) % 16U;
    if (step == 2U || (step >= 4U && step <= 6U)) { s.temperatureC.value = 10.0F; }
    if (step == 9U) { s.temperatureC = {}; }
    if (step >= 11U && step <= 13U) { s.humidityRh.value = 98.0F; }
    return s;
}
} // namespace smartbox
