# Wiring plan (v0.2, updated 27.12.2026)

The target board is the classic ESP32-WROOM-32 development board from the BOM (`esp32dev`).
The pins are the same as the preliminary pin assignment in the Week 4 report. This plan was
first written before the exact board model and Sefa Bahçeci's circuit diagram were available;
the notes marked **Update** describe the prototype as it was built and tested in December 2026.
Check the USB-UART chip, the 30/38-pin layout and the on-board voltage regulator of your board.

## Pins

| Signal | ESP32 GPIO | Connection / condition |
|---|---:|---|
| I2C SDA | 21 | Shared data line of AHT20, BMP280 and OLED |
| I2C SCL | 22 | Shared clock; 100 kHz |
| MQ135 AO | 34 | ADC1, input only; through the divider below |
| Button | 33 | One leg of the button to GPIO33, the other to GND; internal/RTC pull-up; wakes the board from deep sleep |
| Battery voltage | 35 | ADC1, input only; through a resistor divider (see "Battery and power") |
| MQ135 heater switch | 25 | Input of an external switch driven with 3.3 V logic; an external pull-down is required |
| GND | GND | Common reference of all supplies and modules |

| I2C part | Address in the firmware |
|---|---|
| AHT20 | `0x38` |
| BMP280 | `0x76` first, then `0x77` |
| SSD1306 OLED | `0x3C` (confirmed on the bench) |

The pull-up resistors of the I2C lines must go to 3.3 V. If a module has pull-ups to 5 V, do
not connect it directly to the ESP32. Check that the combined AHT20/BMP280 board really
contains both sensors, and check the module's supply and input levels.

**Update:** the AHT20 + BMP280 board is powered from 3V3.

### OLED (bench test, 01.12.2026)

The display used is a **0.91" SSD1306, 128 × 32 pixels** (the BOM says 0.96" / 128 × 64;
the BOM should be corrected). The display size is set with `kOledWidth` / `kOledHeight` in
`config/DeviceConfig.h`.

- **Powered with 3.3 V, this module showed nothing**: the chip accepted I2C commands
  ("phantom power" partly through the SDA/SCL pull-ups), but the panel stayed dark and the bus
  sometimes failed. Powered with **VCC → VIN (5 V)**, the display worked.
- Before powering it with 5 V, a safety check was done: with SDA/SCL disconnected from the
  ESP32, the module was powered with 5 V and the voltage on its SDA and SCL pins was measured
  (**3.26 V**). Because it does not exceed 3.3 V (the pull-ups go to the module's own 3.3 V
  regulator), SDA → GPIO21 and SCL → GPIO22 were connected. **Repeat this measurement with a
  different OLED module;** if it is close to 5 V, a level shifter is needed.

## MQ135 branch (off by default)

The MQ135 heater is not powered from a GPIO. It uses a separate 5 V supply that can deliver
enough current and an external load switch suitable for the ESP32 logic level. This switch
controls only the MQ135 branch, not the ESP32's own supply. The EN line needs an external
pull-down: the firmware cannot guarantee the pin level during power-up and reset. This pin
plan assumes an active-HIGH EN; the real module must match this. In deep sleep the ESP32 pins
can float; the pull-down keeps the heater off while sleeping.

**Update:** the heater switch was built as a high-side switch with a BC547 and a BC327
(Sefa Bahçeci) and tested on the bench (22.12.2026).

The AO output of an MQ135 module running on 5 V is not connected directly to the ESP32 ADC:

```text
MQ135 AO — 100 kohm — GPIO34 — 100 kohm — GND
```

This divider brings 5 V down to about 2.5 V. Measure the resistor tolerance, the output
impedance and the real maximum AO voltage; design a suitable RC filter/buffer if needed.
Using ADC1 avoids sharing ADC2 with Wi-Fi. A saturated ADC reports a gas fault; this draft has
no extra circuit that reliably detects a disconnected analog cable.

With the MQ135 enabled, the firmware turns the heater on only for a gas reading: on every 2nd
wake-up (every 60 min) it heats for 90 s, then reads and turns the heater off (power budget).
Before a new sensor is used, the first preheating defined by the manufacturer (Winsen manual:
more than 48 hours) must be done on the bench, independently of this firmware. Whether 90 s is
enough for a stable reading is checked during testing.

There is no conversion of the raw count to ppm and no mapping to the spoilage of a specific
food. The MQ135 only gives a raw signal that reacts to several gases. Without calibration and
experiment data labelled by food type, no shelf-life classification is added.

## Battery and power

The BOM assumed two 3000 mAh cells in **1S2P**, i.e. in parallel. A series 2S pack does not
fit this charging/power assumption. With suitable, matched cells and pack protection this
gives about 3.7 V nominal / 6000 mAh. This is not a guarantee of battery life. A protection
circuit does not replace the charging circuit, and a charging circuit does not always include
cell protection or load sharing.

**Update (26.12.2026), as built:**
- Cells: **2 × Molicel 21700, 4000 mAh each, in parallel** (1S, about 8000 mAh, 4.2 V full).
- Charger + boost: **J5019** module (TP4056 charger and adjustable boost on one board). The boost
  output goes to the ESP32 board's VIN; it was set from 5.4 V down to **5.135 V** (Sefa Bahçeci).
- The J5019 has no power path: while charging, the battery charges and powers the box at the
  same time. Charging while running was confirmed on 26./27.12.2026.
- **Never power VIN from the boost output and the board's USB at the same time.** Disconnect the
  battery before uploading over USB.
- Battery voltage: battery + → **220 kohm → GPIO35 → 220 kohm → GND** (about 8 µA). Calibrated
  against a multimeter: ratio **1.96** in the firmware (`kBatteryDividerRatio`), which corrects
  both the resistor tolerance and the ESP32 ADC error. Valid range 2.0–4.3 V; outside it
  `battery_v` is `null`.

Original checklist (still valid for other modules):
- Confirm the 1S end-of-charge voltage, the over-discharge/over-current protection and the 5 V
  output capacity.
- Power the 5 V input of the ESP32 development board as shown in its schematic; never put 5 V on
  the 3V3 pin.
- The logic/supply domain of the ESP32 module is 3.3 V; the development board's 5 V input is different.
- Check the board's power path before connecting USB and an external 5 V together.
- Check per module whether power path / load sharing is supported for running while charging.
- The battery is measured at the battery + terminal (B+/BAT+ of the charger), not at the
  boost's 5 V output. An optional 100 nF capacitor can be placed between GPIO35 and GND.
- The battery reading is off by default; it is enabled after the circuit is built and compared
  with a multimeter.

## Mechanical layout

Pictures do not replace dimensional checks or a wiring diagram. Check that the sensors sample
the air of the food compartment, that MQ135/ESP32 heat does not bias the AHT20, that
condensation cannot reach the electronics compartment and that the battery is kept separate.
A PTFE membrane may limit liquid ingress but must not block the air path to the sensors.
By team decision the food container is **glass** (matches the BOM; the design file still says
PP and will be updated); the lid seal and food-contact suitability are independent of the firmware.

## Open points in the BOM

The button was removed in Week 4 and came back on 01.12.2026 (GPIO33); a button line should be
added to the BOM. The exact protection, heater switch and display modules must be listed. The
LED and buzzer are optional and not driven in this firmware. The vacuum pump was removed from
the scope. BMP280 pressure is recorded but not used for warnings.
