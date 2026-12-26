# Overnight test – 23./24.12.2026 (normal 30 min cycle, hosted backend)

Embedded team: Bircan Bektaş, Muhammet Egehan Kırmızı. Backend, hosting and history check:
Muhammed Umut Varol, Selahattin Mert Erden.

**Goal:** show that the box runs on its own all night with the real settings (requirement HR9) and
that every reading reaches the backend and the app.

## Setup

- Firmware 0.3.0-dev, profile `esp32-fridge-test`: wake-up every 30 min, gas on every 2nd wake-up
  (= 60 min), heater switch on GPIO25 with 90 s heating before each gas reading, 30 min gas warm-up.
- Real sensors (AHT20 + BMP280, MQ-135), OLED, MQTT over TLS (QoS 1) to EMQX, backend on Railway,
  web app on the phone.
- Power: USB phone charger (5 V) in a wall socket, no laptop. No battery yet.
- Box open on a table at room temperature, empty (no food).

## What happened

| Time | Event |
|---|---|
| evening 23.12 | Firmware uploaded; first reading over the phone hotspot (23.87 °C, 67.1 % RH, gas `warming`), PUBACK, then deep sleep 1800 s. Board moved to the USB charger; next reading shown in the app ("Updated just now"). |
| ~23:02 | Next timer reading after 30 min of deep sleep reached the app ("Updated 1 min ago" at 23:03). |
| after 23:02 | **The phone switched the hotspot off by itself** (the box is disconnected between readings, so the phone sees no device). At least one reading could not be sent; the box does not store unsent readings. |
| before 23:52 | Wi-Fi changed to the home router (2.4 GHz) in `config/secrets.h` (not in git) and the firmware uploaded again; Wi-Fi in 2.4 s, PUBACK. Board back on the USB charger; next reading shown in the app. |
| 23:52 – 08:32 | Readings every ~30 min, all stored in the backend (checked by Umut in History). |
| after 08:32 | No new readings: the board was taken off power in the morning. |

## Result (backend history, 23:52 – 08:32)

- **18 readings in 8 h 40 min, none lost.** The average interval is ~30.6 min: the 30 min sleep starts
  after the awake time (~10 s, or ~100 s with gas heating), so the cycle is slightly longer than 30 min.
- **Temperature** fell slowly from 24.1 to 22.8 °C (room cooling at night); **humidity** settled at
  about 64 % RH. The "too warm" warning stayed on all night, which is correct for room temperature
  (limit 8 °C).
- **Gas:** measured on every 2nd reading; **8 real gas readings**, none rising (empty box). The app
  shows "Gas: --" on the readings without gas, as designed.
- Every message was confirmed by the broker (PUBACK).

## Findings

1. HR9 is shown on the real prototype: 30 min interval, gas every 60 min, deep sleep in between.
2. **Phone hotspot is not reliable for long runs:** it turns itself off when no device is connected.
   For long tests use a fixed router, or turn off the hotspot's auto-off setting. For the
   presentation (short demo) the hotspot is fine.
3. Readings sent while the network is down are lost (no local buffer). Acceptable for the prototype;
   the app shows "Box offline" after 60 min without data.
4. Before taking the box to school the Wi-Fi settings must go back to the phone hotspot.
