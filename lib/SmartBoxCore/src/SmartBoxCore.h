#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>

namespace smartbox {
inline constexpr char kFirmwareVersion[] = "0.2.0-dev";
inline constexpr uint32_t kHalfTimerRange = 0x80000000UL;

// Unsigned subtraction remains correct across one millis() rollover.
constexpr uint32_t elapsed(uint32_t now, uint32_t since) { return now - since; }
constexpr bool due(uint32_t now, uint32_t since, uint32_t interval) {
    return elapsed(now, since) >= interval;
}

struct Reading {
    float value = std::numeric_limits<float>::quiet_NaN();
    bool valid = false;
};
// Skipped: the gas sensor is read only on every 2nd wake-up (every 60 min).
enum class GasState { Disabled, Warming, RawOnly, Fault, Skipped };
struct Sample {
    uint32_t capturedAtMs = 0;
    uint32_t sequence = 0;
    bool simulated = false;
    Reading temperatureC;
    Reading humidityRh;
    Reading pressureHpa;  // optional; not an input to the alarm rules
    Reading batteryV;    // optional; voltage only, never a fabricated SOC
    uint16_t gasAdc = 0;
    bool gasValid = false;
    GasState gasState = GasState::Disabled;
};

struct Limits {
    float temperatureLowC;
    float temperatureHighC;
    float temperatureHysteresisC;
    float humidityLowRh;
    float humidityHighRh;
    float humidityHysteresisRh;
    uint32_t readingsToRaise;  // consecutive out-of-limit readings before a warning
    uint32_t readingsToClear;  // consecutive normal readings before the warning clears
    uint32_t staleAfterMs;     // a reading older than this counts as a sensor fault
};
bool validLimits(const Limits& limits);
bool validTemperature(const Reading& reading);
bool validHumidity(const Reading& reading);
bool validPressure(const Reading& reading);
bool validBattery(const Reading& reading);

enum Alarm : uint8_t {
    TemperatureLow = 1U << 0U,
    TemperatureHigh = 1U << 1U,
    HumidityLow = 1U << 2U,
    HumidityHigh = 1U << 3U
};
enum class Status { WaitingForData, Monitoring, Warning, SensorFault, ConfigurationFault };
const char* statusName(Status status);
const char* gasStateName(GasState state);

// What one alarm condition must remember between readings. Plain data, so it can
// be copied into RTC memory before deep sleep and restored after the wake-up.
struct ConditionMemory {
    uint8_t active;  // 1 = warning is on
    uint8_t count;   // consecutive readings that ask for a change
};
struct MonitorMemory {
    ConditionMemory conditions[4];
};

// One alarm (for example "temperature too high"). It changes only after
// N consecutive readings ask for the change, so a short spike is ignored.
class PersistentCondition {
public:
    void update(bool trigger, bool clear, uint32_t readingsToRaise, uint32_t readingsToClear);
    void cancelPending() { memory_.count = 0; }
    bool active() const { return memory_.active != 0U; }
    ConditionMemory memory() const { return memory_; }
    void restore(ConditionMemory memory) { memory_ = memory; }
private:
    ConditionMemory memory_{0U, 0U};
};

class Monitor {
public:
    explicit Monitor(Limits limits);
    // Call once for every NEW reading: stores it and updates the alarm counters.
    void ingest(const Sample& sample);
    // Updates the status (also detects a reading that became too old).
    void tick(uint32_t now);
    Status status() const { return status_; }
    uint8_t alarms() const;
    bool hasSample() const { return hasSample_; }
    bool configurationValid() const { return configurationValid_; }
    const Sample& sample() const { return sample_; }
    // Deep sleep support: save the alarm state before sleeping, restore after waking.
    MonitorMemory memory() const;
    void restore(const MonitorMemory& memory);
private:
    Limits limits_;
    bool configurationValid_;
    bool hasSample_ = false;
    Sample sample_;
    Status status_ = Status::WaitingForData;
    PersistentCondition conditions_[4];
};

// Shared by device and host simulator so the demonstration exercises real rules.
Sample simulatedSample(uint32_t now, uint32_t sequence);
// Fixed-size, allocation-free JSON. Returns false on insufficient capacity.
bool writeTelemetry(const Monitor& monitor, uint32_t now, char* output, size_t capacity);

// MQTT message (backend format v0.2, 01.12.2026): the same JSON plus the box ID and
// why the box woke up. trigger = "timer" (regular 30 min reading) or "button".
struct MessageInfo {
    const char* deviceId; // 1-64 characters: letters, digits, '_' or '-'
    const char* trigger;  // "timer" or "button"
};
// Backend rule for device_id: 1-64 letters, digits, underscores or hyphens.
bool validDeviceId(const char* id);
// Returns false (and an empty string) if the buffer is too small or the info is invalid.
bool writeTelemetry(const Monitor& monitor, uint32_t now, const MessageInfo& info, char* output, size_t capacity);
} // namespace smartbox
