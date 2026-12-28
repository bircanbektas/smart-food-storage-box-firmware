# Changelog

## v0.2 (in progress) – adapted to the Team 27 design decisions

v0.1.0 was prepared with support from an external mechatronics engineer who did not
know all team decisions. v0.2 is the embedded team's (Bircan Bektaş, Muhammet Egehan
Kırmızı) adaptation of it to the decisions in the Week 3 and Week 4 reports.

### Step 2 – configuration (30.11.2026)
- Push button removed (Week 4 meeting decision): `pins::kButton`, the debounce
  setting and the button handling in `main.cpp` were deleted.
- MQ-135 heater switch moved from GPIO27 to **GPIO25** (Week 4 pin assignment).
- MQ-135 heating: the 48 h warm-up on every boot was replaced by **90 s of heating
  before each gas reading** (power budget). The one-time burn-in of a new sensor
  (> 48 h, Winsen manual) is done on the bench before use.
- OLED on-time changed from 15 s to **10 s** after each measurement.
- New deep-sleep settings added: wake every **30 min**, gas reading on every
  **2nd** wake (= 60 min). They are used from step 3.

### Step 3 – deep-sleep cycle (30.11.2026)
- `main.cpp` rewritten: one measurement cycle per wake-up, then deep sleep:
  wake → read temperature/humidity/pressure → gas on every 2nd wake →
  evaluate → OLED ~10 s → JSON line on USB serial → deep sleep.
- Wake-up counter kept in RTC memory (`RTC_DATA_ATTR`), also used as the
  message sequence number.
- MQ-135: heater turned on only inside `SensorService::readGas()` (90 s),
  then off. New gas state `not_measured_this_cycle` on wake-ups without gas.
- Simulation profile sleeps 10 s instead of 30 min so the cycle can be watched.
- Light-sleep profile (`esp32-lowpower`) removed; deep sleep replaces it.
- The local HTTP API stays only in the `esp32-wifi-demo` profile (awake, simulated
  data, not battery friendly). MQ-135 is blocked in that profile.
- Firmware version `0.2.0-dev`.
- Builds (PlatformIO 6.1.18, espressif32 6.12.0): esp32-sim, esp32-hardware,
  esp32-wifi-demo all SUCCESS, no warnings in project code.
  RAM/Flash: sim 23,264 / 302,497 B; hardware 23,696 / 333,569 B (Wi-Fi and the
  web server are no longer linked in the normal profiles).
- Known limit until step 4: the time-based alarm rule needs several readings in
  one wake-up, so in the deep-sleep cycle it does not raise warnings yet.

### Step 4 – warnings after N readings in a row + simulation scenario (30.11.2026)
- Warning rule changed from "limit exceeded for 15 s" to **"2 readings in a row"**
  (team decision). Clearing also needs **2 normal readings in a row**; the
  hysteresis margin (0.5 °C, 3 %RH) is kept. Both numbers are in
  `config/AppConfig.h` (`readingsToRaise`, `readingsToClear`) and can be changed.
- `Monitor::ingest()` now evaluates each NEW reading once; `tick()` only updates
  the status (also stale data in the Wi-Fi demo loop).
- Alarm counters are saved in RTC memory before deep sleep
  (`Monitor::memory()` / `restore()`, `RTC_DATA_ATTR savedAlarms` in `main.cpp`).
- A missing reading breaks a streak but never clears an active warning.
- Simulation scenario now advances by reading (16-step cycle): single spike
  ignored, warning on the 2nd hot reading, sensor fault, humidity warning.
- Unused button (`DebouncedButton`) and warm-up (`WarmupGate`) classes removed
  with their tests.
- Tests rewritten for the new rule: **37/37 unit tests pass**, end-to-end scenario
  (32 readings, 14 checked states) and compile-time guards pass
  (`validation/native-tests.log`; compiler: zig c++ via the `ziglang` Python
  package). A deliberate bug in the counting rule made 13 tests fail, so the
  tests do detect errors. Sanitizer tests of v0.1 were not repeated.
- ESP32 builds: esp32-sim, esp32-hardware, esp32-wifi-demo all SUCCESS, no
  warnings (`validation/esp32-build-summary.txt`).

### Step 5 – documentation (30.11.2026)
- `README.md` rewritten for v0.2: deep-sleep cycle, profiles, expected serial
  output, settings table (incl. "2 readings in a row"), 16-step demo scenario,
  how to run the PC tests on Windows (zig), limits of this version.
- `docs/ARCHITECTURE.md`: deep-sleep flow, RTC variables, counting rule, updated
  requirement table (R05 = alarm state survives deep sleep).
- `docs/HARDWARE.md`: no button, heater switch GPIO25 with external pull-down,
  heating 90 s per gas reading, container food-grade PP (corrected 01.12.2026: the team uses a glass container).
- `docs/API.md`: `not_measured_this_cycle` gas state, `sequence` = wake counter,
  example taken from the real PC scenario output.
- `docs/VALIDATION.md`: v0.2 results and the physical test plan.
- `docs/REFERENCES.md`: Week 3–4 reports and power budget added as inputs.
- MQ-135 burn-in wording corrected to the manufacturer's "> 48 h".
- `MANIFEST.sha256` regenerated for the v0.2 files.

### Battery divider values (01.12.2026)
- Team choice: battery (+) → 220 kΩ → GPIO35 → 120 kΩ → GND. `kBatteryDividerRatio`
  changed from 3.2 (220k/100k) to (220 + 120) / 120 = 2.833; HARDWARE.md updated.

### First hardware test (01.12.2026)
- `esp32-sim` uploaded to a real ESP32-WROOM-32 DevKit (CP2102, COM5): the deep-sleep
  cycle, the RTC wake-up counter, the alarm state over deep sleep and the gas
  schedule all behaved as designed (`validation/hardware-test-2026-12-01.md`).
- New profile `esp32-bench`: real sensors and OLED, but 10 s sleep (`SMARTBOX_BENCH`).

### Bench test with real sensors + robustness fixes (01.12.2026)
- First real readings (AHT20 + BMP280, `esp32-bench`): ~22 °C, ~40 %RH, ~1014 hPa;
  the "2 readings in a row" rule raised the high-temperature warning (room > 8 °C).
- Problem found: I2C transfers sometimes failed (Arduino-ESP32 "Error 263" timeouts,
  first transfer after `Wire.begin()` NACKed) and the Adafruit AHTX0 library then
  waited **forever** in `while (getStatus() & BUSY)`, so the board never slept.
  Diagnosis with small test programs: lines idle high, devices at 0x38/0x77/0x3C,
  status/calibration reads OK, failures mostly right after a data write; after the
  wiring was re-checked the hardware I2C driver worked. A loosely connected module
  on the bus is the most likely cause; the firmware must survive it anyway.
- New `src/Aht20.*`: own AHT20 driver (datasheet sequence, 0xBE init if not
  calibrated, 80 ms measurement, max. 5 busy polls, CRC-8 check). Every wait is
  bounded; on failure the reading is marked invalid -> `sensor_fault`, then sleep.
  Adafruit AHTX0 (and its SH110X dependency) removed from `lib_deps`.
- `main.cpp`: `startI2c()` = bus recovery (9 SCL pulses + STOP) before
  `Wire.begin()`, then one warm-up transfer to each known address.
- `DisplayService`: the OLED address is probed first, because
  `Adafruit_SSD1306::begin()` reports success even without a display (the board
  stayed awake 10 s for a missing OLED).
- MQ-135 disabled in the build: gas state is now `disabled` on every wake-up.
- Builds: esp32-sim, esp32-hardware, esp32-bench, esp32-wifi-demo SUCCESS, no warnings.
  On the board: real readings every ~10 s; with no answer at 0x3C the cycle no
  longer waits for the display.

### User-friendly OLED for the 0.91" display (01.12.2026)
- Display size is a setting (`kOledWidth`, `kOledHeight`); bench display = 0.91" 128x32.
- New layout: line 1 big temperature and humidity ("21.6C  37%"), line 2 status in
  plain words ("Status: OK", "! TOO WARM", "! TOO WARM + HUMID", "! SENSOR ERROR"),
  line 3 gas ("Gas: off / - / 812 / error") and "DEMO" for simulated data.
- Bench: the OLED only worked with VCC = 5 V (VIN); without supply it disturbed the I2C bus
  (phantom powering). Details in `docs/HARDWARE.md` and `validation/hardware-test-2026-12-01.md`.

### Optional push button (01.12.2026, bench test)
- `SMARTBOX_BUTTON` (default 0; on in `esp32-bench-gas`): button between GPIO33 (RTC pin,
  internal pull-up) and GND. The button wakes the ESP32 from deep sleep (ext0 wake-up).
- Button wake-up = instant check: read sensors, show the OLED ~10 s, print JSON. The extra
  reading is NOT counted for the "2 readings in a row" rule and the gas heater is not used.
- After a button wake-up the board sleeps only the rest of the period (system clock keeps
  running in deep sleep; `nextScheduledUs` in RTC memory), so the 30 min schedule stays.
- With the button enabled the OLED is shown only on a button press (saves battery);
  without it, after every measurement (Week 4 decision).
- Bench: press at 30.3 s woke the board at once, OLED shown, sequence unchanged (6),
  then "Deep sleep for 1 s" and the regular wake-up #7 followed. Presses while the board
  is awake are not detected (only during sleep).
- The team decided in Week 4 not to use a button; this is a bench option until the team
  confirms or rejects it.

### Button is back (team decision, 01.12.2026)
- `SMARTBOX_BUTTON` is now **1 by default** in all profiles; README, HARDWARE (pin table)
  and ARCHITECTURE updated. BOM needs a button line again.
- Heater switch and battery measurement: planned for next week (Week 6).

### Step 6 – MQTT sending (01.12.2026, backend format v0.2)
- Backend team (Mert Erden, Umut Varol) answered with format v0.2: same JSON plus
  `device_id` and `trigger`; topic `p11/box/{device_id}/telemetry`, QoS 1, not retained,
  wait for PUBACK; Fresh/Caution/At risk and battery % are calculated by the backend.
- `SmartBoxCore`: `MessageInfo` + new `writeTelemetry()` overload adds `"device_id"` and
  `"trigger"` after `firmware_version`; `validDeviceId()` checks the backend rule (1–64
  letters, digits, `_`, `-`). Invalid ID or trigger -> no message (fails closed).
- New `src/MqttService.*`: Wi-Fi on -> MQTT connect (TLS with the broker's CA certificate,
  or plain TCP for a local test broker) -> publish QoS 1 -> PUBACK -> disconnect -> Wi-Fi
  off. Every wait is bounded (Wi-Fi 15 s, broker 5 s), so a missing network never keeps
  the box awake. Library: `256dpi/MQTT@2.5.2` (publish waits for PUBACK).
- Device ID = `p11-box-` + Wi-Fi MAC address (stable across resets).
- `main.cpp`: timer wake-ups send `trigger: "timer"`, button wake-ups `"button"`. The USB
  serial line is now exactly the MQTT payload.
- Credentials only in `config/secrets.h` (gitignored); `secrets.example.h` lists the fields.
- New profile `esp32-bench-mqtt` (bench sensors + MQTT, 60 s sleep); `SMARTBOX_MQTT`
  (default 0) and `SMARTBOX_SLEEP_SECONDS` settings.
- Tests: **42/42** (5 new for the MQTT JSON), end-to-end scenario and guards pass. All 6
  profiles build without warnings; with a filled `secrets.h` esp32-bench-mqtt uses
  RAM 46,612 B / Flash 937,313 B (71.5 %, Wi-Fi + TLS).
- Not yet done: test with the real remote broker (address/credentials pending from the
  backend team); no retry or local storage if a send fails.

## v0.3 (in progress) – Week 6 tasks

### Step 7 – "gas rising" rule with a moving baseline (06.12.2026)
- The MQ-135 raw value means little on its own (every sensor and box differs), so each
  box learns its own normal level: the first **3 gas readings** (~3 h) build a baseline
  (average); afterwards the baseline follows slow changes as a moving average
  (`baseline += 1/8 × (raw − baseline)`).
- Warning **GasRising** (`alarm_mask` bit **16**) when raw > baseline **+30 %** on **2 gas
  readings in a row** (~2 h); clears after 2 readings ≤ **+20 %** (hysteresis). Bench: alcohol
  gave ~+40 %.
- The baseline is **frozen** while gas is high, so spoilage gas never becomes "normal".
  Rough limit: a steady rise slower than ~3.5 % per reading is followed, not flagged.
- Skipped gas wake-ups keep the streak; a gas fault breaks it; saturated (4095) or 0 ADC is
  not a measurement. Baseline + learn counter are saved in RTC memory (`MonitorMemory`);
  a damaged value makes the box learn again.
- JSON: new `gas.baseline_adc` (number, `null` while learning). OLED: "! GAS RISING".
- Settings in `config/AppConfig.h` (`kLimits`, last 4 values). Firmware version **0.3.0-dev**.
- Tests: **56/56** (14 new gas tests), end-to-end scenario and guards pass; all 6 profiles
  build without warnings.
- To validate on the bench: `esp32-bench-gas` (10 s cycle, heater always on): 3 readings to
  learn, then alcohol near the sensor -> "! GAS RISING" after 2 gas readings.

### Step 8 – bench fixes and gas warm-up (22.12.2026, Week 8)
- OLED: after initialising, the display is now cleared and switched OFF; it is switched on
  only after the values are drawn (button press). Before, every timer wake-up left the
  panel on with random pixels ("QR code" noise) – found on the bench.
- Gas warm-up: during the first `kGasWarmupMinutes` (30) after power-on, gas readings are
  marked `warming` (value only printed on the serial port): not learned as the normal level
  and not used for the warning. Bench test: right after power-up the MQ-135 gave 1360 and
  was still ~400 after 18 min (clean air ~70); a baseline learned in this time was ~1450, so
  alcohol (1446) gave no warning. Override per profile with `SMARTBOX_MQ_WARMUP_MIN`.
  **The backend must accept `gas.state = "warming"`** (agreed format change, Week 8).
- New profile `esp32-fridge-test`: real sensors, OLED, MQ-135 and MQTT with the normal
  30 min cycle (refrigerator / food test, Week 8 test plan).
- Tests: **57/57** (new: warm-up readings are not learned); all 7 profiles build without warnings.
- Lab records: `validation/hardware-test-2026-12-11.md`, `validation/hardware-test-2026-12-22.md`,
  test plan `validation/test-plan-week8.md`.

### Step 9 – offline queue (27.12.2026)
- Finding (second fridge test, 27.12): with the phone hotspot out of range, about 14 min of
  readings were lost, because a reading that could not be sent was simply dropped.
- New `lib/SmartBoxCore/src/OfflineQueue.h`: a reading that gets no PUBACK (no Wi-Fi, no broker)
  is stored in RTC memory (kept in deep sleep, 6 readings, 3.7 KB; when full the oldest is
  dropped). At the next connection the stored readings are sent first, oldest first, then the
  new one, all in one broker session (`MqttService::sendWithQueue`).
- A stored message keeps its JSON; only `sample_age_ms` is rewritten to the real age at send
  time. **The backend must compute measured_at = received_at − sample_age_ms** and sort by it.
- Limits: a reset or power loss empties the queue; a message whose PUBACK is lost may arrive twice.
- Tests: **62/62** (new: queue order, full queue, too-long message, age rewrite, longest real message fits);
  all profiles build.
- **Status: not uploaded to the box yet.** The box still runs the previous firmware (fast +
  battery profile). Before uploading: test on the real board (switch the hotspot off for a few
  minutes, check that the readings arrive afterwards) and the backend change above.

### Step 10 – battery level on the OLED (28.12.2026)
- Bottom right of the display: battery level, e.g. `Bat 75%` (only with `SMARTBOX_BATTERY_ADC=1`).
  It is estimated from the voltage with a typical Li-ion SOC-OCV table in 5 % steps
  (`lib/SmartBoxCore/src/BatteryPercent.h`); it reads too high while charging. The JSON is
  unchanged (`battery_v` only).
- Tests: **63/63**. Checked on the real box: 3.99 V, level shown on the display, reading sent (PUBACK).
- **On the box for the demo:** the firmware from the refrigerator test plus this display change.
  The offline queue (step 9) is still not on the box.

### Next steps
- End-to-end test with the remote broker: ESP32 → broker (Umut) → REST API (Mert) → app (Ibrahim).
- Then enable `SMARTBOX_MQTT` in `esp32-hardware` (30 min cycle).
