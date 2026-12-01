# First hardware test – 01.12.2026

**Board:** ESP32-WROOM-32 DevKit (USB-UART: Silicon Labs CP2102, COM5), USB power only,
no sensors connected. **Firmware:** v0.2.0-dev, profile `esp32-sim` (simulated data,
10 s deep sleep). Upload with PlatformIO 6.1.18 – SUCCESS.

Problems solved before the test: first USB cable was charge-only ("Unknown USB device,
device descriptor request failed"); with a data cable the CP2102 appeared, and the
Silicon Labs CP210x driver had to be installed.

## Result: the deep-sleep cycle works on the real board

| Wake-up | Reset reason | Status | Alarm mask | Temp / RH | Gas | Expected? |
|---:|---|---|---:|---|---|---|
| 1 | POWERON_RESET | monitoring | 0 | 4.0 / 65 | raw_only 800 | yes |
| 2 | DEEPSLEEP_RESET | monitoring | 0 | 4.0 / 65 | not measured | yes |
| 3 | DEEPSLEEP_RESET | monitoring | 0 | 10.0 / 65 | raw_only 800 | yes – single spike ignored |
| 4 | DEEPSLEEP_RESET | monitoring | 0 | 4.0 / 65 | not measured | yes |
| 5 | DEEPSLEEP_RESET | monitoring | 0 | 10.0 / 65 | raw_only 800 | yes – 1st hot reading |
| 6 | (not captured – serial port closed between two recordings) | | | | | |
| 7 | DEEPSLEEP_RESET | condition_warning | 2 | 10.0 / 65 | raw_only 800 | yes – warning kept over deep sleep |
| 8 | DEEPSLEEP_RESET | condition_warning | 2 | 4.0 / 65 | not measured | yes – 1st normal reading |
| 9 | DEEPSLEEP_RESET | monitoring | 0 | 4.0 / 65 | raw_only 800 | yes – cleared after 2 normal readings |
| 10 | DEEPSLEEP_RESET | sensor_fault | 0 | null / 65 | not measured | yes |
| 11 | DEEPSLEEP_RESET | monitoring | 0 | 4.0 / 65 | raw_only 800 | yes |
| 12 | DEEPSLEEP_RESET | monitoring | 0 | 4.0 / 98 | not measured | yes – 1st humid reading |
| 13 | DEEPSLEEP_RESET | condition_warning | 8 | 4.0 / 98 | raw_only 800 | yes – humidity warning |

Confirmed on hardware:
- Wake-up every ~10.2 s (10 s sleep + ~0.2 s start-up and measurement).
- The wake-up counter (`RTC_DATA_ATTR`) survives deep sleep (1, 2, 3, ...).
- The alarm state survives deep sleep (warning raised at wake-up 6, still shown at 7–8).
- Gas reading only on every 2nd wake-up (1, 3, 5, ...); `not_measured_this_cycle` otherwise.
- All JSON lines were valid.

Not tested yet: real sensors, OLED, MQ-135, battery measurement, current consumption.

## Bench test with real sensors and OLED (`esp32-bench`, same day)

| Item | Result |
|---|---|
| AHT20 + BMP280 (3V3, GPIO21/22) | Real readings every ~10 s: ~21.5 °C, ~37–43 %RH, ~1013.8 hPa; values stable and plausible |
| Warning rule on hardware | 1st reading `monitoring`, 2nd reading `condition_warning` / "! TOO WARM" (room ~22 °C > 8 °C limit) |
| OLED 0.91" SSD1306 128x32 (VIN 5 V) | New user-friendly layout shown for ~10 s after each measurement: big "21.6C 37%", "Status: OK" / "! TOO WARM", "Gas: off" — confirmed by the team |
| Missing OLED | Detected by the address probe; the cycle no longer waits 10 s |

### Problems found and solved

1. **Charge-only USB cable** → no COM port ("device descriptor request failed"). Fixed with a data cable.
2. **CP2102 driver missing** → installed (Silicon Labs CP210x).
3. **Firmware hang:** the Adafruit AHTX0 library waits forever when the sensor does not
   answer, so the board never went to sleep. Fixed with our own AHT20 driver with bounded
   waits and CRC check (`src/Aht20.*`) + I2C bus recovery before `Wire.begin()`.
4. **Intermittent I2C errors** ("Error 263", NACKs): diagnosed step by step with small test
   programs (scan, line levels, read types, speeds). Root cause: the OLED had **no supply
   voltage** and was partly powered through the I2C pull-ups ("phantom powering"), which
   disturbed the bus. After the OLED got its supply, all three devices answered reliably.
5. **OLED dark at 3.3 V:** the module only lit up with VCC = 5 V (VIN). SDA/SCL were measured
   (3.26 V, pull-ups on the module's own 3.3 V regulator) before connecting them to the ESP32.
6. **Wrong display size:** the bench OLED is 0.91" (128x32), not 0.96" (128x64) as in the BOM;
   size is now a setting in `DeviceConfig.h`.

## MQ-135 bench test (`esp32-bench-gas`, same day)

Wiring: MQ-135 VCC → VIN (5 V, heater permanently on during the bench test), GND → GND,
AO → 1:2 voltage divider (two equal resistors) → GPIO34; DO not used. Voltage at GPIO34
measured with a multimeter: **1.7 V** (limit 3 V) → safe.

| Moment | Raw ADC (0–4095) | Note |
|---|---:|---|
| 1st reading after power-up | 1635 | heater just started |
| 3rd reading | 1570 | value falls while the sensor warms up |
| clean air after warm-up | ~1440–1470 | baseline |
| cologne on a tissue ~5 cm away | **2074** (peak, read on the OLED) | **≈ +40 %** response |
| while the vapour disperses | 1768 → 1577 | returning towards the baseline |

Gas was read only on odd wake-ups and shown as "Gas: <value>" / "Gas: -" on the OLED, as designed.
Result: sensor, divider, ADC reading, telemetry and display work end to end. The values are raw
and uncalibrated (new sensor, no > 48 h burn-in yet); they show a clear **relative change**, which
supports the planned "gas stable / rising" indication against a baseline.

After the tissue was removed the value kept falling to **1135** (below the earlier "baseline" of
~1450): the new sensor was still warming up and its clean-air value drifts down for hours (reason
for the > 48 h burn-in). Design consequence: a "gas rising" rule must compare against a **moving
baseline** (e.g. the average of recent readings), not a fixed number.

Later check with a multimeter: **0.37 V** at the GPIO34 divider midpoint (raw ADC ~320–340).
This matches the firmware reading, so wiring and ADC are fine. MQ sensors start with a high
output after power-up and settle at a much lower clean-air value once the heater is warm
(1.7 V at the first measurement was the warm-up value).
