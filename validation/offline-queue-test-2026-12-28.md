# Offline queue test on the real box — 28.12.2026

## Setup

- Firmware 0.3.0-dev, commit `1cedb1e`, profile `esp32-box-fast-battery` (reading every 150 s).
- Powered over USB, battery boost disconnected from VIN. Phone hotspot, MQTT over TLS, QoS 1.
- Backend in this first test: still uses `received_at` as the time of a reading.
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

## Second test: time of late readings (new backend, box on battery)

- Backend with `measured_at = received_at − sample_age_ms` went live at 12:19 (Umut Varol).
- Box on battery. The hotspot was switched off for about 5 minutes, the button was pressed
  during that time, then the hotspot was switched on again. No serial log (USB disconnected).
- Web app, History > List afterwards:

| Time | Temp / Hum | Gas |
|---|---|---|
| 12:27:53 | 20.8 °C / 46.0 % | -- |
| 12:28:11 | 20.8 °C / 46.0 % | -- |
| 12:29:54 | 20.9 °C / 45.9 % | -- |
| 12:30:38 | 20.9 °C / 46.1 % | rising: no |
| 12:34:40 | 21.1 °C / 45.5 % | -- |

- **Result: passed.** The tester confirmed that the button readings appear at the times the button
  was pressed; they are not piled up at the minute the hotspot came back. The gaps between the
  regular readings (147 s and 242 s) match the normal cycle, so none is missing in this list.
- The exact press times and which rows were sent late were not written down.

## Not tested yet

- A full queue (more than 6 readings), a lost PUBACK and a long interruption on the real box.
