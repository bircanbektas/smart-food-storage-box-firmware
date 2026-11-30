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
    uint32_t assertAfterMs;
    uint32_t recoverAfterMs;
    uint32_t staleAfterMs;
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

class PersistentCondition {
public:
    void update(bool trigger, bool clear, uint32_t now,
                uint32_t assertAfterMs, uint32_t recoverAfterMs);
    void cancelPending() { pending_ = false; }
    bool active() const { return active_; }
private:
    bool active_ = false;
    bool pending_ = false;
    uint32_t pendingSinceMs_ = 0;
};

class Monitor {
public:
    explicit Monitor(Limits limits);
    void ingest(const Sample& sample) { sample_ = sample; hasSample_ = true; }
    void tick(uint32_t now);
    Status status() const { return status_; }
    uint8_t alarms() const;
    bool hasSample() const { return hasSample_; }
    bool configurationValid() const { return configurationValid_; }
    const Sample& sample() const { return sample_; }
private:
    Limits limits_;
    bool configurationValid_;
    bool hasSample_ = false;
    Sample sample_;
    Status status_ = Status::WaitingForData;
    PersistentCondition conditions_[4];
};

class DebouncedButton {
public:
    explicit DebouncedButton(uint32_t debounceMs) : debounceMs_(debounceMs) {}
    // Returns true ONCE on a debounced press. Starts in released state.
    bool update(bool pressed, uint32_t now);
private:
    uint32_t debounceMs_;
    bool raw_ = false;
    bool stable_ = false;
    uint32_t changedAtMs_ = 0;
};

class WarmupGate {
public:
    explicit WarmupGate(uint32_t durationMs) : durationMs_(durationMs) {}
    void start(uint32_t now) { started_ = true; ready_ = false; startedAtMs_ = now; }
    bool ready(uint32_t now) {
        // Latch completion: a later millis rollover must not restart warmup.
        if (started_ && !ready_ && due(now, startedAtMs_, durationMs_)) { ready_ = true; }
        return ready_;
    }
private:
    uint32_t durationMs_;
    uint32_t startedAtMs_ = 0;
    bool started_ = false;
    bool ready_ = false;
};

// Shared by device and host simulator so the demonstration exercises real rules.
Sample simulatedSample(uint32_t now, uint32_t sequence);
// Fixed-size, allocation-free JSON. Returns false on insufficient capacity.
bool writeTelemetry(const Monitor& monitor, uint32_t now, char* output, size_t capacity);
} // namespace smartbox
