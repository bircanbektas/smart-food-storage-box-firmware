#include "SmartBoxCore.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace smartbox {
namespace {
class Writer {
public:
    Writer(char* output, size_t capacity) : out_(output), capacity_(capacity) {
        if (out_ && capacity_) { out_[0] = '\0'; } else { ok_ = false; }
    }
    void add(const char* format, ...) {
        if (!ok_) { return; }
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(out_ + used_, capacity_ - used_, format, args);
        va_end(args);
        if (n < 0 || static_cast<size_t>(n) >= capacity_ - used_) {
            ok_ = false;
            out_[0] = '\0'; // Caller cannot accidentally publish partial JSON.
            return;
        }
        used_ += static_cast<size_t>(n);
    }
    void number(const Reading& r, bool valid) {
        if (valid) { add("%.2f", static_cast<double>(r.value)); } else { add("null"); }
    }
    bool ok() const { return ok_; }
private:
    char* out_;
    size_t capacity_;
    size_t used_ = 0;
    bool ok_ = true;
};
} // namespace

bool validDeviceId(const char* id) {
    if (id == nullptr) { return false; }
    size_t length = 0;
    for (const char* c = id; *c != '\0'; ++c) {
        const bool allowed = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                             (*c >= '0' && *c <= '9') || *c == '_' || *c == '-';
        if (!allowed || ++length > 64U) { return false; }
    }
    return length >= 1U;
}

namespace {
bool validTrigger(const char* t) {
    return t != nullptr && (std::strcmp(t, "timer") == 0 || std::strcmp(t, "button") == 0);
}

// Shared body: info == nullptr -> old format (USB serial / simulator), otherwise MQTT format.
bool writeJson(const Monitor& monitor, uint32_t now, const MessageInfo* info, char* output, size_t capacity) {
    Writer w(output, capacity);
    const Sample& s = monitor.sample();
    w.add("{\"schema_version\":\"1.0\",\"firmware_version\":\"%s\",", kFirmwareVersion);
    if (info != nullptr) {
        if (!validDeviceId(info->deviceId) || !validTrigger(info->trigger)) {
            if (output != nullptr && capacity > 0U) { output[0] = '\0'; }
            return false;
        }
        w.add("\"device_id\":\"%s\",\"trigger\":\"%s\",", info->deviceId, info->trigger);
    }
    w.add("\"simulated\":%s,\"uptime_ms\":%lu,\"sequence\":%lu,",
          s.simulated ? "true" : "false", static_cast<unsigned long>(now),
          static_cast<unsigned long>(s.sequence));
    w.add("\"status\":\"%s\",\"alarm_mask\":%u,\"sample_age_ms\":",
          statusName(monitor.status()), static_cast<unsigned>(monitor.alarms()));
    if (monitor.hasSample()) { w.add("%lu", static_cast<unsigned long>(elapsed(now, s.capturedAtMs))); }
    else { w.add("null"); }
    w.add(",\"temperature_c\":"); w.number(s.temperatureC, validTemperature(s.temperatureC));
    w.add(",\"humidity_rh\":"); w.number(s.humidityRh, validHumidity(s.humidityRh));
    w.add(",\"pressure_hpa\":"); w.number(s.pressureHpa, validPressure(s.pressureHpa));
    w.add(",\"battery_v\":"); w.number(s.batteryV, validBattery(s.batteryV));
    w.add(",\"gas\":{\"state\":\"%s\",\"raw_adc\":", gasStateName(s.gasState));
    if (s.gasValid && s.gasState == GasState::RawOnly && s.gasAdc <= 4095U) { w.add("%u", static_cast<unsigned>(s.gasAdc)); }
    else { w.add("null"); }
    w.add(",\"baseline_adc\":");
    if (monitor.gasBaselineReady()) { w.add("%.0f", static_cast<double>(monitor.gasBaseline())); }
    else { w.add("null"); }
    w.add(",\"unit\":\"adc_count\"},\"assessment\":\"storage_conditions_only\",\"food_safety_verified\":false}");
    return w.ok();
}
} // namespace

bool writeTelemetry(const Monitor& monitor, uint32_t now, char* output, size_t capacity) {
    return writeJson(monitor, now, nullptr, output, capacity);
}

bool writeTelemetry(const Monitor& monitor, uint32_t now, const MessageInfo& info, char* output, size_t capacity) {
    return writeJson(monitor, now, &info, output, capacity);
}
} // namespace smartbox
