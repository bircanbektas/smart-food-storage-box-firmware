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
  before each gas reading** (power budget). The one-time 24–48 h burn-in of a new
  sensor is done on the bench before use.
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

### Next steps
4. Alarm rule based on consecutive readings instead of seconds; counters kept in
   RTC memory during deep sleep. Remove the unused button class and its tests.
5. Simulation mode adapted to the deep-sleep cycle.
6. MQTT publishing (when the backend team's broker is ready).
