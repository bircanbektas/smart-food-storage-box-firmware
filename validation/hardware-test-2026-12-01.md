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
