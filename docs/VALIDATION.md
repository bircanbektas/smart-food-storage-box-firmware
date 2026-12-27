# Validation record — v0.2.0-dev (30.11.2026)

> **Note (27.12.2026):** this is the first validation record, written before any hardware test.
> Later hardware and field tests are in `validation/` (bench tests 01.12, 11.12 and 22.12,
> end-to-end test 23.12, overnight test 23./24.12, battery and enclosure test 26.12, home
> refrigerator test 26./27.12). The PC tests now count 62/62 (`python tools/test_native.py`).

**Date:** 30.11.2026. This record only covers software and build checks.
No test with a physical ESP32, sensors, battery, OLED, deep-sleep current or Wi-Fi was **done** yet.

## Checks run

| Check | Result | Evidence |
|---|---|---|
| Unit tests of the core C++ code | 37/37 passed | `validation/native-tests.log` |
| Sample data scenario (end to end) | 32 JSON lines valid; 14 expected readings/states correct | Same log |
| Build guards | Unconfirmed MQ-135 and Wi-Fi demo + MQ-135 combination rejected | Same log |
| Tests catch errors | With the counting rule broken on purpose, 13 tests failed | Manual check (copy not kept) |
| ESP32 profile builds | 3/3 passed, no compiler warnings in the project code | `validation/esp32-build-summary.txt` |

The unit tests ran with `-std=c++17 -Wall -Wextra -Werror -pedantic`, using `zig c++` from the
`ziglang` Python package. The AddressSanitizer / UndefinedBehaviorSanitizer run of v0.1 was
**not repeated** for v0.2; `validation/sanitizer-tests.log` belongs to v0.1.

Test coverage: settings validation (reading count cannot be 0), a single exceedance is ignored,
warning on the 2nd reading, cleared after 2 normal readings, hysteresis, interrupted recovery,
1- and 3-reading settings, several warnings at once, an active warning kept during a sensor
fault, a fault resetting the counter, stale data (Wi-Fi demo), counter overflow, save/restore
for deep sleep, cleared RTC memory, `null` values in JSON, short buffer, the "not measured this
cycle" gas state and labelling of sample data.

## ESP32 build output

PlatformIO Core 6.1.18, espressif32 6.12.0, Arduino-ESP32 2.0.17, board `esp32dev`.
Memory figures are compiler reports, not runtime measurements.

| Profile | Result | Static RAM (bytes) | Flash (bytes) |
|---|---|---:|---:|
| esp32-sim | Passed | 23,240 | 302,701 |
| esp32-hardware | Passed | 23,672 | 333,837 |
| esp32-wifi-demo | Passed | 45,560 | 785,005 |

Because Wi-Fi and the web server are no longer built into the normal profiles, memory use is
about half of v0.1. Wi-Fi comes back when MQTT is added.

## Physical validation plan

| Experiment | Expected behaviour / measurement |
|---|---|
| ESP32 only, `esp32-sim` | Wake-up every 10 s; `Wake-up #` must go up (RTC memory); the 16-reading scenario must match the table in the README |
| AHT20 + BMP280 connected | I2C addresses 0x38 and 0x76/0x77; plausible values at room conditions |
| AHT20 disconnected | `sensor_fault` on the next wake-up; no fake 0 °C |
| BMP280 disconnected | Pressure `null`; temperature/humidity monitoring continues |
| OLED | On for ~10 s after each reading, then off; address 0x3C |
| Warning rule (real sensor) | Warming the sensor raises a warning on the 2nd reading; cooling clears it on the 2nd normal reading |
| Deep-sleep current | Current asleep and awake including board, regulator, USB chip and modules; battery-life calculation |
| MQ-135 | Heater pin LOW at power-up and in sleep (pull-down), 90 s heating, divider voltage, signal stability |
| Battery ADC | Compare the divider voltage with a multimeter |
| Temperature/humidity against a reference | Record the deviation (target ±0.5 °C, ±3 % RH) |
| Condensation and enclosure | Sensor air path, sealing, effect of the heater on the AHT20 |

Battery life, sensor accuracy and the spoilage detection rate are not proven by these checks.
