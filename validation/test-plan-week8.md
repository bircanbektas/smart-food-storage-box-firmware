# Week 8 test plan (firmware 0.3.0-dev)

Prepared by: Bircan Bektaş, Muhammet Egehan Kırmızı · 20.12.2026
Goal: prove the "Not verified yet" and "Partly verified" items in the
`P11_Requirements_Verification_v1.docx` table with real measurements. After each test, write the
result in the tables at the end of this file; we update the table and the Week 8 report from them.

> **Results (27.12.2026):** T1 and T2 passed on the bench (`hardware-test-2026-12-22.md`);
> T5 was done as the overnight test and the home refrigerator test
> (`overnight-test-2026-12-23.md`, `fridge-test-2026-12-26.md`); the battery part of T7 is in
> `battery-enclosure-test-2026-12-26.md` (current not measured yet). T3, T4 and T6 are still open.

| Test | Requirement | Time | Waiting for |
|---|---|---|---|
| T1 Button | HR6 | 10 min | – |
| T2 Sensor fault | F6 | 15 min | – |
| T3 Temperature accuracy | P1 | room 30 min + fridge 1 hour | Reference thermometer |
| T4 Humidity accuracy (salt test) | P2 | setup 15 min + at least 4 hours waiting | – |
| T5 Running in the fridge | HR3, HR4, HR9, F1, F4 | 1 day | Umut / Mert (backend must stay up) |
| T6 Food test | P3, F3 | 2–5 days | T5 must be finished |
| T7 Current and battery | P4, HR8 | 1 hour | Sefa (battery problem) |

## Before every test

- **Remove the gas sensor (MQ-135) for T1–T4.** Its heater is always on (about 0.75 W) and warms
  the AHT20 next to it, which spoils the temperature reading.
- Note every reading with its time and take photos. Save the serial monitor output to a file.
- The board, sensors and cables must not touch the food. Food used in the test is **not eaten**.

## T1 – Button (HR6)

Profile: `esp32-bench` (10 s sleep).
1. While the board is asleep (display off), press the button. Repeat 5 times.
2. **Expected:** on every press the display turns on, shows the values for about 10 s, then turns
   off. The serial monitor shows `"trigger":"button"`.
3. Bonus: press once more with the `esp32-bench-mqtt` profile; ask Umut to check the record with
   `trigger: button` in the backend.

## T2 – Sensor fault (F6)

Profile: `esp32-bench`.
1. With the board running, see the normal values.
2. While the board is asleep, unplug the cable of the AHT20/BMP280 module.
3. **Expected:** on the next reading `"status":"sensor_fault"`, temperature and humidity `null`
   (**no** fake 0 °C), `! SENSOR ERROR` on the display.
4. Plug the cable back in. **Expected:** the values come back on the next readings.

## T3 – Temperature accuracy ±0.5 °C (P1)

Needed: **a reference thermometer.** Because the target is ±0.5 °C, the reference itself must be
accurate to at least ±0.2 °C. Cheap household thermometers are usually ±1 °C, not enough to prove
the target; ask the lab for a calibrated digital thermometer.
Profile: `esp32-bench`, MQ-135 removed.

1. **Room:** put the tip of the reference 1–2 cm from the AHT20 (not touching). Keep your hands,
   the laptop and sunlight away. Wait 15 min.
2. Write down the board's value (serial monitor) and the reference at the same time, 10 times,
   1 minute apart.
3. **Fridge:** put the setup in the fridge; the USB cable can go through the door seal. Wait 30 min,
   then take 10 readings the same way.
4. Calculation: difference = board − reference. Find the average and the largest difference.
   **Pass:** all differences within ±0.5 °C.

## T4 – Humidity accuracy ±3 % RH: salt test (P2)

Idea: **saturated salt water** in a closed jar keeps the air at about **75 % RH** at room
temperature. No expensive reference device is needed.
Needed: a glass jar with a lid, table salt, water, a small dish, tape or modelling clay.
Profile: `esp32-bench`, MQ-135 removed.

1. Put salt in the small dish and add a little water until it looks like wet sand.
   **Undissolved salt must stay at the bottom.**
2. Put the dish in the jar. Only the sensor module goes inside the jar, connected to the board with
   long cables; the ESP32 stays outside (its heat must not affect the reading). The sensor must
   not touch the salt or the water.
3. Seal the place where the cables pass with tape or modelling clay.
4. With a stable room temperature, wait **at least 4 hours** (overnight is better).
5. At the end take 10 readings, 1 min apart. **Expected:** about 75 % RH.
   **Pass:** average between 72 and 78 % RH.

## T5 – Running in the fridge (HR3, HR4, HR9, F1, F4)

Profile: **`esp32-fridge-test`** (new). Real sensors, display, MQ-135 and MQTT; the **normal
30-minute cycle**, gas every 60 minutes.

Before:
- **Tell Umut and Mert:** the backend must stay up during the test. Readings arriving while it is
  down may not be stored.
- Wi-Fi: a phone hotspot will not stay on for days, so put the home **2.4 GHz** Wi-Fi in
  `config/secrets.h` (this file never goes into git).
- Power: a phone charger + USB cable (through the door seal). No computer needed.

1. Put the board and the sensors in an empty, closed glass container and the container in the fridge.
2. Run it for one day. The next day ask Umut for the History records.
3. **Check:**
   - Do records arrive about every 30 minutes, are any missing? (HR9, F4)
   - **Does Wi-Fi work from inside the fridge?** The metal body of the fridge can weaken the
     signal. If no records arrive, that is a finding; write it in the report. (HR4)
   - Is the temperature about 2–6 °C? If the fridge is below 8 °C, **no** warning must come. (HR3, F1)
   - Is the inside of the container warmer than the fridge because of the MQ-135 heater? This
     shows why the switch that turns the heater on only while measuring is needed.
4. After taking the board out of the fridge, unplug it first and do not touch the electronics for
   30 min (water can condense on a cold board).

## T6 – Food test (P3, F3)

Profile: `esp32-fridge-test`. Start after T5 has finished without problems.

**Important:** the gas sensor learns its normal level during the first 3 gas readings (about
3 hours). During this time the container must be **empty and in clean air** (lesson from 11.12).
Only put the food in after that.

1. Start with an empty container and wait 3 hours.
2. Put the food in and close the lid. Suggested foods:
   - **Raw chicken or fish** (a small piece): gives off ammonia while spoiling; the MQ-135 reacts well to it.
   - **Banana or strawberries:** slower, weaker effect.
3. Every day at the same time open the lid **briefly**: note the smell and look, take a photo.
   Also write down when you opened the lid (opening changes the air).
4. **"Spoiled" decision:** two people decide together from smell and look. Write down the time.
5. Find in the backend records when the warning (alarm_mask 16) started, and compare.
6. **Control test:** fresh food stays in the fridge for 1 day; **no** warning must come
   (false-alarm check).
7. Spoiling in a fridge takes days. If there is not enough time, do the same test with the
   container closed at room temperature for 1–2 days and say so separately in the report.
8. At the end, throw the food away in a closed bag, wash the container with detergent, wear gloves.

**Spoilage detection rate** = spoiled samples that raised a warning / all spoiled samples.
At least 7 spoiled samples are needed to prove the 85 % target; with few samples the result is
only an **indication**. Say this honestly in the report.

## T7 – Current and battery (P4, HR8) – waiting for Sefa

Once the battery problem is solved, together with Sefa: measure the current while asleep and awake
with a multimeter in series, then calculate the daily consumption and the battery life. Details
will be added once the circuit is known.

---

## Result tables (fill in during the test)

### T3 – Temperature

| Place | Time | Board (°C) | Reference (°C) | Difference |
|---|---|---|---|---|
| Room | | | | |
| Fridge | | | | |

Average difference: ____ · Largest difference: ____ · Result: Pass / Fail

### T4 – Humidity (salt test)

Jar closed at: ____ · Room temperature: ____

| Time | Board (% RH) |
|---|---|
| | |

Average: ____ · Result: Pass (72–78 %) / Fail

### T5 / T6 – Fridge and food

| Date, time | What was done / seen | Board values (°C, % RH, gas) | Warning (alarm_mask) | Photo |
|---|---|---|---|---|
| | | | | |

### T1, T2 – Button and sensor fault

| Test | Expected | Seen | Result |
|---|---|---|---|
| T1 Button (5 presses) | Display on for ~10 s on every press | | |
| T2 Sensor unplugged | sensor_fault, values null | | |
| T2 Sensor plugged back in | Values come back | | |
