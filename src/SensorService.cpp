#include "SensorService.h"
#include "AppConfig.h"
#include "Aht20.h"
#include <Wire.h>
#include <cmath>

void SensorService::begin(uint32_t now) {
    // External pulldown is still required: software cannot control reset-time pins.
    digitalWrite(pins::kMqHeaterEnable, LOW);
    pinMode(pins::kMqHeaterEnable, OUTPUT);
#if SMARTBOX_SIMULATION
    (void)now;
#else
    analogReadResolution(12);
    analogSetPinAttenuation(pins::kMqAnalog, ADC_11db);
    analogSetPinAttenuation(pins::kBatteryAnalog, ADC_11db);
    tryInitialize(now);
    // The heater stays OFF here; readGas() turns it on only for a gas reading.
#endif
}

#if !SMARTBOX_SIMULATION
void SensorService::tryInitialize(uint32_t now) {
    lastRetryMs_ = now;
    if (!ahtReady_) { ahtReady_ = aht20::begin(); } // own driver, bounded waits (see Aht20.cpp)
    if (!bmpReady_) {
        bmpReady_ = bmp_.begin(device::kBmpPrimaryAddress) || bmp_.begin(device::kBmpAlternateAddress);
        if (bmpReady_) {
            bmp_.setSampling(Adafruit_BMP280::MODE_NORMAL,
                             Adafruit_BMP280::SAMPLING_X1,
                             Adafruit_BMP280::SAMPLING_X4,
                             Adafruit_BMP280::FILTER_X4,
                             Adafruit_BMP280::STANDBY_MS_1000);
        }
    }
}
#endif

smartbox::Sample SensorService::read(uint32_t now, uint32_t sequence) {
#if SMARTBOX_SIMULATION
    return smartbox::simulatedSample(now, sequence);
#else
    if ((!ahtReady_ || !bmpReady_) && smartbox::due(now, lastRetryMs_, config::kSensorRetryMs)) {
        tryInitialize(now);
    }
    smartbox::Sample sample;
    sample.capturedAtMs = now;
    sample.sequence = sequence;
    if (ahtReady_) {
        float t = 0.0F;
        float h = 0.0F;
        const bool ok = aht20::measure(t, h);
        sample.temperatureC = {t, ok};
        sample.humidityRh = {h, ok};
        if (!smartbox::validTemperature(sample.temperatureC) || !smartbox::validHumidity(sample.humidityRh)) {
            ahtReady_ = false; // Retry later, without blocking the main loop forever.
        }
    }
    if (bmpReady_) {
        sample.pressureHpa = {bmp_.readPressure() / 100.0F, true};
        if (!smartbox::validPressure(sample.pressureHpa)) { bmpReady_ = false; }
    }
#if SMARTBOX_BATTERY_ADC
    uint32_t millivolts = 0;
    for (unsigned i = 0; i < device::kAdcSamples; ++i) { millivolts += analogReadMilliVolts(pins::kBatteryAnalog); }
    sample.batteryV = {static_cast<float>(millivolts) / device::kAdcSamples / 1000.0F * device::kBatteryDividerRatio, true};
    // Calibration aid: compare this pin voltage with a multimeter between GPIO35 and GND.
    Serial.printf("# Battery: GPIO35 %u mV -> battery %.2f V\n",
                  static_cast<unsigned>(millivolts / device::kAdcSamples), sample.batteryV.value);
#endif
    return sample;
#endif
}

void SensorService::readGas(smartbox::Sample& sample, bool warmingUp) {
#if SMARTBOX_SIMULATION
    (void)sample; (void)warmingUp; // The simulated sample already contains an example gas value.
#elif SMARTBOX_MQ135
    // Heater on ONLY for this reading (power budget: ~90 s every 60 min).
    // The switch powers only the MQ-135 branch, never the ESP32 itself.
    digitalWrite(pins::kMqHeaterEnable, HIGH);
    delay(device::kMqHeatBeforeReadMs);
    uint32_t sum = 0;
    for (unsigned i = 0; i < device::kAdcSamples; ++i) { sum += analogRead(pins::kMqAnalog); }
    digitalWrite(pins::kMqHeaterEnable, LOW);
    sample.gasAdc = static_cast<uint16_t>(sum / device::kAdcSamples);
    sample.gasValid = sample.gasAdc < 4095U; // 4095 = ADC saturated -> fault
    sample.gasState = sample.gasValid ? smartbox::GasState::RawOnly : smartbox::GasState::Fault;
    if (warmingUp && sample.gasValid) {
        // Still warming up after power-on: show the value, but do not use it.
        Serial.printf("# Gas sensor warming up: raw %u (not used yet)\n", static_cast<unsigned>(sample.gasAdc));
        sample.gasState = smartbox::GasState::Warming;
    }
#else
    (void)sample; (void)warmingUp; // MQ-135 branch is disabled in this build (gas state stays "disabled").
#endif
}
