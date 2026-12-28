# Smart Food Storage Box — ESP32 prototype firmware

**Version:** 0.3.0-dev · **Updated:** 27.12.2026 · **Target:** classic ESP32-WROOM-32 development board
**Project:** XXX497 Engineering Design, P11, Team 27 (İstanbul Okan University)

A battery-powered food storage box that measures temperature, humidity and spoilage gases
inside the container and sends warnings to a phone app. This repository is the ESP32
firmware of the module on the lid.

## Photos

| Closed box | Inside the module |
|---|---|
| <img src="docs/images/box-closed.jpg" alt="Closed box: the 3D-printed module on the lid, display readable through the window" width="380"> | <img src="docs/images/module-inside.jpg" alt="Open module: batteries, charger/boost module, ESP32 and wiring" width="380"> |
| The 3D-printed module on the lid; the display reads through the window (22.8 °C, 44 %). | Left bay: 2 × 21700 cells and the J5019 charger/boost module. Right bay: ESP32, sensors and wiring. |

| First prototype (breadboard) | CAD model |
|---|---|
| <img src="docs/images/breadboard.jpg" alt="Breadboard prototype: ESP32, AHT20+BMP280, MQ-135, OLED and button" width="380"> | <img src="docs/images/cad-model.jpg" alt="Fusion 360 CAD model of the lid module" width="380"> |
| ESP32, AHT20 + BMP280, MQ-135, OLED and button. The OLED shows "! TOO WARM". | Fusion 360: module with a display window and a threaded sensor sleeve. |

| App: box in the fridge | App: fridge test chart |
|---|---|
| <img src="docs/images/app-home.jpg" alt="Web app: All good, 6.3 °C, battery 90 %" width="260"> | <img src="docs/images/app-history-fridge.jpg" alt="Web app: 24 h temperature, humidity and gas chart" width="260"> |
| Fridge test (27.12.2026): 6.3 °C, "All good", battery 90 %. | 24 h chart: from room temperature down into the fridge, humidity and gas. |

The web app and the backend (Umut Varol, Mert Erden) are a separate project; this
repository only contains the device firmware. Test records are in `validation/`.

v0.1.0 was prepared with support from a mechatronics engineer outside the team. From
v0.2 on, the embedded team (Bircan Bektaş, Muhammet Egehan Kırmızı) adapted it to the team
decisions and developed it further. The step-by-step list of changes is in `CHANGELOG.md`.

## 1. How it works

The board does not run all the time; for battery life it uses a **deep-sleep cycle**:

```text
wake up (every 30 min) → read temperature/humidity/pressure → (every 2nd wake) heat the MQ-135 for 90 s and read it
→ evaluate → show on the OLED for ~10 s (on button press) → send as JSON → deep sleep
```

- In deep sleep the ESP32's normal RAM is erased; after waking up the program starts again
  from `setup()`. The wake-up counter and the warning counters are kept in **RTC memory**
  (`RTC_DATA_ATTR`), which survives deep sleep.
- **Warning rule:** a warning starts when temperature or humidity is outside the limits on
  **2 readings in a row** (≈ 30 min with the 30 min cycle). A single change (e.g. opening the
  lid) does not raise it. The warning clears after **2 normal readings in a row** that are back
  inside the limit by the hysteresis margin (temperature: raised above 8.0 °C, cleared at ≤ 7.5 °C).
- **Gas rising (v0.3):** during its first 3 gas readings the box learns its own "normal air"
  value (baseline); if the value is **30 % above** the baseline on 2 gas readings in a row,
  `alarm_mask` 16 is set and the OLED shows "! GAS RISING". The baseline follows slow changes
  and is frozen while gas is high. Settings are in `config/AppConfig.h`.
- **Sensor fault:** if temperature/humidity cannot be read, `sensor_fault` is reported; no fake
  values are produced, and an active warning is not cleared because a sensor was disconnected.
- **Button (GPIO33):** a press wakes the board at once; it measures and shows the values on the
  OLED for ~10 s. This extra reading does not count for the "2 readings in a row" rule; the board
  then sleeps only for the rest of the 30 min period. The display only turns on with the button
  (saves battery). Build without a button with `SMARTBOX_BUTTON=0`: the display then turns on
  after every reading.
- **Sending:** every wake-up prints one JSON line on the USB serial port. With `SMARTBOX_MQTT=1`
  the same JSON goes to the backend over Wi-Fi + MQTT (backend format v0.2 with `device_id` and
  `trigger`; topic `p11/box/{device_id}/telemetry`, QoS 1). The board waits for the broker's
  confirmation (PUBACK), disconnects, switches Wi-Fi off and sleeps. Details: section 5.
- **Offline queue (27.12.2026):** a reading that gets no PUBACK is stored in RTC memory (up to 6)
  and sent at the next connection, oldest first, with its real age in `sample_age_ms`
  (`lib/SmartBoxCore/src/OfflineQueue.h`, `docs/MQTT_MESSAGE_FORMAT.md` section 7).
- **Battery voltage:** 2 × Molicel 21700 cells (4000 mAh each) in parallel; the voltage is read
  through a 2 × 220 kΩ divider on GPIO35 (`SMARTBOX_BATTERY_ADC=1`, calibrated ratio 1.96).

**Tested (December 2026):** real broker (EMQX, TLS) → backend → web app end to end (23.12);
overnight test with the 30 min cycle, 18/18 readings (23./24.12); running on battery in the
closed enclosure (26.12); home refrigerator test, none of 27 readings lost (26./27.12);
offline queue, 2 readings stored without a connection and sent later (28.12).
Details in `validation/`.

**Limits of this version:** the offline queue holds at most 6 readings, and a reset or power loss
empties it; late readings show the correct time in the app only after a backend change.
There is no food-spoilage classification or shelf-life estimate; battery life (target ≥ 2 weeks)
is only calculated, not measured. The `monitoring` status only says that the storage
conditions are inside the limits; it does not mean "the food is safe to eat". The MQ-135 value
is a raw ADC value; it is not converted to ppm or to a spoilage decision.

## 2. Build profiles

| Profile | What it does | Sleep |
|---|---|---|
| `esp32-sim` | No sensors or display needed; sample data scenario (`simulated: true`) | 10 s (easy to watch) |
| `esp32-hardware` | Real AHT20 + BMP280 and OLED | 30 min |
| `esp32-bench` | Bench test: real sensors and OLED | 10 s |
| `esp32-bench-gas` | Bench test + MQ-135 (module always on 5 V, 2 s wait) | 10 s |
| `esp32-bench-mqtt` | Bench test + every reading sent to the broker over MQTT (needs `config/secrets.h`) | 60 s |
| `esp32-bench-battery` | Bench test of the battery voltage reading, no MQTT | 10 s |
| `esp32-fridge-test` | Full system with the normal cycle (sensors, OLED, MQ-135 with heater switch, MQTT) | 30 min |
| `esp32-fridge-battery` | `esp32-fridge-test` + battery voltage | 30 min |
| `esp32-box-fast` | Full system, fast cycle for tests and the demo (gas warm-up 5 min) | 150 s |
| `esp32-box-fast-battery` | `esp32-box-fast` + battery voltage | 150 s |
| `esp32-heater-test`, `esp32-heater-repeat` | MQ-135 heater switch tests | – |
| `esp32-wifi-demo` | Stays awake; local HTTP API on the same Wi-Fi network, sample data | No sleep — demo only, not battery friendly |

### A. Try it with only an ESP32

1. Install VS Code and the PlatformIO IDE extension and open the folder that contains `platformio.ini`.
2. In the PlatformIO terminal:

```sh
pio settings set enable_telemetry No
pio run -e esp32-sim -t upload
pio device monitor -b 115200
```

Expected output (every 10 seconds):

```text
# SmartBox 0.3.0-dev - storage conditions prototype
# Wake-up #1
{"schema_version":"1.0","firmware_version":"0.3.0-dev","simulated":true, ... "status":"monitoring", ...}
# Deep sleep for 10 s
# SmartBox 0.3.0-dev - storage conditions prototype
# Wake-up #2
...
```

The `Wake-up` number going up each time shows that RTC memory is kept during sleep.
The USB cable must support data.

### B. With real sensors

First check the connections in `docs/HARDWARE.md`, then:

```sh
pio run -e esp32-hardware -t upload
pio device monitor -b 115200
```

Without a sensor no fake data is produced; you see `sensor_fault`. A missing BMP280 or display
does not stop temperature/humidity monitoring. The MQ-135 and the battery reading are off by default.

**Safety:** never power the board from USB and from the battery boost output (VIN) at the same
time. Disconnect the battery before uploading over USB.

### C. Test on a PC (no ESP32 needed)

Requires Python 3 and a C++17 compiler (g++, clang++ or zig).

```sh
python tools/test_native.py
```

On Windows without a compiler: `pip install ziglang`, then create a `zigcxx.cmd` file containing
`@python -m ziglang c++ %*` and set the `CXX` environment variable to its path. If the folder
path contains non-English characters, copy the project to a path with English characters and
run it there. This test runs the hardware-independent C++ core (currently 63/63 tests); it does
not check I2C/ADC/Wi-Fi or power consumption.

## 3. Settings

`config/AppConfig.h`:

| Setting | Value | Meaning |
|---|---:|---|
| Temperature low / high limit | 0 / 8 °C | Example value for cold storage |
| Temperature hysteresis | 0.5 °C | How far the value must come back before the warning clears |
| Humidity low / high limit | 20 / 95 % RH | Example value |
| Humidity hysteresis | 3 points | e.g. a high-humidity warning can clear at 92 % or below |
| Readings in a row to raise a warning | **2** | `readingsToRaise` — 1 = at once, 3 ≈ 60 min |
| Normal readings in a row to clear it | **2** | `readingsToClear` |
| Wake-up interval | 30 min | `kWakeIntervalMinutes` |
| Gas reading | every 2nd wake-up (60 min) | `kGasEveryNthWake` |
| Gas warm-up after power-on | 30 min | `kGasWarmupMinutes` (5 min in the fast profiles) |
| OLED on-time | 10 s | `kScreenOnMs` |
| Data counted as stale | 15 s | Only used by the Wi-Fi demo loop |

The limits are not validated for specific foods.

`config/DeviceConfig.h` contains the pins, I2C addresses and feature switches:

| Switch | Default | Function |
|---|---:|---|
| `SMARTBOX_SIMULATION` | 1 | Sample data source |
| `SMARTBOX_OLED` | 0 | 1 in the `esp32-hardware` profile |
| `SMARTBOX_WIFI` | 0 | Only `esp32-wifi-demo`: local HTTP API |
| `SMARTBOX_MQ135` | 0 | Real MQ-135 heater and ADC input |
| `SMARTBOX_MQ_WIRING_CONFIRMED` | 0 | Stops the build until the MQ-135 wiring has been checked |
| `SMARTBOX_BATTERY_ADC` | 0 | Battery voltage through an external divider |

Turn features on with `-DSWITCH=1` in the `build_flags` of the profile in `platformio.ini`.
The MQ-135 cannot be used together with the Wi-Fi demo profile (the build stops).

## 4. Demo scenario (`esp32-sim`)

The scenario advances **by reading number** and repeats every 16 readings
(one reading every 10 s on the device → ~3 minutes):

| Reading no. | Example event | Expected status |
|---|---|---|
| 1–2 | 4 °C, 65 % RH | `monitoring` |
| 3 | A single 10 °C | `monitoring` (a short spike is ignored) |
| 5–7 | 10 °C | `condition_warning` on reading 6 |
| 8–9 | Back to 4 °C | `monitoring` on reading 9 |
| 10 | Temperature cannot be read | `sensor_fault` |
| 11 | Valid data | `monitoring` |
| 12–14 | Humidity 98 % | `condition_warning` on reading 13 |
| 15–16 | Humidity 65 % | `monitoring` on reading 16 |

## 5. Sending with MQTT (`esp32-bench-mqtt`)

1. Copy `config/secrets.example.h` to `config/secrets.h` and fill it in: Wi-Fi name/password
   (2.4 GHz, WPA2; a phone hotspot works, eduroam does not), broker address, port,
   username/password and the broker's CA certificate (PEM). `secrets.h` is in `.gitignore`;
   passwords are never posted in a group chat and never go into the code.
2. Upload and watch:

```sh
pio run -e esp32-bench-mqtt -t upload
pio device monitor -b 115200
```

Expected output (every 60 s):

```text
# Wake-up #1
{"schema_version":"1.0","firmware_version":"0.3.0-dev","device_id":"p11-box-24A1609C2B3C","trigger":"timer","simulated":false, ...}
# Wi-Fi: connected, IP 192.168.1.23 (2150 ms)
# MQTT: connecting to <broker>:8883 (TLS) as p11-box-24A1609C2B3C
# MQTT: published to p11/box/p11-box-24A1609C2B3C/telemetry, PUBACK received
# Deep sleep for 60 s
```

`PUBACK received` = the broker received and confirmed the message. Error lines:
`Wi-Fi: no connection` (network name/password, 2.4 GHz), `connect failed (error -X, broker code 5)`
(5 = username/password rejected; a negative error = network/TLS/certificate problem),
`no PUBACK` (the broker did not confirm). The `device_id` is built from the ESP32's MAC address
and does not change after a reset. Without a CA certificate TLS is not used (local test broker
only, port 1883). Every step has a time limit (Wi-Fi 15 s, broker 5 s); without a network the
board gives up and sleeps.

## 6. Wi-Fi demo (local API)

Copy `config/secrets.example.h` to `config/secrets.h` and enter the SSID and password only on
your own computer (the file is in `.gitignore`).

```sh
pio run -e esp32-wifi-demo -t upload
pio device monitor -b 115200
```

With the phone on the same network, open the address printed on the serial port:
`http://DEVICE_IP/api/v1/status`. There is no authentication and no TLS; it is only for demos
on a trusted local network. The product itself communicates over MQTT (team decision, Week 3).

## 7. Project structure

| Location | Responsibility |
|---|---|
| `src/main.cpp` | Deep-sleep cycle (and the Wi-Fi demo loop) |
| `src/SensorService.*` | AHT20/BMP280 reading, MQ-135 heating + reading, battery voltage, sample data |
| `src/DisplayService.*` | OLED and its on-time |
| `src/MqttService.*` | Wi-Fi + MQTT sending (QoS 1, wait for PUBACK) with the offline queue, device ID |
| `src/NetworkService.*` | Wi-Fi demo only: local HTTP API |
| `lib/SmartBoxCore/src/SmartBoxCore.*` | Data validation, "N readings in a row" rule, hysteresis, gas rule, states, RTC save |
| `lib/SmartBoxCore/src/Telemetry.cpp` | JSON output with a fixed buffer |
| `lib/SmartBoxCore/src/OfflineQueue.h` | Queue of unsent readings in RTC memory |
| `config/` | Limits, timings, pins; `secrets.h` = local Wi-Fi and broker details (never in git) |
| `test/native/`, `tools/` | PC tests and scenario tool |
| `docs/` | Wiring, architecture, JSON format, validation, photos |
| `validation/` | Lab and field test records |

## 8. Validation and next steps

The checks are described in `docs/VALIDATION.md` and the test records in `validation/`
(PC tests 63/63; all ESP32 profiles build). A successful build is not a hardware test.

Next steps: check the time of late readings with the backend change, measure the current while awake and asleep to calculate the battery life, a longer
refrigerator run down to about 4 °C, and a gas test with real food.
