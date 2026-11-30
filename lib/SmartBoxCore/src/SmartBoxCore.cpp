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
           l.assertAfterMs < kHalfTimerRange && l.recoverAfterMs < kHalfTimerRange &&
           l.staleAfterMs > 0 && l.staleAfterMs < kHalfTimerRange;
}

void PersistentCondition::update(bool trigger, bool clear, uint32_t now,
                                 uint32_t assertAfterMs, uint32_t recoverAfterMs) {
    const bool changeRequested = active_ ? clear : trigger;
    if (!changeRequested) { pending_ = false; return; }
    if (!pending_) { pending_ = true; pendingSinceMs_ = now; }
    const uint32_t wait = active_ ? recoverAfterMs : assertAfterMs;
    if (due(now, pendingSinceMs_, wait)) { active_ = !active_; pending_ = false; }
}

Monitor::Monitor(Limits limits) : limits_(limits), configurationValid_(validLimits(limits)) {
    if (!configurationValid_) { status_ = Status::ConfigurationFault; }
}

uint8_t Monitor::alarms() const {
    uint8_t bits = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (conditions_[i].active()) { bits |= static_cast<uint8_t>(1U << i); }
    }
    return bits;
}

void Monitor::tick(uint32_t now) {
    if (!configurationValid_) { status_ = Status::ConfigurationFault; return; }
    if (!hasSample_) { status_ = Status::WaitingForData; return; }
    if (!validTemperature(sample_.temperatureC) || !validHumidity(sample_.humidityRh) ||
        elapsed(now, sample_.capturedAtMs) > limits_.staleAfterMs) {
        // Lost data must never clear an already qualified condition alarm.
        for (auto& condition : conditions_) { condition.cancelPending(); }
        status_ = Status::SensorFault;
        return;
    }
    const float t = sample_.temperatureC.value;
    const float h = sample_.humidityRh.value;
    const auto update = [&](unsigned index, bool trigger, bool clear) {
        conditions_[index].update(trigger, clear, now, limits_.assertAfterMs, limits_.recoverAfterMs);
    };
    update(0, t < limits_.temperatureLowC, t >= limits_.temperatureLowC + limits_.temperatureHysteresisC);
    update(1, t > limits_.temperatureHighC, t <= limits_.temperatureHighC - limits_.temperatureHysteresisC);
    update(2, h < limits_.humidityLowRh, h >= limits_.humidityLowRh + limits_.humidityHysteresisRh);
    update(3, h > limits_.humidityHighRh, h <= limits_.humidityHighRh - limits_.humidityHysteresisRh);
    status_ = alarms() ? Status::Warning : Status::Monitoring;
}

bool DebouncedButton::update(bool pressed, uint32_t now) {
    if (pressed != raw_) { raw_ = pressed; changedAtMs_ = now; }
    if (stable_ != raw_ && due(now, changedAtMs_, debounceMs_)) {
        stable_ = raw_;
        return stable_;
    }
    return false;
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
    const uint32_t phase = now % 160000U;
    if ((phase >= 15000U && phase < 20000U) || (phase >= 35000U && phase < 70000U)) {
        s.temperatureC.value = 10.0F;
    }
    if (phase >= 90000U && phase < 100000U) { s.temperatureC = {}; }
    if (phase >= 110000U && phase < 145000U) { s.humidityRh.value = 98.0F; }
    return s;
}
} // namespace smartbox
