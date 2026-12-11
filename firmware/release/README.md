# Firmware releases (automatic updates)

The clock checks this folder every 6 hours (and 3 minutes after it starts):

- `version.txt`: the version number of the build here (YYYYMMDD + 2-digit build number)
- `led_clock_sinric.ino.bin`: that build

If `version.txt` is newer than the version the clock is running, it downloads the `.bin` over HTTPS (checked against the ESP32's built-in trusted root certificates) and installs it. You can turn this off or press **Check now** on the clock's Device tab.

These builds are compiled from `firmware/led_clock_sinric` with **no keys in them**: no Sinric Pro keys, no update password. The clock keeps those in its own flash memory. They're copied there the first time a build that has them (`secrets.h`) runs, so the public builds keep working with the saved ones.

## Posting a new release

1. Bump `FW_VERSION` in the sketch.
2. Build without `secrets.h`, with partition scheme "Minimal SPIFFS (1.9MB APP with OTA)".
3. Put the `.bin` here and write the same number to `version.txt`. Commit the `.bin` first, then `version.txt`.
