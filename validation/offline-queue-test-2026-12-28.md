# Offline queue test on the real box — 28.12.2026

## Setup

- Firmware 0.3.0-dev, commit `1cedb1e`, profile `esp32-box-fast-battery` (reading every 150 s).
- Powered over USB, battery boost disconnected from VIN. Phone hotspot, MQTT over TLS, QoS 1.
- Backend: the version that still uses `received_at` as the time of a reading.
- The phone hotspot was switched off; readings were triggered with the button.

## What happened (serial output and web app)

| Reading | Hotspot | Trigger | Temp / Hum | Serial output |
|---|---|---|---|---|
| A | off | button | 20.39 °C / 46.38 % | `no connection ... after 15 s`, `reading stored, 1 waiting` |
| B | off | button | 20.36 °C / 46.17 % | `no connection ... after 15 s`, `reading stored, 2 waiting` |
| C | on | timer | 20.27 °C / 46.44 % | A and B sent (2 PUBACK), `2 stored reading(s) sent, 0 still waiting`, then C sent (PUBACK) |
| D | on | button | 20.27 °C / 46.45 % | sent normally (PUBACK) |

Web app, History > List: A, B and C arrived together at 12:10:11–12:10:12, D at 12:10:28.

## Results

1. **No reading was lost.** Both readings taken without a connection were kept in RTC memory
   during deep sleep and sent, oldest first, before the new reading. The queue was empty afterwards.
2. **The regular schedule was kept:** after the button readings the board slept only for the rest
   of the 150 s period (51 s and 16 s).
3. Sending two stored readings took about 0.5 s of extra awake time.
4. A and B have the same `sequence` (1), `trigger` and `uptime_ms` (10395) but different values, so
   the backend must compare the other fields too when it removes duplicates.

## Not tested yet

- The time of late readings. In the app A and B show the time of arrival (12:10); from the serial
  log they were taken at about 12:08:54 and 12:09:29. This needs the backend change
  (`received_at − sample_age_ms`). The rewritten `sample_age_ms` is not printed on the serial port.
- A full queue (more than 6 readings), a lost PUBACK and a long interruption on the real box.
