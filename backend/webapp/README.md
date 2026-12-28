# P11 Smart Box – web app

Mobile web app for the P11 Smart Food Storage Box (Team 27). It shows the data of one box from
the backend REST API (`GET /boxes/{device_id}/latest`, later `/history` and `/advice`).
Plain HTML, CSS and JavaScript: no build step, no libraries. The backend serves these files under `/app/` and the API at the same address (`/boxes/...`).

| File | Job |
|---|---|
| `index.html` | Home: the window into the box, latest reading, AI recommendation |
| `items.html`, `add-item.html`, `storage.html` | Food items: current, add, removed (`js/items.js`, `js/add-item.js`, `js/storage.js`) |
| `item.html`, `js/item.js`, `css/freshness.css` | One item: freshness estimate, own check, photo comparison, dates |
| `history.html`, `alerts.html`, `config.html` | Other screens |
| `css/app.css` | Colours and layout (phone first) |
| `css/scene.css`, `js/scene.js` | The lit box in the dark, shared with `/dashboard/`: lamp green-white = all good, orange = needs attention, off = waiting or offline. Endless motion uses only opacity and transform |
| `js/box.js`, `img/night-*` | The box in layers (floor, glass, food, lid), rendered in Blender in three lights. 41 common foods have a picture (list with English and Turkish names: `FOODS` in `box.js`); other foods get a label with their name |
| `css/motion.css`, `js/motion.js`, `js/nav.js` | Movement between screens and touch feedback |
| `css/live.css` | Charts and motion of live data, shared with `/dashboard/` |
| `js/config.js` | Settings: backend address, box ID, refresh time, firmware limits |
| `js/api.js` | Reads the backend (or a saved example in test mode) |
| `js/format.js` | Turns API fields into user text (pure functions, tested) |
| `js/home.js`, `js/history.js`, `js/alerts.js`, `js/config-page.js` | One script per screen |
| `js/chart.js` | Small SVG line chart: a missing value leaves a gap, gas is drawn without numbers |
| `js/prefs.js` | Alert preferences saved on the phone |
| `mock/` | Saved example responses for test mode |
| `test/test.html` | Tests for the texts, the food picture and the chart (open in a browser) |

## Run locally

```sh
python -m http.server 8765 --bind 127.0.0.1
```

Then open `http://127.0.0.1:8765/index.html?mock=ok` (test mode). Other examples:
`?mock=gas-warning`, `?mock=offline-sensor-error`, `?mock=404`, `?mock=real-esp32`.
Without `?mock=` the app calls the backend at `config.apiBase` (empty = same address).
Tests: `http://127.0.0.1:8765/test/test.html`.

Rules: values that are `null` are shown as "–", never as 0; the raw gas value is not shown
as a concentration (it is an ADC count, not ppm); the app never says that food is safe to eat.
