# Build log

How the clock went from an idea to the current version, including what broke and how it got fixed. Dates are when each step happened.

---

## Late September — Enclosure

Before any electronics, I modeled the clock body in Autodesk Inventor ([hardware/enclosure](../hardware/enclosure/)): a housing and back lid, a light-guide insert for each segment, round inserts for the colon dots, and a flat two-digit template for laying out the segments. Everything was sliced in PrusaSlicer and printed in PLA on a Prusa XL; the plate of inserts alone was a 14-hour print. On Sept 29 the parts were done and I pressed heat-set brass inserts into the housing with a soldering iron so the lid screws into metal threads instead of plastic.

![Printed parts](../images/build/20260929_103308.jpg)

## Oct 30 — Idea and first firmware

**Goal:** a 7-segment style clock made from addressable LED strip, run by an ESP32, with colors I can change from an app and control from my smart home setup.

First sketch ([history/01-first-sketch](../history/01-first-sketch/led_clock.ino)):
- Time from NTP over Wi-Fi, so no RTC module is needed; daylight saving handled by a POSIX time zone string.
- FastLED driving one continuous strip: `[digit][digit][colon][digit][digit]`.
- Each digit stored as a 7-bit mask (segments a–g); a lookup maps segment letters to where they sit on the strip.
- **Wiring test mode:** lights one segment-sized block at a time and prints which block is lit, so the real wiring order can be read off the physical clock instead of guessed.

## Oct 30 — Google Home, attempt 1: Matter

My smart home is Google Home, so the next version ([history/02-google-home-matter](../history/02-google-home-matter/led_clock_matter.ino)) added **Matter** using the ESP32 Arduino core's Matter library. The clock appears as a color light, with Wi-Fi set up from a phone through a captive portal (WiFiManager), and a setup page that shows the MAC address (my network makes you register devices by MAC).

This version was also where I first:
- Added phone-controlled **display modes** (snake, breathe, sparkle and others) and a second color for two-color effects.
- Ran the display logic in a **host-side simulation** against a fake LED strip, checking every minute of the day decodes to the right digits. It caught a real bug before it ever reached hardware (a `max()` call that wouldn't compile on the ESP32).

## Nov 2 — Wiring the segments

I cut the strip into 5-LED pieces, set them into the segment light-guide inserts laid out on the printed template, and soldered the data and power jumpers between them so the whole display is one continuous chain.

![Wiring the segments on the template](../images/build/20261102_202046.jpg)

## Nov 3 — Hardware bring-up

![First LED test](../images/build/20261103_175411.jpg)

- **LED test sketch** ([firmware/tools/led_strip_test](../firmware/tools/led_strip_test/led_strip_test.ino)) lights every LED white at low brightness to check the strip, wiring and power before running the clock code.
- Final layout: **5 LEDs per segment, 1 per colon dot = 142 LEDs**.
- **No COM port in the Arduino IDE.** Device Manager refreshed when the board was plugged in, so the cable carried data. Hardware IDs showed `VID_10C4`, which is a Silicon Labs CP2102, so installing the CP210x VCP driver fixed it.
- **Long first compile** (ESP32 core + FastLED + Matter) was normal; later builds were cached.
- **Power budget.** The worst-case estimate (60 mA per LED) said 8.5 A at full white. I measured **0.51 A at brightness 50/255** with the voltage holding at 5 V, which works out to about **2.6 A at full white** for these LEDs. So a 3–4 A supply is enough, and the firmware's power limiter was retuned because FastLED's model overestimates this strip.
- **DC jack polarity.** The panel jack has a long and a short pin, and length doesn't tell you polarity. I checked with a multimeter's continuity mode: the **short pin goes to the center post (+5 V)** and the long pin to the sleeve (GND), the opposite of the usual pattern. Wiring it the "normal" way would have put reverse voltage on the LEDs.
- **Wi-Fi setup page wouldn't open** in Chrome (`ERR_TOO_MANY_RETRIES`). Chrome kept forcing HTTPS on the setup portal; using the phone's "Sign in to network" notification or another browser worked.

By Nov 4 everything was installed in the housing and wired to the ESP32, and that night it showed the real time for the first time ([video](../media/20261104_212602.mp4)).

![Inside the housing, wired](../images/build/20261104_163311.jpg)

## Nov 3–4 — Google Home, attempt 2: Sinric Pro

Pairing over Matter failed: **Google Home only controls Matter devices through a hub** (a Nest speaker or display), and I don't have one. I switched to **Sinric Pro**, a cloud service that links DIY ESP32 devices to Google Home over the internet, the same way commercial lights work without a hub ([history/03-sinric-pro](../history/03-sinric-pro/led_clock_sinric.ino)).

The free plan allows 3 devices, and Google Home has no "mode" control for lights, so:
- **Clock** = a color light (on/off, color, brightness).
- **Clock Mode** = a second light whose **brightness picks the animation** (10% = Snake, 20% = Breathe, …). Google Home routines can set brightness, so routines can switch modes.
- **Third device** = a switch for one favorite mode.

## Nov 4 — Fixes on the real clock

- **Time showed "30:7" at 7:03.** That's " 7:03" backwards: the strip actually starts on the left. Added a `STRIP_STARTS_RIGHT` setting and tested both directions in the simulation.
- **Segment order** read from the wiring test: `F, A, B, C, D, E, G` (a figure-8 path through each digit).
- **Snake modes trace the digits.** Instead of following the strip's wiring order, the snake follows each number's pen strokes (a "2" goes across, down, back, down, across). The direction of LEDs inside each segment is worked out from the wiring order, assuming the strip runs continuously from segment to segment.
- **Compile error:** `expected identifier before numeric constant ... #define MR 32`. I'd named the digit corners `TL, TR, ML, MR, BL, BR`, and the ESP32's Xtensa headers already define `MR` as a CPU register macro. Renamed them `CORNER_*`.
- **Second color.** Second color can match the main color automatically (lighter or darker shade on a slider) or be custom. Google Home's "Clock Mode" color sets it too.
- Trimmed the modes to the ones I actually used.

## Nov 6 — Light control panel integration

I'm also building a physical control panel for my lights (the clock plus three WiZ lamps). Rather than a special protocol, the clock now answers the **same UDP JSON commands as a WiZ bulb** (`getPilot` / `setPilot` on port 38899), so the panel treats it like a fourth WiZ light. Panel changes are passed on to Google Home, and slider drags are saved to flash only after they stop to avoid wearing it out.

My network blocks broadcast discovery, so devices talk by direct IP, and the clock prints its IP at startup (or scrolls it across the digits when you tap the BOOT button).

## Nov 18 — Choppy display and Wi-Fi freezes

**Symptom:** after running a while, the animation got choppy, and the clock became unreachable from the phone page, Google Home and the panel until I unplugged it.

**Cause:** everything (LED animation, Sinric Pro, web server, UDP) shared one loop. When the Wi-Fi or cloud connection got stuck, reconnect attempts blocked that loop for seconds at a time.

**Fix** ([history/04-reliability-ota-new-page](../history/04-reliability-ota-new-page/led_clock_sinric.ino)):
- LED rendering moved into its **own FreeRTOS task** on core 1 at higher priority, so network stalls can't touch the display.
- **Wi-Fi recovery:** reconnect after 30 s; restart after 5 min offline, or after 10 min of "connected but Google Home unreachable" (the stuck state).
- **30 s task watchdog** on both tasks.
- If Wi-Fi is down at power-up, keep retrying instead of opening the setup hotspot.
- **Diagnostics:** a status line every minute in Serial, and `/diag` showing Wi-Fi drops and reason codes, free memory, display fps, and the reason for the last restart (power-on, watchdog, brownout…).

## Nov 18–19 — Wi-Fi updates and a new control page

- **Firmware updates over Wi-Fi.** The Arduino IDE's network upload depends on mDNS discovery, which my network blocks, so the clock got its own password-protected `/update` page that takes the exported `.bin`. Writes go to the second OTA partition, so a failed upload leaves the old firmware running.
- **New control page.** Prototyped it as a design first (live 7-segment preview, color wheel, mode cards), then built it into the firmware as plain HTML/JS served by the clock.

## Nov 20–29 — Version 2

([history/05-light-deck](../history/05-light-deck/led_clock_sinric.ino))
- Per-digit and colon colors; 12/24 h, leading zero and colon blink set from the page.
- Night dimming between two set times.
- New modes: Rainbow, Fire, Music (pulses on beats sent by a hub), Dynamic (palette + gradient from my "Light Deck" app).
- Minute-change transitions (Wipe along the writing path, or Melt).
- Countdown timers on the digits.
- **Follows my WiZ remote:** subscribes to the WiZ lamps' state updates and listens (receive-only) for the remote's ESP-NOW button presses, mapping them to saved "looks".

## Dec — Current version

([firmware/led_clock_sinric](../firmware/led_clock_sinric/led_clock_sinric.ino))
- **Hub link that survives IP changes.** The clock and the Light Deck hub tell each other their IPs over UDP. If both change at once (for example after a network outage), the clock leaves its IP on an MQTT relay, encrypted with AES-256-GCM using a key set during pairing (`/link`), where the hub picks it up.
- Secrets moved out of the sketch into a git-ignored `secrets.h` for this repo.

## Dec 11 — Home and school light setups, remote monitor

Over break the clock came home, where there's a different set of WiZ lights. Instead of retyping lamp IPs every time it moves, the clock now remembers two light setups, **School** and **Home**, with up to 6 named lamps each. Each setup keeps its own learned remote buttons. Switching is one tap on the Remote tab.

My home router allows network discovery (school Wi-Fi blocks it), so a **Find lamps** button searches for WiZ lamps and adds them with one tap. Lamps are remembered by MAC address. On the Home setup the clock searches again every minute, so a lamp that gets a new IP after a power outage is picked back up automatically.

I also added a **Remote monitor** to the page: a live log of every raw ESP-NOW packet the clock hears from the WiZ remote (sender, signal strength, bytes, decoded button) and every change the lamps report back. It makes figuring out new buttons much easier than watching the Serial Monitor.

The same update added Arduino IDE network uploads: at home, either of my computers' Arduino IDE sees the clock as a network port ("led-clock") and can flash it without a cable. On school Wi-Fi, where discovery is blocked, the browser `/update` page still works.

### Automatic updates

Every update needed someone at a computer to log in, so the clock now updates itself. Every 6 hours it checks `firmware/release/version.txt` in this repo. When there's a newer version, it downloads the `.bin` over HTTPS and installs it, with no login and no cable. To make that safe in a public repo, the release builds contain no secrets: the Sinric Pro keys and update password moved into the clock's own flash, copied there once from a private build.

### Reading the remote directly

The Remote monitor showed my WiZ remote's packets arriving fine, but the clock ignored them. Byte 6 was `0x20` instead of the `0x32` in the WiZmote format I'd based the code on (WLED's), and there are 4 extra bytes at the end, probably a newer remote firmware. Example press: `81 C9 08 00 00 20 10 01 60 D2 BC 98 C5` = sequence 2249, button 1 (code 16), battery 96%. The clock now accepts both formats. That fix went out as an automatic update.

