# Lab test – 22.12.2026 (firmware 0.3.0-dev, profile esp32-bench)

Embedded team: Bircan Bektaş, Muhammet Egehan Kırmızı. Same bench setup as on 11.12.2026
(ESP32-WROOM-32 DevKit on COM5, AHT20 + BMP280, 0.91" OLED, push button). Powered by USB only.

## 1. Sensors and deep sleep

All readings valid: 21.0–22.6 °C, 51–55 % RH, about 1005 hPa. Wake-up every ~10 s (bench
setting); "too warm" (alarm_mask 2) on the 2nd reading, as expected (room above 8 °C).

## 2. OLED showed random pixels ("QR code" noise) – fixed in the firmware

Cause: on every timer wake-up the display was initialised and left switched ON without
drawing anything, so it showed whatever was in its memory (random after power-up).
Fix (`src/DisplayService.cpp`): after initialising, the display is cleared and switched
OFF; it is switched ON only after the values are drawn (button press). Uploaded and checked.

## 3. Push button (T1, requirement HR6)

| Step | Result |
|---|---|
| First tests | No button wake-up at all (only timer wake-ups) → wiring problem |
| After re-wiring (GPIO33 and GND on diagonal legs of the button) | Each press wakes the board: `# Button pressed`, display shows e.g. "22.5C 51%" / "! TOO WARM" / "Gas: off" for ~10 s, then JSON with `"trigger":"button"` |
| Regular schedule | Unchanged: the next timer wake-up came ~1 s after the button reading (button readings do not shift the schedule and are not counted for warnings) |

2 button presses were recorded in 90 s. A press while the board is already awake (display
on) is not a new wake-up; this is expected.

## 4. Sensor fault (T2, requirement F6)

The SDA wire of the AHT20 + BMP280 module was unplugged on the module side (OLED kept working).

| Step | Result |
|---|---|
| Wire connected (wake-ups 34–40) | `condition_warning`, 22.5 °C, ~50 % RH, 1004.6 hPa |
| Wire unplugged (wake-up 41, first reading) | `sensor_fault`; temperature, humidity and pressure `null` (no false 0 °C); open warning (mask 2) kept |
| Button reading without the sensor | `sensor_fault`, values `null` |
| Wire plugged in again (wake-up 43) | Valid values again at once (22.8 °C, 51 % RH) |

## 5. Gas sensor check (profile esp32-bench-gas)

| Step | Result |
|---|---|
| First readings | `raw_adc` always 0: the MQ-135 had no power (its LED was off). The firmware did not learn 0 as the normal level (0 is ignored for learning). |
| MQ-135 powered again | Very high values right after power-up (1360), falling slowly: about 1050 after 2 min, 500–630 after 4–17 min, 408 after ~18 min (clean air on 11.12: ~70) |
| Alcohol after ~2 min | Raw value rose from 1052 to 1446, but no warning: the normal level had been learned during the warm-up (about 1450), and 1446 is not 30 % above it |

**Finding:** after power-up the MQ-135 gives high values for many minutes, so a normal level
learned in this time is far too high and a real gas increase is missed. The firmware should not
learn the normal level until the sensor has warmed up (for example, mark gas readings as
`warming` during the first minutes after power-up). In the bench profile the sensor is powered
permanently; with the planned heater switch this matters on every reading and must be tested.
The display shows "Gas: -" for button readings, because a button press does not read the gas
sensor (by design, to save energy).

## Not tested yet

Heater switch (GPIO25), battery measurement (GPIO35),
button reading sent over MQTT.
