#include "Aht20.h"
#include <Arduino.h>
#include <Wire.h>
#include "DeviceConfig.h"

namespace aht20 {
namespace {
constexpr uint8_t kStatusBusy = 0x80;       // bit 7: measurement in progress
constexpr uint8_t kStatusCalibrated = 0x18; // bits 3-4 must be set after initialization
constexpr int kProbeTries = 3;
constexpr int kBusyPolls = 5;

bool write(const uint8_t* data, size_t length) {
    Wire.beginTransmission(device::kAhtAddress);
    Wire.write(data, length);
    return Wire.endTransmission() == 0; // 0 = the sensor acknowledged every byte
}

bool read(uint8_t* data, size_t length) {
    if (Wire.requestFrom(device::kAhtAddress, static_cast<uint8_t>(length)) != length) { return false; }
    for (size_t i = 0; i < length; ++i) { data[i] = static_cast<uint8_t>(Wire.read()); }
    return true;
}

// CRC-8 from the datasheet: polynomial 0x31, start value 0xFF.
uint8_t crc8(const uint8_t* data, size_t length) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) { crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31) : static_cast<uint8_t>(crc << 1); }
    }
    return crc;
}
} // namespace

bool begin() {
    // The first I2C transfer after power-up / Wire.begin() sometimes fails,
    // so we try a few times before giving up (bench test 01.12.2026).
    bool answered = false;
    for (int i = 0; i < kProbeTries && !answered; ++i) {
        Wire.beginTransmission(device::kAhtAddress);
        answered = Wire.endTransmission() == 0;
        if (!answered) { delay(10); }
    }
    if (!answered) { return false; }
    uint8_t status = 0;
    if (!read(&status, 1)) { return false; }
    if ((status & kStatusCalibrated) != kStatusCalibrated) {
        const uint8_t init[3] = {0xBE, 0x08, 0x00}; // AHT20 initialization command
        if (!write(init, 3)) { return false; }
        delay(10);
    }
    return true;
}

bool measure(float& temperatureC, float& humidityRh) {
    const uint8_t trigger[3] = {0xAC, 0x33, 0x00}; // "start measurement"
    if (!write(trigger, 3)) { return false; }
    uint8_t d[7] = {0};
    for (int poll = 0; poll < kBusyPolls; ++poll) {
        delay(poll == 0 ? 80 : 20);                // datasheet: measurement takes ~80 ms
        if (!read(d, 7)) { return false; }
        if ((d[0] & kStatusBusy) == 0) { break; }   // ready
    }
    if (d[0] & kStatusBusy) { return false; }       // still busy after ~160 ms -> give up
    if (crc8(d, 6) != d[6]) { return false; }       // corrupted data is never used
    // 20-bit raw values: humidity = d1 d2 d3[7:4], temperature = d3[3:0] d4 d5
    const uint32_t rawH = (static_cast<uint32_t>(d[1]) << 12) | (static_cast<uint32_t>(d[2]) << 4) | (d[3] >> 4);
    const uint32_t rawT = ((static_cast<uint32_t>(d[3]) & 0x0F) << 16) | (static_cast<uint32_t>(d[4]) << 8) | d[5];
    humidityRh = static_cast<float>(rawH) * 100.0F / 1048576.0F;
    temperatureC = static_cast<float>(rawT) * 200.0F / 1048576.0F - 50.0F;
    return true;
}
} // namespace aht20
