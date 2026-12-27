# Telemetry contract v1.0

In the deep-sleep cycle every wake-up writes one JSON line on the USB serial port; with MQTT
enabled, the same object is sent to the broker (with `device_id` and `trigger` added, see
`docs/MQTT_MESSAGE_FORMAT.md`). Start-up and diagnostic lines beginning with `#` are not JSON;
a reader must skip them. In the Wi-Fi demo profile the local HTTP `GET /api/v1/status` returns
the same object; secret Wi-Fi details are never published.

```json
{
  "schema_version": "1.0",
  "firmware_version": "0.3.0-dev",
  "simulated": true,
  "uptime_ms": 6000,
  "sequence": 6,
  "status": "condition_warning",
  "alarm_mask": 2,
  "sample_age_ms": 0,
  "temperature_c": 10.0,
  "humidity_rh": 65.0,
  "pressure_hpa": 1013.25,
  "battery_v": 3.85,
  "gas": {"state": "raw_only", "raw_adc": 800, "baseline_adc": null, "unit": "adc_count"},
  "assessment": "storage_conditions_only",
  "food_safety_verified": false
}
```

The example is reading 6 of the PC scenario (second hot reading → warning). In the deep-sleep
cycle `sequence` is the wake-up counter (kept in RTC memory; starts again at 1 after a power
loss). `uptime_ms` starts from zero on every wake-up and only shows the time within that
wake-up; it is not a Unix/UTC time stamp. The backend adds the time stamp.

`sample_age_ms` is how old the reading is when the message is sent. Normally it is small (about
90 s for a gas reading, because of the heating). For a late reading from the offline queue it is
the real age, counted on the RTC clock. The time of measurement is `received_at − sample_age_ms`.

Invalid or disabled fields are `null`. An old sample that is still in the physical range may stay
numeric; a client must always look at `status` and `sample_age_ms` together. Old data must not
be shown as a new measurement.

Alarm mask bits:

| Bit value | Condition |
|---:|---|
| 1 | Low temperature |
| 2 | High temperature |
| 4 | Low humidity |
| 8 | High humidity |
| 16 | Gas rising (v0.3) |

Several bits can be set at the same time. In `sensor_fault`, warning bits that were already on
can stay set; this does not mean a new valid reading was received.

Gas states are `disabled`, `warming`, `raw_only`, `fault` and `not_measured_this_cycle`. Gas is
measured on every 2nd wake-up (every 60 min); in the messages in between the state is
`not_measured_this_cycle` and `raw_adc` is `null`. `raw_adc` is a number only in `raw_only` with a
valid ADC value. The unit is not ppm. `baseline_adc` is the learned normal level (`null` until the
first 3 gas readings are learned). The battery voltage is optional; it is not a charge percentage
or a remaining run time (the app estimates the percentage).

The HTTP endpoints are read-only. `GET /health` reports data availability; it does not mean food
safety, battery health or a calibration certificate.
