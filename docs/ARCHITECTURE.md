# Software architecture and behaviour contract (v0.2, updated 27.12.2026)

## Layers

`main.cpp` runs the deep-sleep cycle. The hardware services (`SensorService`,
`DisplayService`, `MqttService`, `NetworkService`) depend on the Arduino/ESP32 libraries.
`SmartBoxCore` uses only standard C++17; the same files are compiled both in the firmware and
in the PC tests.

## Deep-sleep cycle

```mermaid
flowchart TD
    A["Wake up (timer: 30 min; sim: 10 s; fast profile: 150 s)"] --> B["wakeCount++ (RTC memory)"]
    B --> C["Read AHT20 + BMP280 (and the battery voltage)"]
    C --> D{"Gas turn?\n(every 2nd wake-up)"}
    D -- Yes --> E["Heater ON → wait 90 s → read MQ-135 → heater OFF"]
    D -- No --> F["gas = not_measured_this_cycle"]
    E --> G["Restore warning counters from RTC → evaluate → save to RTC"]
    F --> G
    G --> H["OLED ~10 s (only on button press when a button is fitted)"]
    H --> I["Send JSON: USB serial + MQTT (stored readings first, then the new one)"]
    I --> J["Heater pin LOW → deep sleep"]
    J --> A
```

**Button (GPIO33):** pressing the button wakes the board at once (ext0). This "quick check"
reads the sensors and shows them on the OLED for ~10 s; it does not change the warning counters
and does not heat the gas sensor. The board then sleeps only for the rest of the period
(`nextScheduledUs`, RTC memory), so the 30 min schedule is kept. The display turns on only with
the button.

In deep sleep the normal RAM is erased and `setup()` runs from the start after waking up;
`loop()` never runs in these profiles. What must survive from one sleep to the next is kept in
RTC memory (`RTC_DATA_ATTR`):

| Variable | Content |
|---|---|
| `wakeCount` | Number of the wake-up (for the gas turn and the JSON `sequence` field) |
| `savedAlarms` (`MonitorMemory`) | For each warning: "is it on" and "how many readings in a row", plus the gas baseline |
| `nextScheduledUs` | When the next regular wake-up is due (keeps the schedule after a button press) |
| `offlineQueue` (`OfflineQueue`) | Up to 6 readings that could not be sent (added 27.12.2026) |

If power is lost, RTC memory is also cleared; the counters start from zero (no warning) and the
queue is empty.

## Warning rule: N readings in a row

Each warning (`TemperatureLow`, `TemperatureHigh`, `HumidityLow`, `HumidityHigh`, `GasRising`)
keeps a counter. `Monitor::ingest()` is called once for every **new** reading:

- While the warning is off: if the value is outside the limit, the counter goes up by 1; if it
  comes back inside, the counter is reset.
- When the counter reaches `readingsToRaise` (default 2), the warning turns on.
- While the warning is on: if the value comes back by the hysteresis margin, the counter goes up;
  when it reaches `readingsToClear` (default 2), the warning turns off.
- If temperature/humidity cannot be read, all counters are reset and **active warnings are kept**.

`Monitor::tick()` only updates the status; calling it again for the same reading does not
increase the counters. In the deep-sleep cycle a reading is evaluated at the time it was taken
(`tick(sample.capturedAtMs)`), so the 90 s of gas heating does not make the data "stale".

**Gas rising (v0.3):** the first 3 valid gas readings only learn the box's own baseline; then a
raw value more than 30 % above the baseline on 2 gas readings in a row raises `GasRising`
(`alarm_mask` 16); it clears at ≤ +20 %. The baseline follows slow changes and is frozen while
gas is high. Gas readings in the warm-up time after power-on are marked `warming` and not used.

## Statuses

| Status | Condition |
|---|---|
| `waiting_for_data` | No reading yet |
| `configuration_fault` | Invalid limit, hysteresis or reading-count setting |
| `sensor_fault` | Temperature/humidity invalid, or (Wi-Fi demo) the reading timed out |
| `condition_warning` | At least one warning is on |
| `monitoring` | Valid reading, no warning on |

Pressure, MQ-135 and battery are auxiliary fields; losing them does not turn the main status
into a fault.

## Wi-Fi demo profile (`esp32-wifi-demo`)

The continuous loop of v0.1 only remains in this profile: sample data every 5 s and a local HTTP
API (`NetworkService`). The board does not sleep; it does not fit the battery-life target and is
only for demos. The MQ-135 is blocked in this profile at build time.

## Requirements tracked by tests

| ID | Requirement | Check |
|---|---|---|
| R01 | Invalid data is never presented as a real measurement | `valid*`, JSON `null` tests |
| R02 | A single exceedance does not raise a warning | "single hot reading is ignored" |
| R03 | Warnings turn on/off after N readings in a row, with hysteresis | reading-count and hysteresis tests |
| R04 | Missing data does not clear an active warning | "sensor fault keeps an active warning" |
| R05 | The warning state survives deep sleep | save/restore tests |
| R06 | Sample data is clearly labelled | `simulated` field, scenario test |
| R07 | Telemetry is valid JSON | 32-line scenario, short-buffer test |
| R08 | The firmware builds for the ESP32 | all PlatformIO profiles |
| R09 | Battery life (target ≥ 2 weeks) | Not verified; needs a current measurement on the real board |
| R10 | Food-spoilage classification | Not implemented; needs experiment data |
| R11 | Unsent readings are kept and sent later, oldest first, with their real age | queue tests (27.12.2026) |

## Known limits and next development

1. ~~Check the real board, pins and sensor addresses on the bench.~~ Done (December 2026).
2. ~~Add MQTT sending (TLS, QoS 1, topic/JSON format with the backend team).~~ Done and tested
   end to end (23.12.2026).
3. If Wi-Fi cannot connect, the reading is stored in the offline queue (up to 6) and sent later.
   The queue is written and tested on a PC but not uploaded to the box yet.
4. There is no real-time clock; the backend adds the time stamp (`received_at − sample_age_ms`).
5. Measure the real currents and recalculate the energy budget.
6. Check by experiment whether 90 s of heating is enough for the MQ-135.
