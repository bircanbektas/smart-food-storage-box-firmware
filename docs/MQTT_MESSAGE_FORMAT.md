# P11 Smart Box – Device → Backend Message Format (draft v0.1)

**From:** Embedded team (Bircan Bektaş, Muhammet Egehan Kırmızı) · **For:** Backend team (Muhammed Umut Varol, Selahattin Mert Erden) · **Date:** 01.12.2026
**Status:** draft for discussion – nothing here is final until we agree.

## 1. How the box sends data

- The ESP32-WROOM-32 sleeps and **wakes up every 30 min**. Wi-Fi is on only for a few seconds per wake-up.
- **One message per wake-up.** The gas sensor (MQ-135) is read only on every 2nd wake-up (every 60 min).
- **Button press** → the box wakes up at once and takes an extra reading (it can also send it).
- The box has **no real-time clock**: please add the **time received** on the backend side.
- The box disconnects normally after each message. The MQTT last will is sent only if the connection breaks unexpectedly, so **"Offline" must come from the 60 min timeout** on the backend (as in your plan).

## 2. Current JSON (real output of the ESP32, 01.12.2026)

Today the box prints this on the USB serial port. The same object will be the MQTT payload.

```json
{
  "schema_version": "1.0",
  "firmware_version": "0.2.0-dev",
  "simulated": false,
  "uptime_ms": 2339,
  "sequence": 59,
  "status": "condition_warning",
  "alarm_mask": 2,
  "sample_age_ms": 2085,
  "temperature_c": 21.87,
  "humidity_rh": 35.53,
  "pressure_hpa": 1013.54,
  "battery_v": null,
  "gas": { "state": "raw_only", "raw_adc": 275, "unit": "adc_count" },
  "assessment": "storage_conditions_only",
  "food_safety_verified": false
}
```

| Field | Type | Meaning |
|---|---|---|
| `schema_version` | string | Version of this format |
| `firmware_version` | string | Firmware version of the box |
| `simulated` | bool | `true` = demo data, not a real measurement |
| `uptime_ms` | number | Time since this wake-up (restarts every wake-up; **not** a clock) |
| `sequence` | number | Wake-up counter (1, 2, 3 …); resets after a power loss |
| `status` | string | `monitoring` (all OK), `condition_warning`, `sensor_fault`, `waiting_for_data`, `configuration_fault` |
| `alarm_mask` | number | Which warning is active: 1 = too cold, 2 = too warm, 4 = too dry, 8 = too humid (can be added, e.g. 10 = warm + humid) |
| `sample_age_ms` | number | Age of the reading when the message was created |
| `temperature_c` | number / null | °C, `null` if the sensor failed |
| `humidity_rh` | number / null | % RH, `null` if the sensor failed |
| `pressure_hpa` | number / null | hPa (BMP280), `null` if not available |
| `battery_v` | number / null | Battery voltage in volts; `null` until the battery divider is built (Week 6) |
| `gas.state` | string | `raw_only` (measured), `not_measured_this_cycle`, `disabled`, `fault` |
| `gas.raw_adc` | number / null | Raw MQ-135 value 0–4095 (not ppm, not calibrated); `null` if not measured |
| `assessment`, `food_safety_verified` | – | Reminder that the box does **not** decide if food is safe |

Rules from the box: a warning starts after **2 readings in a row** outside the limits (≈ 30 min) and ends after 2 normal readings. Current limits: 0–8 °C, 20–95 % RH (examples, to be agreed).

## 3. Proposal for the MQTT version (please comment)

**New fields**
- `device_id`: unique ID of the box, e.g. `"p11-box-24A1609C2B3C"` (from the ESP32 MAC address).
- `trigger`: `"timer"` (regular 30 min reading) or `"button"` (extra reading).
- `battery_pct`: approximate battery % (from `battery_v`, ±10–15 %) – or should the backend calculate it?

**Topics**

| Topic | QoS | Retained | When |
|---|---|---|---|
| `p11/box/{device_id}/telemetry` | 1 | no | every wake-up (JSON above) |
| `p11/box/{device_id}/alert` | 1 | no | only when `status` changes to `condition_warning` or `sensor_fault` (optional – or the backend derives alerts from telemetry) |
| `p11/box/{device_id}/cmd` | 1 | yes | backend → box, read at the next wake-up (e.g. "test connection") – later |

**Connection:** TLS (port 8883), one username/password per box, QoS 1 (the box waits for the broker's acknowledgement before sleeping), clean session.

## 4. What we need from you

1. Broker address and port (and the CA certificate if it is not a public one).
2. Username/password for the test box.
3. Your choice of topic names and JSON fields (changes are easy for us).
4. Who calculates **Fresh / Caution / At risk** for the app? Our proposal: the backend, from `status` + the AI shelf-life estimate. The app also needs a **"Sensor error"** state (`status = sensor_fault`).
5. A real ESP32 → broker → API test: tell us when the broker is up, we can send from the bench board.
