# P11 Smart Box – Device → Backend Message Format (v0.2)

**From:** Backend team (Muhammed Umut Varol, Selahattin Mert Erden) · **For:** Firmware team (Bircan Bektaş, Muhammet Egehan Kırmızı) · **Updated:** 04.12.2026

**Status:** The firmware team confirmed the v0.2 telemetry contract and reported implementing it. The remote EMQX broker passed a TLS test with a simulated MQTT message. The real ESP32 test is pending.

## 1. How the box sends data

Keep the 30-minute timer and the extra reading on button press. The backend records `received_at` in UTC when it accepts a message. The app can show “Last seen” from this time. At 60 minutes without an accepted message, the API reports the box as offline. The backend uses this timeout independently of MQTT Last Will.

## 2. JSON for the first MQTT test

Use the existing v0.1 JSON fields and units. Add `device_id` and `trigger`. This is the exact fixture used in the local test.

```json
{
  "schema_version": "1.0",
  "firmware_version": "0.2.0-dev",
  "device_id": "p11-box-local-demo",
  "trigger": "timer",
  "simulated": true,
  "uptime_ms": 2339,
  "sequence": 59,
  "status": "condition_warning",
  "alarm_mask": 2,
  "sample_age_ms": 2085,
  "temperature_c": 21.87,
  "humidity_rh": 35.53,
  "pressure_hpa": 1013.54,
  "battery_v": null,
  "gas": {"state": "raw_only", "raw_adc": 275, "unit": "adc_count"},
  "assessment": "storage_conditions_only",
  "food_safety_verified": false
}
```

| Field | Rule for the bench test |
|---|---|
| `device_id` | Firmware generates a stable ID from the ESP32 MAC address, for example `p11-box-24A1609C2B3C`. The ID in the JSON and topic must match. |
| `trigger` | Use `timer` or `button`. |
| `simulated` | Use `false` for a reading taken by the ESP32. The local fixture uses `true`. |
| `battery_v` | Send volts or `null` if unavailable. The backend will calculate the approximate percentage after calibration. |
| `gas` | Keep the object on each cycle. If gas was skipped, use `state: "not_measured_this_cycle"` and `raw_adc: null`. |
| `status` | Keep the v0.1 statuses. The API marks `sensor_fault` as a sensor error. |

We propose calculating `Fresh / Caution / At risk` in the backend once the team agrees on how it will receive the AI shelf-life estimate. This is outside the first telemetry test.

## 3. MQTT topics and connection

| Topic | QoS | Retained | Scope |
|---|---:|---|---|
| `p11/box/{device_id}/telemetry` | 1 | No | First bench test. Wait for PUBACK before disconnecting. |
| `p11/box/{device_id}/alert` | 1 | No | Proposed for a later step. |

For the phone-hotspot test, use the team's EMQX Cloud broker on port 8883 with TLS and the supplied CA file. Umut shares the broker address, the firmware username and the password separately with the firmware contact; they are kept only in the local `config/secrets.h` (not in git).

## 4. What we need from the firmware team

1. Once Umut shares the connection details and Mert confirms the backend is subscribed, connect the bench board to the phone hotspot and send one real temperature and humidity reading with `simulated: false`.
2. Share the device ID, approximate send time and whether the broker sent PUBACK.
3. Umut and Mert will compare the MQTT values with `GET /boxes/{device_id}/latest`. A passing API response is HTTP 200 with the same device ID, temperature and humidity, and `simulated: false`.

## 5. Firmware status (embedded team)

- 01.12.2026: topic, `device_id` and `trigger` implemented (firmware step 6, `src/MqttService.*`).
  `device_id` = `p11-box-` + the ESP32's Wi-Fi MAC address; QoS 1, not retained, clean session;
  the box disconnects only after PUBACK, then switches Wi-Fi off. TLS with the broker's CA and
  hostname verification.
- 04.12.2026: connection details received (EMQX Cloud Serverless, port 8883, firmware user from Umut).
  Pre-check from a PC (connect only, no publish): TLS 1.3 verified with the supplied CA,
  CONNACK 0 (accepted). Credentials are kept only in the local `config/secrets.h` (not in git).
- Next: real ESP32 reading over the phone hotspot (`esp32-bench-mqtt`) once Mert confirms the backend is listening.

## 6. Firmware 0.3.0-dev additions (06.12.2026) – please confirm

- `alarm_mask` bit **16 = gas rising**: the MQ-135 value is > 30 % above the box's own learned
  baseline on 2 gas readings in a row. `status` becomes `condition_warning`.
- New field `gas.baseline_adc` (number, or `null` during the first ~3 h while the box learns
  its baseline). Example: `"gas": {"state": "raw_only", "raw_adc": 1350, "baseline_adc": 1000, "unit": "adc_count"}`.
- `firmware_version` is now `"0.3.0-dev"`. All other fields are unchanged.

## 7. Late readings from the offline queue (27.12.2026)

- If a reading gets no PUBACK (no Wi-Fi, phone hotspot out of range, broker not reachable), the
  box stores it in RTC memory (up to 6 readings; when full, the oldest is dropped) and sends it
  at the next successful connection: stored readings first, oldest first, then the new one.
- A late reading is the original JSON. Only `sample_age_ms` is changed: it is the real age of the
  reading in ms at send time, counted on the RTC clock (keeps running in deep sleep). Example:
  a reading taken 10 min earlier arrives with `"sample_age_ms": 600000`.
- **Backend rule:** time of measurement = `received_at − sample_age_ms`. History, the chart and
  the latest value are sorted by this time, so a late reading never replaces a newer latest value.
  The same rule also places normal gas readings correctly (about 90 s of heating before sending).
- Duplicates: if a PUBACK is lost, the same reading can arrive again at the next wake-up. All
  fields except `sample_age_ms` are then identical; the backend keeps one copy. `sequence` alone
  is not unique (a button reading shares it with the timer reading before it, and it restarts
  after a reset), and `uptime_ms` is similar on every wake-up.
- A reset or power loss empties the queue. The number of dropped readings is printed on the
  serial port only.
- Backend side: implemented and tested with generated messages by Umut (27.12.2026), not live yet.
  Firmware side: committed, not uploaded to the box yet. Both go live after the demo.
