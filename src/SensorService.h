#pragma once
#include <Arduino.h>
#include <SmartBoxCore.h>
#include "DeviceConfig.h"
#if !SMARTBOX_SIMULATION
#include <Adafruit_BMP280.h>
#endif

class SensorService {
public:
    void begin(uint32_t now);
    smartbox::Sample read(uint32_t now, uint32_t sequence);
    // Heats the MQ-135 (~90 s), reads it and turns the heater off again.
    // warmingUp = true during the warm-up time after power-on: the value is only
    // printed for information and the reading is marked "warming" (not used).
    void readGas(smartbox::Sample& sample, bool warmingUp);
private:
#if !SMARTBOX_SIMULATION
    void tryInitialize(uint32_t now);
    Adafruit_BMP280 bmp_;
    bool ahtReady_ = false;
    bool bmpReady_ = false;
    uint32_t lastRetryMs_ = 0;
#endif
};
