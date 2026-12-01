#include "DisplayService.h"
#include "AppConfig.h"
#include <Arduino.h>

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
    display_.clearDisplay();
    display_.setTextSize(1);
    display_.setTextColor(SSD1306_WHITE);
    display_.setTextWrap(false);
    wake(now);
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
    display_.ssd1306_command(SSD1306_DISPLAYON);
    visible_ = true;
    shownAtMs_ = now;
    renderedAtMs_ = now - 1000U;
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
    display_.clearDisplay();
    display_.setCursor(0, 0);
    display_.println(s.simulated ? "SmartBox v0.2 DEMO" : "SmartBox v0.2");
    display_.println(smartbox::statusName(monitor.status()));
    display_.print("T:");
    if (smartbox::validTemperature(s.temperatureC)) { display_.print(s.temperatureC.value, 1); }
    else { display_.print("--"); }
    display_.print("C H:");
    if (smartbox::validHumidity(s.humidityRh)) { display_.print(s.humidityRh.value, 0); }
    else { display_.print("--"); }
    display_.println("%");
    display_.print("Gas:"); display_.println(smartbox::gasStateName(s.gasState));
    display_.print("Alarm mask:"); display_.println(monitor.alarms());
    display_.println("Storage monitor");
    display_.display();
#else
    (void)monitor; (void)now;
#endif
}
