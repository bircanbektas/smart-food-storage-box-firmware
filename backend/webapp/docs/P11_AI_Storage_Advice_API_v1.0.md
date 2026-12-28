# P11 · AI Storage Advice API v1.0

Week 8 | Group 27 | From Umut and Mert (backend) for Ibrahim (app) and the firmware team.
This is the draft of 22.12.2026 as implemented in the backend. Changes to the draft are listed first.

## Changes to the draft

1. **No reading yet returns `200` with `waiting_for_data`, not `404`.** The backend has no list of boxes yet, so it cannot tell an unknown box from a box without readings. An ID with invalid characters returns `422`, as for `/latest`.
2. **Some fields can be `null`** outside `ready` (see the table below).
3. **One extra rule-based tip.** The firmware raises an alarm only after two readings. The first reading outside the limits arrives with `alarm_mask` 0 (the first ESP32 message on 11.12.2026 had 21.70 °C and `alarm_mask` 0). "Conditions are within the set limits" would be wrong there, so the tip is: "The latest reading is outside the set limits. Keep the lid closed and check the next reading." The normal tip now says "Temperature and humidity are within the set limits. Keep the lid closed.", because gas may not be measured yet (for example while the sensor is warming).
4. **Less data goes to Google.** We send the names of the active warnings instead of the `alarm_mask` number. The device ID and the raw gas value are never sent.
5. **`configuration_fault`** and a missing temperature or humidity value also give `sensor_issue`.

## Endpoints

```http
GET  /boxes/{device_id}/advice
POST /boxes/{device_id}/advice/refresh
```

- `GET` returns the saved advice. It asks the AI only when a newer reading has arrived, so the first call after a new reading can take up to about 10 s. Show a loading state.
- `POST` creates new advice for the latest reading, at most once every 5 minutes per box. The 5 minutes start when the advice was last generated, by `GET` or `POST`. Earlier calls return `429` with `retry_after_seconds`.
- `POST` on a waiting box or a sensor issue returns `200` with that state and does not start the 5 minutes.

## Response

See the JSON files. They come from the running backend with simulated readings and rule-based tips (no API key was set).

| Field | Values and use |
|---|---|
| `state` | `ready`, `waiting_for_data`, `sensor_issue`, `unavailable` |
| `source` | `ai`, `rules`, or `null` while waiting. For logs only, do not show it. |
| `summary` | Up to 300 characters. `null` only for `waiting_for_data`. |
| `inputs` | `null` for `waiting_for_data`. Hide the item chip while `item` is `null`. For `sensor_issue`, temperature and humidity can be `null`: show a dash, never zero. |
| `inputs.gas_state` | `raw_only`, `not_measured_this_cycle`, `warming`, `disabled`, `fault` |
| `inputs.gas_rising` | Show "Gas rising: yes/no". It can stay true in a cycle without a gas measurement. |
| `disclaimer` | Always present. |
| `generated_at` | UTC time ending in `Z`, or `null` while waiting. |
| `refresh_available_at` | UTC time when refresh works again. `null` when there is nothing to refresh (waiting or sensor issue). |

| `state` | What the app shows |
|---|---|
| `ready` | Summary, chips, disclaimer and refresh button |
| `waiting_for_data` | "Waiting for sensor readings to generate storage insights." |
| `sensor_issue` | The summary. Also used after 60 minutes without data. |
| `unavailable` | "Storage advice unavailable right now." The rule-based tips need no internet, so the backend does not send this state at the moment. Show the same text when the app cannot reach the backend or gets a `5xx` error. |

## Example files

| File | Case |
|---|---|
| `01-ready.json` | Normal conditions, gas sensor warming |
| `02-ready-gas-rising.json` | Too warm and gas rising (18). The tip covers gas first. |
| `03-waiting-for-data.json` | No reading yet |
| `04-sensor-issue.json` | Sensor fault |
| `05-refresh-429.json` | Refresh too early |

## AI provider

- Google Gemini API, free tier, model `gemini-3.5-flash-lite`. The key stays in the backend variable `GEMINI_API_KEY`.
- Google's current documentation recommends the Interactions API for new projects, so the backend uses it, with `store: false`.
- Google may still use free-tier requests to improve its products, and people may review them. We send only temperature, humidity, gas state, gas rising yes/no, active warnings, the limits and the last 6 temperature and humidity values.
- Google's terms require users of the API to be 18 or older. They also require the paid tier if the app is offered to users in the EEA, Switzerland or the UK.
- On a timeout, quota error or any other failure, the user gets the rule-based tip.
- Every answer is checked. Empty or long answers and wording about safety, spoilage, freshness, contamination, eating, cooking, throwing food away, shelf life or ppm are replaced by the rule-based tip. The same happens when gas is rising and the answer does not mention it.

## Firmware

`gas.state: "warming"` is now accepted in telemetry, `/latest`, `/history` and `/advice`. `raw_adc` may be `null` or 0–4095 in this state. The previous backend version rejected the whole message, so use this version for the refrigerator test.

## Status on 22.12.2026

92 automated tests pass, and simulated readings were checked from a local MQTT broker to the REST API. One real call to `gemini-3.5-flash-lite` with the sample reading (21.87 °C) also worked. It took 1.1 s and the answer passed the backend check:

> Relocate this storage box to a colder shelf to lower the temperature from 21.87 degrees Celsius. Ensure the lid remains closed to maintain airflow and humidity.

The backend also ran on EMQX with the real box `p11-box-08A6F747F610` (firmware 0.3.0-dev, `simulated: false`). Gemini answered for its reading of 25.18 °C, 63.03 % RH and `alarm_mask` 18 within 3.2 s. That answer covered only the temperature and left out the gas warning, so we added the gas check above.

Not tested yet: a new Gemini answer to a gas warning after this change, and a real `warming` message from the ESP32.
