# Sources and dependencies

Review date: 30.11.2026. The BOM was a starting assumption; exact supplied part numbers and a
wiring diagram were not available yet (see `docs/HARDWARE.md` for the parts as built). Third-party
source code is not copied into this repository; PlatformIO downloads the pinned versions. Their
licences are kept in their own repositories and must be respected when using or distributing them.

## Project inputs

- For v0.2: the Week 3 and Week 4 progress reports of Team 27 (deep-sleep cycle,
  ESP32-WROOM-32, no button, heater on GPIO25, MQTT decision) and the power budget in the
  `Cost Analysis` file (reading every 30 min, gas every 60 min, 90 s heating).
- `Smart Box BOM.xlsx`: ESP32-WROOM-32 development board, AHT20+BMP280, SSD1306, MQ135,
  2×3000 mAh 18650 and power-management assumptions.
- Project introduction poster: temperature/humidity monitoring, user warnings, about one week of
  battery life and a 50 USD cost target. (The team later set ≥ 2 weeks and ≤ 30 USD, 27.12.2026.)
  These targets are not verified by this firmware.
- Two mechanical layout pictures: a visual reference for the electronics and battery
  compartments; not manufacturing dimensions or an electrical wiring diagram.

## Primary documents

1. Espressif, ESP32-WROOM-32 datasheet:
   https://documentation.espressif.com/esp32-wroom-32_datasheet_en.pdf
2. Arduino-ESP32 ADC API:
   https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html
3. ESP32 sleep modes; difference between light sleep and deep sleep:
   https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/sleep_modes.html
4. ESP-IDF high-resolution timer and light-sleep behaviour:
   https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/esp_timer.html
5. Winsen MQ135 manufacturer manual; 5 V heater, at most 950 mW, first preheating longer than 48 hours:
   https://www.winsen-sensor.com/manual/mq135.html
6. Aosong AHT20 datasheet:
   https://www.aosong.com/userfiles/files/media/Data%20Sheet%20AHT20.pdf

The current version of the API documents may differ from the pinned Arduino 2.0.17; the calls
used in this project are checked by building the targets.

## Pinned tools and libraries

| Dependency | Version | Source |
|---|---|---|
| PlatformIO Core | 6.1.18 | https://github.com/platformio/platformio-core |
| PlatformIO espressif32 | 6.12.0 | https://github.com/platformio/platform-espressif32/releases/tag/v6.12.0 |
| Arduino-ESP32 | 2.0.17; resolved by the platform | https://github.com/espressif/arduino-esp32/releases/tag/2.0.17 |
| Adafruit AHTX0 | 2.0.5 | https://github.com/adafruit/Adafruit_AHTX0 |
| Adafruit BMP280 Library | 2.6.8 | https://github.com/adafruit/Adafruit_BMP280_Library |
| Adafruit SSD1306 | 2.5.15 | https://github.com/adafruit/Adafruit_SSD1306 |
| Adafruit GFX Library | 1.12.1 | https://github.com/adafruit/Adafruit-GFX-Library |
| Adafruit BusIO | 1.17.2 | https://github.com/adafruit/Adafruit_BusIO |
| Adafruit Unified Sensor | 1.1.15 | https://github.com/adafruit/Adafruit_Sensor |
| Adafruit SH110X | 2.1.12 | https://github.com/adafruit/Adafruit_SH110x |

SH110X is pinned separately because the AHTX0 package declares it as a transitive dependency;
the display driver on the device is SSD1306. Pinning versions is not a claim of "latest version";
it gives a reproducible baseline.
