#pragma once
#include <Arduino.h>
#include <SmartBoxCore.h>
#include "DeviceConfig.h"
#if !SMARTBOX_SIMULATION
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#endif

class SensorService {
public:
    void begin(uint32_t now);
    smartbox::Sample read(uint32_t now, uint32_t sequence);
private:
#if !SMARTBOX_SIMULATION
    void tryInitialize(uint32_t now);
    Adafruit_AHTX0 aht_;
    Adafruit_BMP280 bmp_;
    bool ahtReady_ = false;
    bool bmpReady_ = false;
    uint32_t lastRetryMs_ = 0;
    smartbox::WarmupGate heaterWarmup_{device::kMqHeatBeforeReadMs};
#endif
};
