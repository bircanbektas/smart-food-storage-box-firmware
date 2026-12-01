#pragma once
#include <cstdint>

// Minimal AHT20 temperature/humidity driver (Aosong AHT20 datasheet).
// Written for v0.2 because the Adafruit AHTX0 library can wait forever when the
// sensor does not answer. Here EVERY wait is bounded: if the sensor does not
// answer, the functions return false and the firmware reports sensor_fault.
namespace aht20 {
// Checks that the sensor answers and initializes it (command 0xBE) if its
// "calibrated" bit is not set, for example after power-up.
bool begin();
// Starts one measurement, waits ~80 ms, reads 7 bytes and checks the CRC.
bool measure(float& temperatureC, float& humidityRh);
} // namespace aht20
