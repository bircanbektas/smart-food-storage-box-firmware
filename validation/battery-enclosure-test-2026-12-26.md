# Battery and enclosure test – 26.12.2026

Embedded team: Bircan Bektaş, Muhammet Egehan Kırmızı. Electronics, power and measurements:
Sefa Bahçeci. Enclosure: MHD Walid Mriri, Sadi Damseh. Firmware 0.3.0-dev, phone hotspot,
backend on Railway.

**Goal:** run the box on its own battery for the first time, calibrate the battery measurement and
check the electronics inside the printed enclosure.

## Power hardware

- Two 21700 Li-ion cells in **parallel** (1S, max 4.2 V).
- **J5019 module:** TP4056 charger and an adjustable boost converter on one board. Boost output →
  ESP32 **VIN** (5 V input of the DevKit), GND → GND.
- Battery divider: battery (+) → 220 kΩ → GPIO35 → 220 kΩ → GND. It draws only about 8 µA from
  the battery (3.5 V / 440 kΩ).

## 1. Safety checks before connecting the battery (Sefa, multimeter)

| Check | Result |
|---|---|
| Cells equal before paralleling | Cells already connected in parallel, so the levels are equal |
| Polarity of the cells and the module | Correct |
| Short circuit (continuity mode) between + and − | None |
| Boost output without load | **5.4 V** (adjustable); lowered by Sefa to **5.135 V** (MQ-135 heater is rated 5.0 ± 0.1 V, OLED on VIN) |
| Boost output goes to VIN, not 3V3 | Correct |
| Battery voltage | 3.487 V (low; about 10–20 % charge) |

Rule kept: the ESP32's own USB and the boost output are never connected to VIN at the same time.

## 2. Battery measurement calibration (board on USB, battery connected to the divider only)

Firmware profile `esp32-bench-battery` (reading every 10 s, no MQTT). A serial line
`# Battery: GPIO35 … mV -> battery … V` was added for the calibration.

| Step | GPIO35 (ESP32 ADC) | battery_v | Multimeter |
|---|---|---|---|
| Divider not connected | 142 mV (ADC floor) | null (below the valid range 2.0–4.3 V, by design) | – |
| Divider connected, ratio 2.0 | 1777 mV | 3.56 V | battery **3.487 V**, GPIO35 **1.728 V** |
| After calibration, ratio **1.96** | 1771–1777 mV | **3.47–3.48 V** | 3.487 V |

- Real divider ratio: 3.487 / 1.728 = 2.018 (resistor tolerance). The ESP32 ADC read the pin
  2.8 % too high. Together the first reading was **+2.1 %** too high.
- New ratio 3.487 / 1.777 = **1.96** (`config/DeviceConfig.h`) corrects both; remaining error
  about **0.01 V (0.3 %)**.
- Finding on the way: at one point the midpoint measured only 0.4 V when connected to GPIO35.
  The USB cable had come loose and the ESP32 was **unpowered**; an unpowered chip's input
  protection pulls its pins low. After reconnecting USB the reading was correct. The 220 kΩ
  resistors limit this current to about 14 µA, so no damage.

## 3. Running on the battery

1. Firmware `esp32-fridge-battery` (normal 30 min cycle + battery_v) uploaded on USB: first
   reading 3.48 V, Wi-Fi 0.4 s, PUBACK. **First real battery voltage stored in the backend.**
2. USB removed, boost output connected to VIN: the board started from the battery and the next
   reading reached the app ("Updated just now").
3. A button press right after power-on did nothing: the box was still awake (90 s gas heating);
   the button only wakes a sleeping box (by design). After the reading was sent, the press
   turned on the display as expected.

Result: the full chain **battery → J5019 boost → ESP32 → phone hotspot → EMQX → backend → app**
works without USB.

## 4. Electronics in the printed enclosure

| Check | Result |
|---|---|
| Display readable through the window in the cover | Yes |
| Reading reaches the app with the electronics in the enclosure | Yes ("Updated just now") |
| Temperature / humidity close to the values before closing | not recorded |
| Enclosure does not get warm after 5 min | not recorded |

## 5. Firmware for the home refrigerator test and the presentation

Profile `esp32-box-fast-battery` uploaded at the end: wake-up every 150 s, gas every 5 min (90 s
heating each), 5 min gas warm-up, battery_v, phone hotspot. First reading: battery 3.48 V, Wi-Fi
0.4 s, PUBACK, deep sleep 150 s. The normal 30 min cycle was already shown in the overnight test
(23./24.12). The fast cycle drains the battery faster, so the cells must be charged first.

## Open points

1. Charge the cells to 4.1–4.2 V before the refrigerator test and the presentation.
2. Charging while the box runs: the TP4056 has no power-path circuit, so the battery charges and
   powers the box at the same time; the "full" LED may not turn on. To be confirmed on the module.
3. Battery life (≥ 1 week target) is still only estimated; current not measured yet.
