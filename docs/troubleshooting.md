# Troubleshooting

Problems I actually hit, in roughly the order I hit them.

| Symptom | Cause | Fix |
|---|---|---|
| No COM port in the Arduino IDE | Missing USB-serial driver (Device Manager showed the device, hardware ID `VID_10C4`) | Install the Silicon Labs CP210x VCP driver. If nothing shows up at all, try a different USB cable; many are charge-only. |
| Upload stuck at `Connecting.....` | ESP32 didn't enter the bootloader | Hold BOOT until the upload starts. |
| Serial Monitor shows only `(���` | That's the ROM bootloader's output at a different baud | Set 115200 and press EN; the readable output follows. |
| First compile takes many minutes | ESP32 core, FastLED and (for Matter) a huge library build from scratch | Normal; later builds are cached. |
| Setup page: `ERR_TOO_MANY_RETRIES` in Chrome | Chrome forcing HTTPS on the captive portal | Use the phone's "Sign in to network" notification, another browser, or `http://192.168.4.1/wifi`. |
| Google Home: "needs a hub" when pairing over Matter | Google only controls Matter devices through a Nest hub | Switched to Sinric Pro (cloud-to-cloud, no hub). |
| Clock shows `30:7` at 7:03 | Digits are mirrored: the strip starts on the other side | `STRIP_STARTS_RIGHT = false`. |
| Digits in the right place but scrambled | `SEGMENT_ORDER` doesn't match the wiring | Run `WIRING_TEST` and copy the segment letters in the order they light. |
| `#define MR 32 ... expected identifier` | My enum used `MR`, which the ESP32's Xtensa headers define as a macro | Renamed to `CORNER_MR` (and the other corners) so they can't collide. |
| Display got choppy, then unreachable over Wi-Fi until unplugged | Network reconnects blocking the single main loop | LEDs in their own task, Wi-Fi recovery, watchdog; check `/diag` for the restart reason. |
| Arduino IDE network upload can't find the clock | My network blocks mDNS discovery | Use the clock's own `/update` page with an exported `.bin`. |
| `/diag` says last restart was "brownout" | 5 V supply dipping | Power issue, not Wi-Fi: check the supply and wiring gauge (adding a 1000 µF capacitor across 5 V/GND at the strip input can also help). |
