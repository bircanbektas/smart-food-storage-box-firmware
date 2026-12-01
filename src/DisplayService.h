#pragma once
#include <SmartBoxCore.h>
#include "DeviceConfig.h"
#if SMARTBOX_OLED
#include <Adafruit_SSD1306.h>
#endif

class DisplayService {
public:
    void begin(uint32_t now);
    void wake(uint32_t now);
    void tick(const smartbox::Monitor& monitor, uint32_t now);
    bool ready() const; // true if an OLED was found
private:
#if SMARTBOX_OLED
    Adafruit_SSD1306 display_{device::kOledWidth, device::kOledHeight, &Wire, -1};
    bool ready_ = false;
    bool visible_ = false;
    uint32_t shownAtMs_ = 0;
    uint32_t renderedAtMs_ = 0;
#endif
};
