// Copy this file to secrets.h (same folder) and fill in your own values.
// secrets.h is listed in .gitignore, so it never gets uploaded.
#pragma once

// --- Sinric Pro (sinric.pro: Credentials page and Devices page) ---
// Leave SINRIC_APP_KEY empty to run without Google Home (phone page only).
#define SINRIC_APP_KEY     ""      // "App Key"
#define SINRIC_APP_SECRET  ""      // "App Secret"
#define CLOCK_DEVICE_ID    ""      // device type "Smart Light Bulb", name "Clock"
#define MODE_DEVICE_ID     ""      // device type "Smart Light Bulb", name "Clock Mode"
#define SNAKE2_DEVICE_ID   ""      // device type "Switch", name "Clock Two-color Snake"

// --- Wi-Fi setup hotspot the clock opens on first boot (8+ characters) ---
const char* PORTAL_NAME = "LED-Clock-Setup";
const char* PORTAL_PASS = "clocksetup";

// --- Login for http://<clock IP>/update (user name is "clock") ---
const char* UPDATE_PASSWORD = "change-me";
