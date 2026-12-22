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

## 6. Gas warm-up protection and "gas rising" rule (new firmware, commit dfddf23)

MQ-135 powered for ~45 min before the test (value had settled at about 155–160 in clean air).
Profile `esp32-bench-gas` with a 2 min warm-up (`SMARTBOX_MQ_WARMUP_MIN=2`), board reset at 0 s.

| Time | Result |
|---|---|
| 0–2 min | Gas readings printed as `# Gas sensor warming up: raw 154` and marked `warming`: not learned, not used |
| 2:19–3:05 | Normal level learned from 3 clean-air readings (150, 176, 159) → baseline 162 |
| 3:05–5:00 | Clean air 150–155; baseline follows slowly (162 → 157); no warning |
| 5:22 | Cologne near the sensor: raw 1056 (6.7 × baseline) – first high reading, no warning yet |
| 5:45 | 2nd high reading in a row (1005) → **alarm_mask 18** (gas rising + too warm) |
| 6:07–7:18 | Warning stays on (399–1307); baseline frozen at 157 |
| Button presses | Display "! GAS RISING + MORE", button readings with alarm_mask 18 |

Result: the warm-up protection works on the board, and the "gas rising" rule raises the warning
after 2 high gas readings in a row, with a baseline learned in clean air.

## 7. Heater switch (GPIO25), first test – profile esp32-heater-test

Circuit (Sefa Bahçeci): GPIO25 → 1k → BC547 → 330 → BC327 (PNP high-side switch on the MQ-135
module's 5 V), 10k pull-down at the input and 10k base pull-up on the BC327. Circuit now built
into the printed enclosure. Program: heater OFF 30 s → ON 180 s → OFF 60 s → ON …, MQ-135 every 5 s.

| Phase | MQ-135 value (raw ADC / pin voltage) |
|---|---|
| OFF (first 30 s) | 0 / ADC floor (~142 mV): no output → the switch cuts the module supply |
| ON, 5–10 s | 1174–1256: big start-up peak |
| ON, 30 s | 511 |
| ON, 60 s | 376 |
| **ON, 90 s** (planned heating time) | **331** |
| ON, 175 s | 273, still falling slowly |
| OFF (60 s) | 0 again |
| ON again after only 60 s off | peak only 518 at 10 s, 437 at 20 s: the sensor was still warm |

Results: the switch turns the MQ-135 on and off cleanly. After 90 s of heating the value is still
about twice the settled value measured with the sensor always powered (~155–160), and still falling.
Open questions for the next test: is the value after 90 s **repeatable** when the sensor has cooled
down for a long time (like the real 60 min cycle), and is a longer heating time needed?
The gas rule compares with the box's own learned level, so a repeatable value may be enough.

## 7b. Heater repeatability – profile esp32-heater-repeat (evening, at home)

Same circuit. Heater OFF 30 s, then 4 × (ON 90 s, OFF 15 min); MQ-135 every 5 s; clean room air.

| Heating | Peak | 30 s | 60 s | **end (85–88 s)** |
|---|---|---|---|---|
| 1 (first after a long time without power) | 1535 | 914 | 627 | **542** |
| 2 (after 15 min off) | 1280 | 698 | 530 | **474** |
| 3 | 1228 | 625 | 476 | **437** |
| 4 | 1207 | 594 | 473 | **421** |

Result: after the first heating, the value at the end of the 90 s heating is repeatable within
about ±7 % (mean ~444), slowly falling while the sensor conditions after storage. This is well
below the gas rule's limits (warning at +30 %, clear at +20 % of the learned level), and the
learned level follows slow changes. The first, higher reading after power-up is ignored by the
warm-up protection. **Decision: keep 90 s of heating per gas reading** (power budget unchanged).

## 7c. Accelerated full-system test – profile esp32-box-fast (21:17–22:22, at home)

The box firmware with all parts together: heater switch (90 s per gas reading), gas rule with
warm-up protection, MQTT over the phone hotspot. Only the times are shorter: wake-up every 150 s
(real: 30 min), gas every 2nd wake-up, 5 min warm-up (real: 30 min). Board on USB, no battery.

| Time | Gas (raw / learned level / alarm_mask) | Event |
|---|---|---|
| 21:18 | 407 → marked `warming`, not used | warm-up protection |
| 21:25–21:39 | 383, 366, 360 → learned level **370** | clean air |
| 21:40 | | cologne tissue placed 3–4 cm from the sensor |
| 21:46 | **1552** / 370 / 2 | 1st high reading: no warning yet |
| 21:52 | **1416** / 370 / **18** | 2nd high reading in a row → **gas warning**; display "! GAS RISING + MORE" |
| 21:53 | | tissue removed |
| 21:59–22:19 | 1062 → 778 → 533 → 453 / 370 (frozen) / 18 | slow recovery; warning still on (clear level 444) |

Communication: 20 timer wake-ups + 1 button press; **14 messages published with PUBACK**.
From about 21:25 to 21:43 the phone hotspot lost its internet connection and then switched itself
off (no client while the box sleeps): 4 × "MQTT connect failed" and 2 × "no Wi-Fi after 15 s".
The box gave up after its time limits and went back to sleep each time, and every send after
the hotspot was switched on again succeeded (Wi-Fi in 0.15–0.25 s). Readings taken during the
outage were not sent later (the firmware does not store unsent readings). Lesson for the demo:
switch off the hotspot's automatic turn-off and keep mobile data on.

## 8. Temperature accuracy (T3, requirement P1) – inconclusive

Profile `esp32-bench` (MQ-135 heater off via the switch). Reference: infrared (IR) thermometer
with laser pointer, held in the hand and pointed near the AHT20 + BMP280 module; room ~22–24 °C.

| Time | Box (AHT20, mean of the readings ±15 s) | IR thermometer | Difference |
|---|---|---|---|
| 16:15 | 22.71 °C | 24.5 °C | −1.79 |
| 16:16 | 22.72 °C | 24.6 °C | −1.88 |
| 16:17 | 22.71 °C | 24.3 °C | −1.59 |
| 16:18 | 22.74 °C | 24.3 °C | −1.56 |
| 16:19 | 22.71 °C | 24.3 °C | −1.59 |
| 16:20 | 22.68 °C | 24.4 °C | −1.72 |
| **Mean** | | | **−1.69 °C** |

The box reading was very stable (22.65–22.74 °C over 5 min); the IR readings varied by 0.3 °C.
**Result: in the comparison with the IR thermometer the difference was −1.7 °C, but the IR
thermometer's own accuracy is lower than the target, so the result is not conclusive.**
An IR thermometer measures the surface it points at (calibrated for matt black surfaces), not the
air, and typical models are accurate to about ±1–2 °C; it was also held in the hand. Its distance-
to-spot ratio is 30:1 (label: 24 mm spot at 300 mm), so the measured spot was larger than the
14.5 mm sensor module and included the table, wires and board around it. Proving the
±0.5 °C target needs a contact/probe thermometer accurate to ±0.2 °C or better.

## Not tested yet

Battery measurement (GPIO35), button reading sent over MQTT, Wi-Fi from the closed enclosure.
