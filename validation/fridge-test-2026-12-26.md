# Home refrigerator test — 26/27.12.2026

## Setup

- Box closed (lid on, electronics module in place), powered from the battery (2 × 21700 in
  parallel → J5019 boost 5.135 V → VIN). No USB.
- Firmware 0.3.0-dev, profile `esp32-box-fast-battery`: a reading every 150 s, gas on every
  2nd wake, gas warm-up window 5 min, battery voltage on GPIO35 (ratio 1.96).
- Network: phone hotspot, MQTT (EMQX, TLS, QoS 1) → Railway backend → web app.
- Placed in a home refrigerator at about **22:32** on 26.12 (last room reading 22:32:18, button
  press 22:32:38); taken out at about **00:03** on 27.12 (button presses 00:03:18–00:04:18).
  About 1 h 30 min in the fridge.

## Readings (web app, History > List)

| Time | Temp | Hum | Gas | Status |
|---|---|---|---|---|
| 22:16:19 – 22:32:18 | 23.3–23.5 °C | 54–55 % | rising: no | Too warm (room, before the test) |
| 22:32:38 | 23.3 °C | 54.0 % | -- | Too warm (button press, box placed in fridge) |
| 22:36:21 | 21.7 °C | 53.4 % | rising: no | Too warm |
| 22:38:55 | 17.9 °C | 55.8 % | -- | Too warm |
| 22:42:57 | 15.9 °C | 57.0 % | rising: no | Too warm |
| 22:45:29 | 14.0 °C | 58.8 % | -- | Too warm |
| 22:49:30 | 12.9 °C | 59.3 % | rising: no | Too warm |
| 22:52:02 | 12.2 °C | 60.8 % | -- | Too warm |
| 22:56:03 | 11.6 °C | 60.7 % | rising: no | Too warm |
| 22:58:35 | 11.2 °C | 61.7 % | -- | Too warm |
| 23:02:37 | 10.7 °C | 61.7 % | rising: no | Too warm |
| 23:05:09 | 10.4 °C | 62.7 % | -- | Too warm |
| 23:09:10 | 10.0 °C | 62.6 % | rising: no | Too warm |
| 23:11:42 | 9.9 °C | 63.6 % | -- | Too warm |
| 23:15:44 | 9.6 °C | 63.5 % | rising: no | Too warm |
| 23:18:16 | 9.6 °C | 64.6 % | -- | Too warm |
| 23:22:21 | 9.3 °C | 64.3 % | rising: no | Too warm |
| 23:24:53 | 9.3 °C | 65.4 % | -- | Too warm |
| 23:28:54 | 9.1 °C | 65.1 % | rising: no | Too warm |
| 23:31:28 | 9.0 °C | 66.2 % | -- | Too warm |
| 23:35:29 | 8.5 °C | 66.0 % | rising: no | Too warm |
| 23:38:02 | 8.3 °C | 67.5 % | -- | Too warm |
| 23:42:04 | 8.0 °C | 67.2 % | rising: no | Too warm |
| 23:44:36 | 8.0 °C | 68.6 % | -- | Too warm |
| 23:48:37 | 7.7 °C | 68.0 % | rising: no | Too warm |
| 23:51:09 | 7.6 °C | 69.1 % | -- | Too warm |
| 23:55:11 | 7.3 °C | 68.6 % | rising: no | Too warm (1st reading ≤ 7.5 °C) |
| 23:57:43 | 7.3 °C | 69.6 % | -- | **Normal** (2nd reading ≤ 7.5 °C) |
| 00:01:46 | 7.0 °C | 69.1 % | rising: no | Normal |
| 00:03:18 – 00:04:18 | 7.0 → 7.5 °C | 70.8–71.8 % | -- | Normal (5 button presses, box taken out) |
| 00:08:20 | 10.0 °C | 73.7 % | rising: no | Normal (1st reading above 8 °C; home screen "Monitoring") |

Battery voltage (web app): 3.39 V at the start, 3.34 V at about 23:38, **3.30 V** after taking
the box out.

Before the test (22:25:40 → 22:26:31, 51 s) there was one more button reading at room temperature.

## Results

1. **No reading was lost inside the fridge.** From 22:36:21 to 00:01:46 there are **27 timer
   readings** with no gap. The intervals alternate between about 152 s (temperature only) and
   about 241 s (with gas: the MQ-135 heater runs 90 s first). Average cycle ≈ 196 s, so
   85.4 min / 196 s ≈ 27 readings were expected. Wi-Fi reaches the box through the closed
   refrigerator.
2. **The temperature warning behaves as designed.** "Too warm" stayed on at 8.0, 7.7 and 7.6 °C.
   The first reading at or below 7.5 °C (23:55:11) kept it on; the second one (23:57:43) cleared it.
   After taking the box out, the first reading above 8 °C (00:08:20) did not raise it yet
   ("Monitoring"). This is the rule in `SmartBoxCore.cpp`: raise above 8.0 °C, clear at
   ≤ 8.0 − 0.5 °C, each after 2 readings in a row. It matches the native test "hysteresis
   prevents early clear".
3. **The box cools slowly.** Room 23.4 °C → 7.0 °C in about 1 h 30 min; it fell fast at first
   (−5.5 °C in the first 10 min) and then about 0.5 °C per 10 min. The closed box insulates
   the sensor and the electronics add a little heat. The fridge air temperature was not
   measured with a reference thermometer.
4. **Humidity rises in the cold**, 54 % → 70 %, as expected; no humidity warning.
5. **Battery in the cold:** 3.39 → 3.30 V over the test (fast profile). It stayed well above
   the 3.2 V stop level.
6. **Gas:** every gas reading in the test says "rising: no". The relative gas level dropped in
   the cold (24 h chart); the MQ-135 output depends on temperature and humidity.
7. **Button:** works in the cold and on battery; each press sent a reading (00:03:18–00:04:18).

## After the test: charging

- Charged with a phone charger, lid open, box running. The voltage rose 3.30 → 3.41 V within
  minutes, and the next morning the app showed **4.07 V** (about 90 % with the first,
  linear estimate; about 85 % with the SOC–OCV table the app uses since 27.12). The box kept sending
  readings while charging. Charging while running is confirmed.
- The app's percentage is an estimate from voltage. While charging, the voltage reads higher
  than at rest.

## Open points

- Check for a false "gas rising" warning after the box warmed back to room temperature (the
  baseline follows the low cold readings slowly).
- No reference thermometer in the fridge, so the ±0.5 °C accuracy was not checked here.
- Battery cells: Molicel 21700, 4000 mAh each, 2 in parallel (about 8000 mAh). Battery life is
  only estimated (about 2 weeks with the power budget of about 530 mAh/day), not measured.
