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

### Next steps
3. Deep-sleep cycle in `main.cpp` (wake → measure → show → send → sleep).
4. Alarm rule based on consecutive readings instead of seconds; counters kept in
   RTC memory during deep sleep. Remove the unused button class and its tests.
5. Simulation mode adapted to the deep-sleep cycle.
6. MQTT publishing (when the backend team's broker is ready).
