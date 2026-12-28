# P11 Smart Box backend

This prototype receives MQTT telemetry, keeps accepted readings per box in SQLite, and serves the latest reading and history over HTTP. It was tested with Python 3.13 and local Mosquitto.

## Run the local demo

Start a local Mosquitto broker on `127.0.0.1:1883` if one is not already running. Run the following from this project directory.

```sh
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
python -m uvicorn main:app --host 127.0.0.1 --port 8000
```

In another terminal, check that `/health` returns `{"mqtt_subscribed":true}` before publishing. `mosquitto_pub` is part of the Mosquitto client tools.

```sh
curl -fsS http://127.0.0.1:8000/health
mosquitto_pub -h 127.0.0.1 -p 1883 -q 1 \
  -t p11/box/p11-box-local-demo/telemetry -f examples/local-reading.json
curl -fsS http://127.0.0.1:8000/boxes/p11-box-local-demo/latest
```

The sample should return 21.87 °C, 35.53 % RH and `simulated: true`. Open `http://127.0.0.1:8000/docs` for the API schema.

## API behavior

- `GET /boxes/{device_id}/latest` returns 404 until that device has sent valid telemetry. A successful response contains the original supported readings and includes backend UTC `received_at`, whole `last_seen_minutes`, `connection_status` and `sensor_error`.
- `connection_status` is `recent` until 60 minutes have elapsed. At 60 minutes it becomes `offline`. Show “Last seen” from `last_seen_minutes`. Show “Sensor error” when `sensor_error` is true. Connection status and sensor error can occur together.
- `battery_percentage` is an estimate from `battery_v` (SOC–OCV table for a Li-ion cell, linear in between, steps of 5 %; the box has two Molicel 21700 cells in parallel). It is `null` without a voltage or when the voltage is outside 2.5–4.4 V. While the box is charging the voltage is higher, so the value reads too high.
- `freshness_status` returns `null` until the backend can calculate it. The app displays it as unavailable.
- `alarm_mask` accepts values from 0 to 31. Bit 16 means gas rising and can coexist with other flags. For example, 18 means too warm and gas rising.
- `gas.baseline_adc` is a nullable integer. Older firmware can omit it. The API returns `null` for an omitted value. A gas warning can remain active when `gas.raw_adc` is `null`.
- `gas.state` is `raw_only`, `not_measured_this_cycle`, `warming`, `disabled` or `fault`. While `warming`, `raw_adc` and `baseline_adc` are always `null`.
- Device IDs are 1–64 letters, digits, underscores or hyphens and must match the telemetry topic. Measurements reported as `null` stay `null`. MQTT QoS 1 is a transport acknowledgment. Confirm receipt in the REST API during integration.

## Sensor readings history

`GET /boxes/{device_id}/history?limit=100` returns device_id, count and readings, newest first. Use limit 1–500. Pass the exact last received_at as before (UTC ending in Z) for the next page. Empty pages return 200 with an empty list. Invalid parameters return 422. See the included history guide for examples.

On startup the previous latest reading is copied once per box. Older overwritten data cannot be recovered. New records and latest are written together. Receipt timestamps advance at least one microsecond per box to keep pagination stable. Storage grows with incoming readings.

## Freshness estimate

`GET /boxes/{device_id}/freshness` returns one estimate for every item in the box, newest first. It says when to look at the food again. It never says that food is safe, fresh or spoiled, and `freshness_status` of the box stays `null`.

| `state` | When (the most serious one counts) |
|---|---|
| `check_now` | The date on the package or the usual time has passed; a perishable food was outside 0 to 8 °C for 2 hours or more; the user noticed a change; the photo shows a clear change |
| `check_soon` | The date is today or tomorrow; the usual time has started to run out; perishable food was outside for 30 minutes or more; the photo may show a change |
| `on_track` | Otherwise |
| `null` | No known food and no date |

- `foods.py` holds the usual refrigerator times of the 41 foods from the USDA FSIS FoodKeeper data (version 128, public domain), with the product ID of each row. FoodKeeper gives no days for milk, only the date on the package. The time starts when the item is added to the box or, better, on `opened_on`.
- Until a package is opened, its date counts instead of the usual time. After opening, the earlier one counts. A day ends at midnight in Türkiye.
- Good signs (a normal check, a photo without a change) never hide a bad one.
- `POST .../items/{id}/dates` with `label_date` and `opened_on` (a day or `null`), `POST .../items/{id}/check` with `result` `normal` or `changed`.
- `POST .../items/{id}/photo` takes one JPEG of up to 1 MB. The first photo is only stored. Every later one is compared with it by Gemini and replaces the one before; when the comparison fails (503) nothing changes. At most 30 comparisons per box and day (429). `GET .../items/{id}/photo/first` and `/latest` return them.
- Photos go to Google Gemini for the comparison. The app removes the location and other camera data first. The backend deletes both photos when the item is removed from the box.
- The rule is not tested with real food yet.

## Storage conditions

`GET /boxes/{device_id}/conditions` says how the active (newest) item has been stored since it was added, looking back 7 days at most. It is about the temperature and the gas warning, not about the food: it never says fresh, safe or spoiled, and `freshness_status` stays `null`.

| `state` | When |
|---|---|
| `poor` | 2 hours or more outside 0 to 8 °C in total |
| `check` | Gas is rising, the box is offline, 30 minutes or more outside, outside now, or readings are missing |
| `within_limits` | Otherwise |
| `null` | No item, or no reading yet |

`reason` is a short text for the app and `outside_minutes` the total time. The 2 hours follow the common guidance for perishable food (USDA FSIS), but that guidance starts at 4.4 °C and our limit is 8 °C. The limits are the same for every food. The rule is not tested with real food.

## Storage advice

`GET /boxes/{device_id}/advice` returns one storage tip for the latest reading. `POST /boxes/{device_id}/advice/refresh` creates a new one, at most once every 5 minutes per box. The full contract is in `P11_AI_Storage_Advice_API_v1.0.md`.

- `gemini.py` is the only file that knows the AI provider. `advice.py` holds the states, AI rules, answer check, rule-based tips and cache.
- `observations.py` uses the same AI client for the photo comparison.
- Without `GEMINI_API_KEY`, or when Gemini fails or breaks the rules, the rule-based tip is returned. The reason is written to the log.
- `situation.py` turns the readings into a described situation: active warnings, how the values compare with the limits, the trend of the last 3 hours, and the item with its history (how long it was outside the limits since it was added). It also gets the freshness estimate of the item, so the tip and the estimate do not contradict each other. The AI gets words, not measured values.
- The AI is asked again only when the situation changed: at once for a warning, a limit, the item or its history; after 15 minutes at the earliest for a new trend; every 6 hours for a new wording. Otherwise the saved tip is used, also for newer readings and after a restart. A replay of the refrigerator test needed 9 AI calls for 29 readings, a simulated day with a reading every 196 seconds 5 to 8 instead of 440.
- The last 3 tips are sent along, so the AI does not repeat itself.
- `INSTRUCTIONS` holds what the box can and cannot do, the order of the analysis and a few food facts. The facts follow USDA FSIS (refrigerated food), UC Davis and UC Master Gardeners (cold-sensitive fruit and vegetables) and Nebraska Extension (onions, garlic, potatoes, leafy greens). For other foods the AI gives no food fact.
- The backend rejects a tip that judges the food, leaves out the most important warning or contains a number other than the limits. When the AI fails, a saved tip that is still true stays; otherwise the rule-based tip is used and the next reading asks again.
- Parallel requests share one AI call. This works for a single backend process, so do not start uvicorn with several workers.

Create the key in Google AI Studio. Enter it only in the terminal that runs the backend (zsh). It is not shown while you paste it and is not saved in the shell history:

```sh
read -rs "GEMINI_API_KEY?Gemini key: " && export GEMINI_API_KEY
python check_gemini.py
```

`check_gemini.py [report.md]` measures the tips: 20 fixed situations go through the backend and the real AI. Each answer is checked automatically, and the report has a column for the verdict of the team. Run it before and after every change of the instructions. It makes 20 calls and takes about 3 minutes.

## Food items

| Request | Result |
|---|---|
| `GET /boxes/{device_id}/items` | Items in the box, newest first. The first one is the active item. |
| `POST /boxes/{device_id}/items` with `{"name": "Tomatoes", "quantity_g": 500}` | 201 and the new item. `quantity_g` is optional. 422 for an invalid name or quantity, 409 when the box already has 50 items. |
| `POST /boxes/{device_id}/items/{id}/remove` | The item with its `removed_at`. 404 if the box has no such item. |
| `GET /boxes/{device_id}/items/history?limit=100` | Removed items, last removed first. |

An item has `id`, `name`, `quantity_g`, `added_at` and `removed_at` (UTC). The storage advice is about the active item. It is created again when the active item changes. Items carry no freshness or shelf-life value.

## Web app

The backend serves the files in `webapp/` at `/app/`, on the same address as the API, so CORS is not needed. Put the static app there (`index.html`, `history.html`, `css/`, `js/`). Use relative links for files and absolute paths such as `/boxes/{device_id}/latest` for API calls. The folder contains the P11 web app. Its box ID is in `webapp/js/config.js`. `webapp/check.html` is a separate connection check for the demo network: open `/app/check.html`, or add `?box=<device_id>` for another box. To update the app, copy the new files over the old ones and reload the page.

## Live panel

Open `/dashboard/` on the computer connected to the projector. It shows the latest reading, the charts since the box was last switched on, the storage advice and the state of the box, broker and backend connections. New readings appear within 3 seconds. It uses the box ID, limits, texts and chart from `webapp/js/`, so keep both folders together.

## Short interruptions

With `MQTT_CLIENT_ID` set, the broker keeps QoS 1 readings for up to 10 minutes while the backend is away and delivers them after the reconnect. Their `received_at` is the delivery time minus `sample_age_ms`; the wait at the broker is not known. Give every running backend its own ID: two backends with the same ID disconnect each other.

## Readings the box sends late

A box that cannot connect keeps up to 6 readings and sends them later, oldest first, with their real age in `sample_age_ms`. `received_at` is always the time of the measurement: delivery time minus `sample_age_ms`. History, charts and the latest reading use this time, so an older reading never replaces a newer one. This also applies to live readings with a gas measurement: the box heats the gas sensor for 90 seconds between measuring the temperature and sending. A second copy of the same reading (all fields equal except `sample_age_ms`, within 15 minutes) is stored once. Readings older than 24 hours are rejected.

## Password

Set `P11_ACCESS_PASSWORD` when the backend can be reached from the internet. The browser then asks for it once (any user name) for the app, the panel, the API and `/docs`. Only `/health` stays open. Use it only behind HTTPS, because HTTP sends the password unencrypted.

## Demo on a phone

By default only this computer can open the backend. For the demo, start uvicorn with `--host 0.0.0.0`, connect the phone and the computer to the same hotspot and open `http://<computer IP>:8000/app/`. Without `P11_ACCESS_PASSWORD` there is no login, so everyone on that network can use the API. Do this only on the demo hotspot and stop the backend afterwards.

## Open from anywhere for the demo

A [Cloudflare quick tunnel](https://developers.cloudflare.com/tunnel/get-started/quick-tunnels/) gives the backend a temporary https address without an account. The phone can then use mobile data. Always set a password first:

```sh
read -rs "P11_ACCESS_PASSWORD?App password: " && export P11_ACCESS_PASSWORD
python -m uvicorn main:app --host 127.0.0.1 --port 8000
```

Run `cloudflared tunnel --url http://127.0.0.1:8000` in another terminal. The address changes at every start. Quick tunnels are for tests only. Stop the tunnel after the demo.

## Server that is always on

`deploy/` installs the backend on an Ubuntu server with a public DNS name. Ports 80 and 443 must be open. Caddy gets the HTTPS certificate by itself. Both containers start again after a crash or a server restart.

```text
~/p11/app/           this folder, replaced by every update
~/p11/settings.env   MQTT, Gemini and app passwords, readable only by the server account
```

`deploy/install.sh <DNS name>` builds and starts everything and refuses to start without `P11_ACCESS_PASSWORD`. Run it again after an update. Readings and items are kept in the Docker volume `p11_data`. Do not run `docker compose down -v`, because it deletes them. Logs: `docker compose -p p11 logs app`.

## Railway

The same Docker image runs on Railway. Copy `deploy/Dockerfile` to the project root before `railway up`. The service needs a volume at `/data` and the variables `PORT=8000`, `P11_DB_PATH=/data/p11.sqlite3`, `MQTT_CA_FILE=/srv/p11/emqx-ca.crt` and `RAILWAY_RUN_UID=0`, because Railway mounts volumes as root. Set `P11_ACCESS_PASSWORD` before creating the public domain. The MQTT keepalive is outbound traffic, so the service is not put to sleep.

## Settings

| Variable | Local default |
|---|---|
| `MQTT_HOST`, `MQTT_PORT` | `127.0.0.1`, `1883` |
| `MQTT_TLS` | `0`. Use `1` for a remote broker. TLS defaults to port `8883`. |
| `MQTT_CA_FILE` | System trust if unset. Set a local PEM path if an explicit CA is needed. |
| `MQTT_USERNAME`, `MQTT_PASSWORD` | Unset. Use the backend subscriber account for a remote broker. |
| `MQTT_CLIENT_ID` | Unset. Set a fixed ID to receive readings sent during a short interruption. |
| `P11_ACCESS_PASSWORD` | Unset, so no password is asked. |
| `P11_DB_PATH` | `data/p11.sqlite3` |
| `GEMINI_API_KEY` | Unset. Rule-based tips are used until it is set. |
| `GEMINI_MODEL` | `gemini-3.5-flash-lite` |

Keep the plain HTTP backend on loopback, except for the demo described above. On the internet use HTTPS and the password. It has no user accounts. The repository must contain no live MQTT passwords or API keys.

## Run the backend tests

```sh
python -m pip install -r requirements-dev.txt
python -m pytest -q
```

The automated suite tests input validation, API responses, the offline threshold, sensor faults, persistence across restart and storage advice with the AI call mocked. The local integration result is in `P11-Week5-Local-Test.json` in the handoff package.
