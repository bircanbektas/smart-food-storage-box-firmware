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
    // Heats the MQ-135 (~90 s), reads it and turns the heater off again.
    void readGas(smartbox::Sample& sample);
private:
#if !SMARTBOX_SIMULATION
    void tryInitialize(uint32_t now);
    Adafruit_AHTX0 aht_;
    Adafruit_BMP280 bmp_;
    bool ahtReady_ = false;
    bool bmpReady_ = false;
    uint32_t lastRetryMs_ = 0;
#endif
};
