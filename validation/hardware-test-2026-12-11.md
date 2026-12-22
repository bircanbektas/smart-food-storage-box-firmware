# Lab test – 11.12.2026 (firmware 0.3.0-dev)

Embedded team: Bircan Bektaş, Muhammet Egehan Kırmızı. Board: ESP32-WROOM-32 DevKit (COM5),
AHT20 + BMP280, 0.91" OLED, MQ-135 (VIN, 1:2 divider to GPIO34). Room about 20–22 °C.

## 1. Sensors after transport (profile esp32-bench-gas)

All readings valid: about 20.2–22.2 °C, 40–48 % RH, 999 hPa. "Too warm" (alarm_mask 2) appears on the
2nd reading, as expected (room above the 8 °C limit).

## 2. First real MQTT send (profile esp32-bench-mqtt, gas sensor off)

| Item | Result |
|---|---|
| Wi-Fi | Phone hotspot (2.4 GHz), connected in about 0.2–0.3 s (one wake-up 2.9 s) |
| Broker | EMQX Cloud, TLS port 8883, CA verified |
| Device ID | `p11-box-08A6F747F610` |
| Topic | `p11/box/p11-box-08A6F747F610/telemetry`, QoS 1 |
| First send | 13:25:41 (TR) / 10:25:41 UTC; 3 messages, PUBACK received for all 3 |
| Send for the backend check | 14:22:10 (TR) / 11:22:10 UTC, PUBACK received; backend was subscribed (`/health`: `mqtt_subscribed: true`) |
| Time for one send | about 2–3 s from Wi-Fi connect to PUBACK |
| REST API check (Muhammed Umut Varol) | `GET /boxes/p11-box-08A6F747F610/latest` → 200 OK, `simulated: false`, last record `sequence` 58 received 15:31:48 (TR) = the last send before the board was switched to the gas profile (about 58 sends from 14:22, one every ~70 s). Values 21.48 °C, 39.87 % RH, 998.44 hPa, `condition_warning`, `alarm_mask` 2, gas `disabled`. Checked 64 min later → `connection_status: offline` (60 min rule works with real data). |

The device test account can publish but cannot subscribe (subscription refused by the broker), as intended.

## 3. "Gas rising" rule on the real MQ-135 (profile esp32-bench-gas)

| Step | Result |
|---|---|
| Learning | Baseline learned from the first 3 gas readings in clean air: 69 |
| Alcohol (cologne on a tissue, 2–3 cm from the sensor) | Raw value 465–1535 (7–22 × baseline); alarm_mask 18 (too warm + gas rising) |
| Skipped gas cycles | Warning stays on while raw_adc is null |
| While gas is high | Baseline frozen at 68 (alcohol not learned as "normal") |
| Recovery | Value fell slowly (302 → 81 in about 22 min) |
| Clear | 2 readings in a row ≤ baseline + 20 % (81, 81) → warning off at 16:03:13; baseline updating again (70) |

Note: the warning was already on at the first high reading in the log; the previous gas reading (before
logging started) was most likely already high, because the cologne was brought close a little earlier.

Earlier (before a reset) a baseline was learned while cologne vapour was still in the air (580 instead
of about 70). Lesson: the box must learn its baseline in clean air; the baseline follows slowly
downward (1/8 per gas reading), so a wrong start value needs many readings to correct.

## Not tested yet

Heater switch (GPIO25) and battery measurement (GPIO35): waiting for the circuit.
