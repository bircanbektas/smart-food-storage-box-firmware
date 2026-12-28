#include "DisplayService.h"
#include "AppConfig.h"
#include <BatteryPercent.h>
#include <Arduino.h>

#if SMARTBOX_OLED
namespace {
// Turns the monitor status into short words a user understands (max. 21 characters).
const char* statusText(const smartbox::Monitor& monitor) {
    switch (monitor.status()) {
    case smartbox::Status::Monitoring: return "Status: OK";
    case smartbox::Status::SensorFault: return "! SENSOR ERROR";
    case smartbox::Status::WaitingForData: return "Starting...";
    case smartbox::Status::ConfigurationFault: return "! SETTINGS ERROR";
    case smartbox::Status::Warning: break;
    }
    const uint8_t a = monitor.alarms();
    if (a & smartbox::GasRising) {
        return (a & ~smartbox::GasRising) ? "! GAS RISING + MORE" : "! GAS RISING";
    }
    const bool warm = a & smartbox::TemperatureHigh, cold = a & smartbox::TemperatureLow;
    const bool humid = a & smartbox::HumidityHigh, dry = a & smartbox::HumidityLow;
    if ((warm || cold) && (humid || dry)) {
        if (warm) { return humid ? "! TOO WARM + HUMID" : "! TOO WARM + DRY"; }
        return humid ? "! TOO COLD + HUMID" : "! TOO COLD + DRY";
    }
    if (warm) { return "! TOO WARM"; }
    if (cold) { return "! TOO COLD"; }
    if (humid) { return "! TOO HUMID"; }
    return "! TOO DRY";
}
} // namespace
#endif

void DisplayService::begin(uint32_t now) {
#if SMARTBOX_OLED
    // Shared Wire bus is configured once by main.cpp.
    // Adafruit_SSD1306::begin() returns true even when no display is connected,
    // so we first check that something answers at the OLED address. Without this
    // the firmware stayed awake 10 s for a missing display (bench test 01.12.2026).
    Wire.beginTransmission(device::kOledAddress);
    if (Wire.endTransmission() != 0) { ready_ = false; Serial.println("# OLED not found; serial telemetry continues"); return; }
    ready_ = display_.begin(SSD1306_SWITCHCAPVCC, device::kOledAddress, false, false);
    if (!ready_) { Serial.println("# OLED unavailable; serial telemetry continues"); return; }
    display_.setTextSize(1);
    display_.setTextColor(SSD1306_WHITE);
    display_.setTextWrap(false);
    // begin() switches the panel ON, but its memory may still hold random pixels
    // (after power-up) -> "QR code" noise on every wake-up (bench test 22.12.2026).
    // So: send an empty picture and switch the panel OFF. Only showOnScreen()
    // (button press) switches it on again, after the values have been drawn.
    display_.clearDisplay();
    display_.display();
    display_.ssd1306_command(SSD1306_DISPLAYOFF);
    visible_ = false;
    (void)now;
#else
    (void)now;
#endif
}
bool DisplayService::ready() const {
#if SMARTBOX_OLED
    return ready_;
#else
    return false;
#endif
}

void DisplayService::wake(uint32_t now) {
#if SMARTBOX_OLED
    if (!ready_) { return; }
    visible_ = true;
    shownAtMs_ = now;
    renderedAtMs_ = now - 1000U;
    // The panel is switched on only by tick(), after the first picture is drawn.
#else
    (void)now;
#endif
}
void DisplayService::tick(const smartbox::Monitor& monitor, uint32_t now) {
#if SMARTBOX_OLED
    if (!ready_ || !visible_) { return; }
    if (smartbox::due(now, shownAtMs_, config::kScreenOnMs)) {
        display_.ssd1306_command(SSD1306_DISPLAYOFF);
        visible_ = false;
        return;
    }
    if (!smartbox::due(now, renderedAtMs_, 1000U)) { return; }
    renderedAtMs_ = now;
    const auto& s = monitor.sample();
    char line[24];
    display_.clearDisplay();

    // Line 1 (big text, 16 px high): temperature and humidity, e.g. "21.5C  41%"
    display_.setTextSize(2);
    display_.setCursor(0, 0);
    const bool tOk = smartbox::validTemperature(s.temperatureC);
    const bool hOk = smartbox::validHumidity(s.humidityRh);
    if (tOk) { snprintf(line, sizeof(line), "%.1fC", static_cast<double>(s.temperatureC.value)); }
    else { snprintf(line, sizeof(line), "--.-C"); }
    display_.print(line);
    if (hOk) { snprintf(line, sizeof(line), "%3.0f%%", static_cast<double>(s.humidityRh.value)); }
    else { snprintf(line, sizeof(line), " --%%"); }
    display_.setCursor(display_.width() - 12 * static_cast<int>(strlen(line)), 0); // right-aligned
    display_.print(line);

    // Line 2 (small text): the status in plain words
    display_.setTextSize(1);
    display_.setCursor(0, 16);
    display_.print(statusText(monitor));

    // Line 3 (small text): gas sensor and demo marker
    display_.setCursor(0, 24);
    switch (s.gasState) {
    case smartbox::GasState::RawOnly: snprintf(line, sizeof(line), "Gas: %u", static_cast<unsigned>(s.gasAdc)); break;
    case smartbox::GasState::Skipped: snprintf(line, sizeof(line), "Gas: -"); break;       // measured every 2nd wake-up
    case smartbox::GasState::Warming: snprintf(line, sizeof(line), "Gas: warming"); break;
    case smartbox::GasState::Fault: snprintf(line, sizeof(line), "Gas: error"); break;
    case smartbox::GasState::Disabled: default: snprintf(line, sizeof(line), "Gas: off"); break;
    }
    display_.print(line);
    // Right side of line 3: "DEMO" for sample data, otherwise the battery level, e.g. "Bat 85%"
    line[0] = '\0';
    if (s.simulated) { snprintf(line, sizeof(line), "DEMO"); }
    else if (smartbox::validBattery(s.batteryV)) { snprintf(line, sizeof(line), "Bat %d%%", smartbox::batteryPercent(s.batteryV.value)); }
    display_.setCursor(display_.width() - 6 * static_cast<int>(strlen(line)), 24);
    display_.print(line);
    display_.display();
    display_.ssd1306_command(SSD1306_DISPLAYON); // on only now that the values are drawn
#else
    (void)monitor; (void)now;
#endif
}
