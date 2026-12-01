# P11 Smart Box – Device → Backend Message Format (draft v0.2)

**From:** Backend team (Muhammed Umut Varol, Selahattin Mert Erden) · **For:** Firmware team (Bircan Bektaş, Muhammet Egehan Kırmızı) · **Date:** 01.12.2026

**Status:** Locally tested with a simulated MQTT message. Firmware confirmation and the real ESP32 test are pending.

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
| `device_id` | Use a stable box ID of 1–64 letters, digits, underscores or hyphens. Match it to the ID in the topic. |
| `trigger` | Use `timer` or `button`. |
| `simulated` | Use `false` for a reading taken by the ESP32. The local fixture uses `true`. |
| `battery_v` | Send volts or `null` if unavailable. The backend team proposes calculating the approximate percentage after calibration. |
| `gas` | Keep the object on each cycle. If gas was skipped, use `state: "not_measured_this_cycle"` and `raw_adc: null`. |
| `status` | Keep the v0.1 statuses. The API marks `sensor_fault` as a sensor error. |

We propose calculating `Fresh / Caution / At risk` in the backend once the team agrees on how it will receive the AI shelf-life estimate. This is outside the first telemetry test.

## 3. MQTT topics and connection

| Topic | QoS | Retained | Scope |
|---|---:|---|---|
| `p11/box/{device_id}/telemetry` | 1 | No | First bench test. Wait for PUBACK before disconnecting. |
| `p11/box/{device_id}/alert` | 1 | No | Proposed for a later step. |

The local broker runs on Umut’s Mac at `127.0.0.1:1883`. The remote hostname and box credentials are pending. The planned remote port is `8883` with TLS. Umut will share the hostname, test username and CA details once the remote connection is verified. The password will be shared privately with the firmware contact.

## 4. What we need from the firmware team

1. Confirm the telemetry topic and the `device_id` and `trigger` fields.
2. Once the connection details are available, send one real temperature and humidity reading using the bench board. Share the device ID, approximate send time and whether the broker acknowledged the message.
3. Umut and Mert will compare the received values with `GET /boxes/{device_id}/latest`. The attached local test result contains an HTTP 200 response for the simulated fixture above.

## 5. Firmware status (embedded team, 01.12.2026)

- Topic, `device_id` and `trigger` confirmed and implemented (firmware step 6, `src/MqttService.*`).
- `device_id` = `p11-box-` + the ESP32's Wi-Fi MAC address (12 hex digits), e.g. `p11-box-24A1609C2B3C`; stable across resets.
- QoS 1, not retained, clean session; the box disconnects only after PUBACK, then switches Wi-Fi off.
- TLS on 8883 with the broker's CA certificate; without a certificate the box uses plain TCP (local test broker on 1883 only).
- Bench profile `esp32-bench-mqtt` sends one real reading every 60 s. Credentials are kept only in the local `config/secrets.h` (not in git).
- Waiting for: remote hostname, test username (password privately) and CA certificate / broker service name.
