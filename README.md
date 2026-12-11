# ESP32 LED Segment Clock

A wall/desk clock built from addressable LED strip cut and arranged into four 7-segment digits, driven by an ESP32. It keeps time from the internet, has 9 animated display modes, and can be controlled from a phone web page, Google Home (voice, app and routines, with no smart-home hub), a physical light control panel, and a WiZ remote.

This repo documents the whole build: the hardware, every firmware version from the first test sketch to the current release, and the problems I ran into along the way and how I solved them.

<p align="center">
<img src="images/clock-with-lamps.gif" alt="The finished clock running at night, changing color along with WiZ lamps" width="360">
<img src="images/build/20260929_202257.jpg" alt="The finished clock on my desk" width="270">
</p>

| Phone control page | Modes | Display settings |
|---|---|---|
| ![Color tab with color wheel and live 7-segment preview](images/control-page-color.png) | ![Mode cards](images/control-page-modes.png) | ![Display settings](images/control-page-display.png) |

## Features

- **142 WS2812B LEDs**, 5 per segment, forming 4 digits and a colon from one continuous strip
- **Accurate time** from NTP with automatic daylight saving; 12/24-hour, optional leading zero, blinking colon
- **9 animations:** Solid, Snake, Breathe, Two-color breathe, Two-color snake, Rainbow, Fire, Music (beat-synced), Dynamic palettes. The snake modes trace each digit the way you'd write it by hand.
- **Phone control page** served by the clock itself: color wheel with a live preview of the clock, brightness, modes, second color, per-digit colors, night dimming, countdown timer, minute-change transitions
- **Google Home without a hub** through Sinric Pro: one light for color/brightness, a second "Clock Mode" light whose brightness selects the animation (so routines can switch modes), and a switch
- **School and Home light setups:** remembers two sets of up to 6 named WiZ lamps, finds lamps on networks that allow discovery, and tracks them by MAC address when their IPs change
- **Remote monitor:** a live log on the phone page of the raw packets the WiZ remote sends and what each lamp reports
- **Works with my other lighting projects:** answers WiZ-style UDP commands (so a DIY control panel treats it like a WiZ bulb), follows a WiZ remote, and syncs with a "Light Deck" hub
- **Reliability:** LED rendering runs in its own FreeRTOS task, automatic Wi-Fi recovery, watchdog, and a `/diag` page that reports why it last restarted
- **Automatic updates:** checks `firmware/release/` in this repo every 6 hours and installs newer builds over HTTPS (release builds contain no keys)
- **Wi-Fi firmware updates** from a browser (`/update`), so the clock never has to come off the wall, plus Arduino IDE network uploads at home
- **Phone-based Wi-Fi setup:** on first boot it opens its own hotspot and setup page, which also shows its MAC address for networks that require device registration

## Hardware

| Part | Notes |
|---|---|
| ESP32 DevKit V1 (CP2102 USB, USB-C) | Data out on GPIO 5 |
| WS2812B addressable LED strip | 142 LEDs: 4 digits × 7 segments × 5 LEDs + 2 colon LEDs |
| 5 V DC power supply | Measured max draw ≈ 2.6 A at full white; 3–6 A supply recommended |
| 5.5 × 2.1 mm panel-mount DC jack | Polarity checked with a multimeter before wiring (see build log) |
| Brass heat-set inserts + screws | Pressed into the printed housing so the back lid screws into metal threads |

Full wiring, power budget and pinout: [docs/hardware.md](docs/hardware.md)

### 3D-printed enclosure

Modeled in Autodesk Inventor and printed in PLA on a Prusa XL: a housing, back lid, one light-guide insert per segment, round colon inserts, and a two-digit layout template. Editable CAD, STL files and the slicer project are in [hardware/enclosure](hardware/enclosure/).

![Enclosure parts rendered from the STL files](images/enclosure-parts.png)

<p>
<img src="images/esp32-devkit-front.jpg" alt="ESP32 DevKit V1 board, front" width="260">
<img src="images/esp32-devkit-back.jpg" alt="ESP32 DevKit V1 board, back" width="260">
</p>

## Build photos

| | | |
|---|---|---|
| ![Printed parts: housing with white segment faces, back lid, light-guide inserts](images/build/20260929_103308.jpg) | ![Pressing heat-set brass inserts into the housing](images/build/20260929_113615.jpg) | ![Heat-set inserts done](images/build/20260929_113629.jpg) |
| **Sept 29:** printed parts off the Prusa XL | Heat-set brass inserts for the lid screws | All inserts in |
| ![First fit, showing 88:88](images/build/20260929_201808.jpg) | ![Enclosure on the desk](images/build/20260929_202257.jpg) | ![Wiring LED strip pieces into the segment inserts on the template](images/build/20261102_202046.jpg) |
| First fit of the face | Housing on the desk | **Nov 2:** soldering strip pieces into the segment inserts on the layout template |
| ![LED test, strip lit blue](images/build/20261103_175411.jpg) | ![Inside the housing, LEDs lit and ESP32 wired](images/build/20261104_163311.jpg) | ![Strip test animation](images/led-test.gif) |
| **Nov 3:** first LED test in the lab | **Nov 4:** everything installed and wired to the ESP32 | Test sketch running down the chain |

Full-length, unedited videos are in [media/](media/): the first LED tests (Nov 3), the first time it showed the real time (Nov 4), and the clock changing color with the lamps (Nov 4).

## How it came together

The short version (full story with the debugging details in [docs/build-log.md](docs/build-log.md)):

0. **Enclosure (September).** Designed the housing, segment inserts and layout template in Inventor; printed them and set the heat-set inserts on Sept 29.
1. **First sketch.** NTP time, FastLED, and a wiring-test mode to map which strip block is which segment.
2. **Hardware bring-up (Nov 2–4).** Soldered the strip pieces into the segment inserts, LED test sketch, USB driver fix (CP210x), current measurements, power-supply sizing, DC-jack polarity check.
3. **Google Home, attempt 1: Matter.** Worked in principle, but Google requires a Nest hub to control Matter devices, which I don't have.
4. **Google Home, attempt 2: Sinric Pro.** Cloud-to-cloud, no hub needed. Worked around the 3-device free plan by making one "light's" brightness select the animation mode.
5. **Real-world fixes.** Reversed digit order, segment mapping, a compile error from a name clash with an ESP32 system macro, and a lighter/darker shade control for the second color.
6. **Light control panel integration.** The clock speaks the same UDP protocol as WiZ bulbs so one panel can control everything.
7. **Reliability.** Display got choppy and the clock dropped off Wi-Fi until unplugged; fixed by moving LED rendering to its own task, adding Wi-Fi recovery, a watchdog and diagnostics.
8. **Wi-Fi updates + redesigned control page.** Prototyped the new page as a design first, then built it into the firmware.
9. **Version 2.** Per-digit colors, night dimming, Rainbow/Fire/Music/Dynamic modes, timers, WiZ remote support and the Light Deck hub link.
10. **Home/School setups (Dec).** Two saved lamp setups, lamp discovery by MAC, and a live remote monitor.

Every one of those stages is saved in [history/](history/) so you can see how the code grew.

## Repo layout

```
firmware/led_clock_sinric/   current clock firmware (Arduino sketch)
firmware/tools/              LED strip test sketch used during bring-up
hardware/enclosure/          Inventor CAD, STL files and slicer projects for the housing
history/                     each earlier firmware version, in order
docs/build-log.md            the full build story, problems and fixes
docs/hardware.md             parts, wiring, power budget
docs/troubleshooting.md      things that went wrong and how to fix them
images/                      screenshots, renders, GIFs; images/build/ has the build photos
media/                       original build videos
```

## Building it yourself

1. Arduino IDE with **esp32 by Espressif** (core 3.x) and the libraries **FastLED**, **WiFiManager** (tzapu) and **SinricPro**.
2. Copy `firmware/led_clock_sinric/secrets.example.h` to `secrets.h` and fill in your own Sinric Pro keys and passwords. `secrets.h` is git-ignored. Without it the clock still builds, with Google Home turned off.
3. Board **ESP32 Dev Module**, Partition Scheme **Minimal SPIFFS (1.9MB APP with OTA)**, then upload over USB once. After that, updates can go through `http://<clock IP>/update`.
4. Set `LEDS_PER_SEGMENT`, `SEGMENT_ORDER` and `STRIP_STARTS_RIGHT` to match your wiring. `WIRING_TEST = true` lights one segment at a time to help.

## How I made it

I designed and printed the enclosure, built the hardware, did the wiring, soldering and power work, and tested every firmware version on the real clock, then fed what I saw (Serial logs, wrong digits, freezes) back into the next version. I wrote the firmware with help from an AI assistant (Claude), and used it to talk through design decisions and debugging.
