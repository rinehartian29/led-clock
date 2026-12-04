# Firmware history

Each folder is a complete sketch from one stage of the build, kept so the progress is visible. The current version is in [`firmware/led_clock_sinric`](../firmware/led_clock_sinric/). Keys and network details have been replaced with placeholders.

| # | Folder | Date | What changed |
|---|---|---|---|
| 1 | [01-first-sketch](01-first-sketch/) | Oct 30 | NTP time, 7-segment drawing, 12/24 h, blinking colon, night dimming, wiring test mode |
| 2 | [02-google-home-matter](02-google-home-matter/) | Oct 30–Nov 3 | Matter color light for Google Home, phone Wi-Fi setup with MAC display, display modes, phone control page |
| 3 | [03-sinric-pro](03-sinric-pro/) | Nov 4 | Switched to Sinric Pro (no hub), mode-by-brightness trick, strip direction setting, second-color shade |
| 4 | [04-reliability-ota-new-page](04-reliability-ota-new-page/) | Nov 20 | Light panel UDP control, snake traces digit shapes, LED task + watchdog + Wi-Fi recovery, `/diag`, Wi-Fi updates, redesigned control page |
| 5 | [05-light-deck](05-light-deck/) | Nov 29 | Version 2: per-digit colors, night dim, Rainbow/Fire/Music/Dynamic, transitions, timers, WiZ remote |
| — | [current](../firmware/led_clock_sinric/) | Dec | Encrypted hub link that survives IP changes; secrets moved to `secrets.h` |

The detailed story, including what went wrong at each step, is in [docs/build-log.md](../docs/build-log.md).
