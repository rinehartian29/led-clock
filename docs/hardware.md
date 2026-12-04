# Hardware

## Parts

| Part | Details |
|---|---|
| Microcontroller | ESP32 DevKit V1 (ESP-WROOM-32, CP2102 USB-to-serial, USB-C) |
| LEDs | WS2812B addressable strip, GRB order, 142 LEDs total |
| Power | 5 V DC adapter, 3–6 A, into a 5.5 × 2.1 mm panel-mount jack |
| Bulk capacitor | 1000 µF across 5 V/GND at the strip input |
| Data resistor (recommended) | ~330 Ω in series on the data line |

Enclosure (3D-printed housing, inserts, template): see [hardware/enclosure](../hardware/enclosure/).

## Display layout

Each digit is 7 segments of 5 LEDs. The strip runs continuously through all four digits with the 2 colon LEDs in the middle:

```
ESP32 GPIO5 ─► [Hour tens] [Hour ones] [ : ] [Min tens] [Min ones]
                LEDs 0-34    35-69     70-71  72-106     107-141

Segment names        Wiring order inside each digit (from the wiring test)
    _a_
  f|   |b            f → a → b → c → d → e → g
    -g-              (up the left, across the top, down the right,
  e|   |c             across the bottom, up the left, across the middle)
    -d-
```

`SEGMENT_ORDER`, `LEDS_PER_SEGMENT`, `COLON_LEDS` and `STRIP_STARTS_RIGHT` in the sketch describe this, so a different build only needs those changed. Setting `WIRING_TEST = true` lights each segment-sized block in strip order and prints its number to Serial, which is how the order above was found.

## Wiring

```
5 V adapter ─► DC jack ─┬─ center (+5 V) ──► strip 5V ──┬── ESP32 VIN*
                        │                               │
                        └─ sleeve (GND) ───► strip GND ─┴── ESP32 GND
                                         │
                                    1000 µF cap across 5V/GND

ESP32 GPIO5 (D5) ──[330 Ω]──► strip DIN
```

\* Only connect VIN when USB isn't plugged in. During USB uploads, keep GND connected and let USB power the ESP32.

**Check jack polarity with a meter.** On this batch of jacks the **short pin was the center (+)** and the long pin was the sleeve (GND), which pin length would never have told me. Continuity from the center post to each pin settles it.

**Common ground is required.** The strip's data signal is referenced to GND, so the ESP32 and strip grounds must be tied together.

**GPIO 5 is a strapping pin.** It works fine for LED data, but can flicker the strip briefly at boot. GPIO 16/17/18/23 are alternatives.

## Power budget

| Condition | Current |
|---|---|
| Datasheet worst case, 142 LEDs × 60 mA at full white | 8.5 A |
| **Measured:** all 142 LEDs white at brightness 50/255 | **0.51 A** (5.0 V held) |
| Extrapolated full white at 255/255 | ≈ 2.6 A |
| ESP32 | ≈ 0.25 A |
| Typical clock use (about 60–120 LEDs lit, single color, moderate brightness) | under 2 A |

These LEDs draw far less than the 60 mA rule of thumb, so a 3–4 A supply has plenty of margin. FastLED's power limiter assumes about 48 mA per LED, so `SUPPLY_MILLIAMPS` is set higher than the supply rating (6000 for a 3 A supply) to stop it from dimming the display unnecessarily.

## ESP32 board

<img src="../images/esp32-devkit-front.jpg" alt="ESP32 DevKit V1 front" width="260"> <img src="../images/esp32-devkit-back.jpg" alt="ESP32 DevKit V1 back" width="260">

- USB chip: CP2102 (Windows needs the Silicon Labs CP210x VCP driver; the hardware ID shows `VID_10C4`).
- BOOT button (GPIO 0) is reused by the firmware: quick tap scrolls the IP across the clock, hold 2–8 s opens Wi-Fi setup.
- Partition scheme "Minimal SPIFFS (1.9MB APP with OTA)" is needed for Wi-Fi firmware updates.
