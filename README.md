# Disaster Early Warning Station

An Arduino-based monitoring station that detects **gas leaks, flames, motion and abnormal heat**, decides on its own which hazard is most urgent, warns with light and sound, and keeps a **power-loss-proof event log** in EEPROM.

Built step by step on a breadboard with a standard Arduino starter kit — every threshold in the code comes from measurements taken on the real sensors.

![Demo](media/demo.gif)

▶ Full demo with sound: [`media/demo.mp4`](media/demo.mp4)

---

## Features
- **Priority state machine** — `FLAME ALARM > GAS ALARM > WARNING > MOTION > NORMAL`; a higher hazard always overrides a lower one
- **Self-calibrating gas detection** — 2 min sensor warm-up, 60 s clean-air baseline, thresholds relative to that baseline, slow baseline tracking for room drift
- **False-alarm resistance** — 2 s confirmation time, hysteresis on every threshold, 5 s minimum alarm duration (no flicker). Breathing on the sensor does not trigger an alarm; striking a lighter gives a warning, not an alarm
- **Distinct alarm language** — each hazard has its own colour pattern and tone (see table below)
- **Event log ("black box")** — 112 events in a circular buffer in EEPROM, survives power cuts; each event stamped with boot number + uptime
- **Boot-time sensor check** — detects disconnected / shorted sensors and reports them on the LCD and in the log
- **16×2 LCD** with rotating pages: gas level vs. baseline, flame, temperature/humidity, motion, uptime

## Hardware
| Part | Role | Pin |
|---|---|---|
| Arduino Uno R3 | Controller | — |
| MQ-2 gas sensor module | LPG / butane / smoke | A0 |
| IR flame sensor module | Flame detection | A1 |
| HC-SR501 PIR | Motion | D2 |
| Push button *(optional)* | Silence / re-calibrate | D3 |
| DHT11 module | Temperature & humidity | D4 |
| RGB LED module (common cathode) | Status light | D5 / D6 / D9 (PWM) |
| Passive buzzer + 220 Ω | Alarm tones | D10 |
| 16×2 LCD with I2C backpack (0x27) | Display | A4 (SDA) / A5 (SCL) |

![Schematic](hardware/sema.png)

Schematic as [PDF](hardware/sema.pdf) / [SVG](hardware/sema.svg); generated from [`sema.py`](hardware/sema.py) (Python, schemdraw). Same-named blue labels are connected.

> **Pin choice note:** `tone()` uses Timer2, which breaks PWM on D3 and D11 — so the RGB LED sits on D5/D6 (Timer0) and D9 (Timer1).

## How it decides
| State | Trigger | Ends when | Light | Sound |
|---|---|---|---|---|
| NORMAL | — | — | dim green | silent |
| MOTION | PIR rising edge | after 1.5 s | blue | single chirp |
| WARNING | gas > baseline **+100** for 2 s, or temperature ≥ 45 °C | gas < baseline +60 | yellow | short beep every 5 s |
| GAS ALARM | gas > baseline **+250** for 2 s | gas < baseline +180 | red flashing | intermittent beep |
| FLAME ALARM | flame seen for 0.3 s | flame gone for 3 s | red/blue strobe | rising siren |

Thresholds were derived from measurements ([`docs/olcum-notlari.md`](docs/olcum-notlari.md)):

| Measurement (MQ-2, 10-bit ADC) | Value |
|---|---|
| Clean air (warmed up) | ≈ 68 |
| Breathing on sensor | ≈ +40 |
| Striking a lighter (peak, ~1 s) | ≈ +285 |
| Butane released at 5 cm (peak) | ≈ 755 |

The +100 warning level sits safely above breath; the 2 s confirmation filters out the brief spike of a struck lighter, while a real release trips the alarm in about 2 s.

## Event log
Serial Monitor (9600 baud), command `l` — example output:
```
===== OLAY KAYDI (eskiden yeniye) =====
1. #3 +00:00:01  ACILIS = 0
2. #3 +00:03:01  KALIBRE (taban) = 66
3. #3 +00:04:12  UYARI - GAZ (fark) = 132
4. #3 +00:04:14  GAZ ALARMI (fark) = 410
5. #3 +00:04:36  NORMALE DONUS (sure sn) = 24
```
`#3 +00:04:14` = 3rd boot, 4 min 14 s after power-on (there is no RTC yet). Each record is 9 bytes; `EEPROM.put/update` only rewrite changed bytes to limit wear.

Commands: `l` list log · `x` clear log · `z` boot/uptime · `s` silence · `b` show baseline & thresholds · `r` re-calibrate

## Repository layout
```
firmware/
  afet_istasyonu_asama1/   1 · raw sensor test & measurements
  afet_istasyonu_asama2/   2 · outputs: LCD pages, RGB LED, buzzer patterns
  afet_istasyonu_asama3/   3 · state machine, baseline, hysteresis
  afet_istasyonu_asama4/   4 · EEPROM event log
  afet_istasyonu_asama5/   5 · FINAL — button + boot-time sensor check
hardware/                  schematic (PNG / PDF / SVG / source)
docs/                      measurement notes & development log (Turkish)
media/                     demo video and GIF
```
Each stage builds on the previous one; **`afet_istasyonu_asama5` is the version to upload.**

## Build it
1. Wire as in the schematic (all module VCC → 5V, all GND common).
2. Arduino IDE → Library Manager: **DHT sensor library** (Adafruit), **Adafruit Unified Sensor**, **LiquidCrystal I2C** (Frank de Brabander).
3. Open `firmware/afet_istasyonu_asama5/afet_istasyonu_asama5.ino`, select *Arduino Uno*, upload.
4. Wait ~3 min (warm-up + calibration) without gas or breath near the MQ-2. The LED turns dim green when ready.

## Lessons learned
- If a sensor reads a rail value (0 / 1023 / `nan`), check power and common ground first — code last.
- Opening the Serial Monitor resets an Uno; calibration restarts.
- MQ-2 needs burn-in and gives no ppm without calibration → relative thresholds are the honest approach.
- An IR flame module may only expose a digital output (≈1010 ↔ ≈37); treat it as on/off.

## Roadmap
- DS3231 RTC for real timestamps (I2C, shares the LCD bus)
- Op-amp (LM358) microphone stage for sound-level events
- ESP32 port with Wi-Fi notifications

## License
[MIT](LICENSE)
