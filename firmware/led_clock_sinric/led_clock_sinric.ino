/*
 * ESP32 7-Segment LED Strip Clock  —  Google Home via Sinric Pro (no hub needed)
 * Version 2 (Nov 20 2026): Light Deck features
 * -----------------------------------------------------------------------------
 * GOOGLE HOME (through Sinric Pro, works over the internet, no Nest hub):
 *   "Clock"              color light: on/off, color, brightness
 *   "Clock Mode"         a second light whose BRIGHTNESS picks the mode:
 *                          off / 0% = Solid        50% = Rainbow
 *                          10% = Snake             60% = Fire
 *                          20% = Breathe           70% = Music (needs the hub's beats)
 *                          30% = Two-color breathe 80% = Dynamic (palette from Light Deck)
 *                          40% = Two-color snake
 *                        Turning it on goes back to the last animated mode.
 *                        Its COLOR sets the second color for the two-color
 *                        modes; set it to white to go back to "Match".
 *   "Clock Two-color Snake"  on/off switch: on = Two-color snake, off = Solid
 *   3 devices = Sinric Pro free plan.
 *
 * NEW IN VERSION 2
 *   - Digit colors: hours, minutes (or each digit) and the colon can each have
 *     their own color. Google Home / panel colors switch back to one color.
 *   - Display: 12/24 h, leading zero and colon blink are set from the page.
 *   - Night dim: the clock dims itself between two times you pick.
 *   - New animations: Rainbow, Fire, Music (pulses on beats from the hub),
 *     Dynamic (a palette + gradient effect sent by the Light Deck app).
 *   - Minute change: the changing digits Wipe (erase and rewrite along the
 *     writing path) or Melt (crossfade), or None.
 *   - Timers: the digits count down (MM:SS); when it ends the clock flashes.
 *   - WiZ remote: the clock follows your WiZ remote two ways:
 *       1. It signs up for change updates from your WiZ lamps (direct IP,
 *          they push "syncPilot" to UDP port 38900). When the lamps change the
 *          way a learned button makes them change, the clock switches to that
 *          button's look. Optionally it copies one lamp's color and on/off.
 *       2. It LISTENS (receive only) for the remote's own button presses over
 *          ESP-NOW: On, Off, Night, brighter/dimmer, presets 1-4 -> looks you
 *          saved. It never sends anything over ESP-NOW. If the remote is on a
 *          different Wi-Fi channel than the clock, presses won't arrive and
 *          method 1 still works. Button codes come from WLED's WiZmote support;
 *          unknown buttons are printed to Serial so they can be added.
 *   - Light Deck hub control: the WiZ-style UDP "setPilot" also accepts a
 *     "clk" string with any setting from the page, e.g.
 *       {"method":"setPilot","params":{"clk":"mode=5&speed=128"}}
 *     and {"method":"beat","params":{"lvl":80}} for music sync.
 *
 * LIGHT PANEL: the clock answers WiZ-style UDP commands on port 38899
 *   (on/off, brightness, color, warm white) like the WiZ lamps.
 *
 * LIGHT SETUPS (School / Home): the clock remembers two sets of WiZ lamps,
 *   up to 6 lamps each, with your own names. Pick the setup on the Remote
 *   tab of the phone page; each setup keeps its own lamps and "copy a lamp"
 *   choice. Learned remote buttons are SHARED: the clock remembers what each
 *   button makes a lamp look like, so learning at home adds to what it
 *   learned at school instead of replacing it. "Find lamps" searches the network for
 *   WiZ lamps (works on a home router; school Wi-Fi blocks it, so type IPs
 *   there). Lamps found this way are remembered by MAC address, and if one
 *   goes quiet the clock searches for it again and picks up its new IP.
 *
 * WHICH LAMP IS WHICH: each lamp (and each lamp Find lamps turns up) has a
 *   Blink button. The lamp flashes a few times, then goes back to exactly
 *   what it was showing.
 *
 * REMOTE MONITOR: the Remote tab has a live log of every raw ESP-NOW packet
 *   the clock hears (sender MAC, signal, bytes, decoded button) and every
 *   change a lamp reports, so you can see exactly what your remote sends.
 *   Same log as JSON: http://<clock IP>/remlog
 *
 * PHONE CONTROL PAGE: http://<clock IP>  (tap BOOT to scroll the IP)
 *
 * Time comes from the internet (NTP), daylight saving handled automatically.
 *
 * REQUIREMENTS
 *   - Arduino-ESP32 core 3.x (Boards Manager -> "esp32" by Espressif)
 *   - Libraries: "FastLED", "WiFiManager" by tzapu, "SinricPro" by Boris Jaeger
 *   - Tools > Board > "ESP32 Dev Module"
 *   - Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)"
 *
 * LAYOUT: one continuous strip, 5 LEDs per segment, 1 LED per colon dot,
 *   142 LEDs total. Data enters on the LEFT (STRIP_STARTS_RIGHT = false):
 *     ESP32 data in -> [Hr tens][Hr ones][:][Min tens][Min ones]
 *        _a_
 *      f|   |b
 *        -g-
 *      e|   |c
 *        -d-
 *
 * WIFI SETUP FROM YOUR PHONE
 *   If the clock can't join a saved network it shows "AP" in blue and makes
 *   its own Wi-Fi:  name LED-Clock-Setup   password clocksetup
 *   Join it, browse to http://192.168.4.1 if no page pops up, Configure WiFi,
 *   pick your network, Save. The page also shows the clock's MAC address.
 *
 * RELIABILITY
 *   - The LEDs run in their own task, so Wi-Fi trouble can't make the
 *     display choppy.
 *   - If Wi-Fi drops, the clock reconnects by itself. If it can't get back
 *     online (or Google Home stays unreachable) it restarts itself. A watchdog
 *     also restarts it if anything freezes.
 *   - Every minute it prints a status line to the Serial Monitor, and
 *     http://<clock IP>/diag shows the same info plus why it last restarted.
 *
 * AUTOMATIC UPDATES: every 6 hours (and 3 minutes after starting) the clock
 *   checks firmware/release/ in the GitHub repo. If version.txt there is
 *   newer than FW_VERSION below, it downloads the .bin over HTTPS (checked
 *   against the ESP32's built-in trusted certificates) and installs it right
 *   after a restart, when it has the most free memory. Automatic installs
 *   wait for 3-5 AM (no "UP"; that only shows when you tap Check now). Turn
 *   it off or "Check now" on the Device tab. Builds posted there contain no
 *   keys: the Sinric keys and update password live in the clock's own flash
 *   (copied there from this sketch the first time it runs).
 *
 * WI-FI UPDATES (no USB cable needed), from any computer on the same Wi-Fi
 *   Arduino IDE (easiest at home): Tools > Port > Network ports > "led-clock"
 *     then Upload as usual; it asks for the password = UPDATE_PASSWORD.
 *     (Network ports need discovery, so this works at home, not on school Wi-Fi.)
 *   Or from a browser on any computer or phone:
 *   1. Arduino IDE: Sketch > Export Compiled Binary.
 *   2. Open http://<clock IP>/update (user "clock", password = UPDATE_PASSWORD).
 *   3. Pick build/.../led_clock_sinric.ino.bin and tap Upload.
 *
 * BUTTON (BOOT, GPIO 0)
 *   quick tap            -> scroll the clock's IP address across the display
 *   hold 2-8 s, release  -> open Wi-Fi setup
 */

#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <FastLED.h>
#include <time.h>
#include <esp_mac.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_now.h>
#include <esp_random.h>
#include <mqtt_client.h>       // ESP-IDF's MQTT client (built into the ESP32 core)
#include <mbedtls/gcm.h>
#include <mbedtls/base64.h>
#include <ArduinoJson.h>       // already installed with SinricPro
#include <Update.h>
#include <ArduinoOTA.h>         // Arduino IDE uploads over Wi-Fi (network port)
#include <ESPmDNS.h>
#include <SinricPro.h>
#include <SinricProLight.h>
#include <SinricProSwitch.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <NetworkClientSecure.h>

// --- Firmware version + where automatic updates come from ---
// Bump FW_VERSION (YYYYMMDD + 2-digit build) for every release posted to firmware/release/.
const uint32_t FW_VERSION = 2026121105;
const char* FW_VERSION_URL = "https://raw.githubusercontent.com/rinehartian29/led-clock/main/firmware/release/version.txt";
const char* FW_BIN_URL     = "https://raw.githubusercontent.com/rinehartian29/led-clock/main/firmware/release/led_clock_sinric.ino.bin";
// The ESP32's built-in list of trusted root certificates (used to check GitHub's HTTPS certificate)
extern const uint8_t crtBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t crtBundleEnd[]   asm("_binary_x509_crt_bundle_end");

// ===================== USER CONFIG =====================

// --- Keys and passwords live in secrets.h (not uploaded to GitHub) ---
// Copy secrets.example.h to secrets.h in this folder and fill it in.
// Without secrets.h the clock still builds, with Google Home turned off.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// --- Time ---
const char* NTP_SERVER = "pool.ntp.org";
const char* TZ_INFO    = "EST5EDT,M3.2.0,M11.1.0";  // US Eastern

// --- LED hardware ---
#define DATA_PIN     5          // D5 on your DevKit V1
#define LED_TYPE     WS2812B
#define COLOR_ORDER  GRB
#define BUTTON_PIN   0          // BOOT button

// --- Layout ---
constexpr uint8_t LEDS_PER_SEGMENT  = 5;
constexpr uint8_t NUM_DIGITS        = 4;
constexpr uint8_t COLON_LEDS        = 2;
constexpr uint8_t COLON_AFTER_DIGIT = 2;   // digits the strip passes before the colon

// true  = data enters at the rightmost digit (minutes) and runs right-to-left
// false = data enters at the leftmost digit (hours) and runs left-to-right
const bool STRIP_STARTS_RIGHT = false;

// Order the strip runs through the segments inside ONE digit
enum Seg : uint8_t { A, B, C, D, E, F, G };
const uint8_t SEGMENT_ORDER[7] = { F, A, B, C, D, E, G };

const bool WIRING_TEST = false;

// --- Display defaults (change them later from the phone page) ---
const bool DEFAULT_24_HOUR      = false;
const bool DEFAULT_LEADING_ZERO = false;   // false = "9:05" instead of "09:05"
const bool DEFAULT_BLINK_COLON  = true;

// Starting color/brightness (before you change them)
const uint32_t DEFAULT_COLOR      = 0xFF3C00;   // warm orange
const uint8_t  DEFAULT_BRIGHTNESS = 50;         // percent

// "Off" can show the time in dim red instead of going dark (choose on the page).
// Raw LED level for that red, 0-255: 3 is about 1%. Raise it if it's too faint to read.
const uint8_t  OFF_RED_LEVEL = 3;

// Power limit (FastLED overestimates your LEDs, so this is generous).
const uint8_t  SUPPLY_VOLTS     = 5;
const uint32_t SUPPLY_MILLIAMPS = 6000;

// --- Wi-Fi updates: login for http://<clock IP>/update (user "clock", password UPDATE_PASSWORD in secrets.h) ---

// --- WiZ lamps the clock listens to (change them on the phone page) ---
const char* DEFAULT_LAMP_IP[3] = { "", "", "" };   // set each lamp's IP on the phone page
const char* LAMP_NAME[3]       = { "Desk lamp", "Floor lamp", "Bedside lamp" };
// Those three are the starting "School" setup. "Home" starts empty: add its lamps on the page.
const uint8_t MAX_LAMPS = 6;            // lamps per setup
const uint8_t NUM_SETUPS = 2;
const char* SETUP_NAME[NUM_SETUPS] = { "School", "Home" };

// --- Reliability ---
const uint32_t WIFI_RETRY_MS        = 30UL * 1000;
const uint32_t WIFI_RESTART_MS      = 5UL * 60 * 1000;
const uint32_t SINRIC_RESTART_MS    = 10UL * 60 * 1000;
const uint32_t LOW_HEAP_RESTART     = 20000;
const uint32_t WATCHDOG_SECONDS     = 30;

// =================== END USER CONFIG ===================

// A saved clock "look" (for WiZ remote buttons and WiZ scenes). Defined up here, before
// any function, because Arduino adds function declarations above the first function.
struct Look {
  uint8_t  valid, on, mode, bri, speed, c2auto, perDigit, reserved;
  uint32_t color, color2, colon;
  uint32_t dc[4];
};
struct SceneLook { uint8_t sceneId; uint8_t reserved[3]; Look look; };
// A learned remote button: the lamp states (color/scene + brightness fingerprints) that button
// produces, from ANY lamp in either setup. mask bit k = key[k] is in use. Shared by School and
// Home, so a button learned in one place keeps working in the other.
struct Trigger { uint8_t valid, mask, reserved[2]; uint32_t key[6]; };   // key[MAX_LAMPS]
struct TriggerV1 { uint8_t valid, mask, reserved[2]; uint32_t key[3]; };  // older 3-lamp format (read once to convert)

// Order = "Clock Mode" brightness: Solid off, then 10%, 20% ... 80%
enum Mode : uint8_t { MODE_SOLID, MODE_SNAKE, MODE_BREATHE, MODE_BREATHE2, MODE_SNAKE2,
                      MODE_RAINBOW, MODE_FIRE, MODE_MUSIC, MODE_DYNAMIC, MODE_COUNT };

constexpr uint16_t LEDS_PER_DIGIT = 7 * LEDS_PER_SEGMENT;
constexpr uint16_t NUM_LEDS = NUM_DIGITS * LEDS_PER_DIGIT + COLON_LEDS;

CRGB leds[NUM_LEDS];
uint8_t segPos[7];

// ---- digit-shape paths for the snake modes ----
enum Corner : uint8_t { CORNER_TL, CORNER_TR, CORNER_ML, CORNER_MR, CORNER_BL, CORNER_BR };
const uint8_t SEG_ENDS[7][2] = {
  {CORNER_TL, CORNER_TR}, {CORNER_TR, CORNER_MR}, {CORNER_MR, CORNER_BR}, {CORNER_BL, CORNER_BR}, {CORNER_ML, CORNER_BL}, {CORNER_TL, CORNER_ML}, {CORNER_ML, CORNER_MR}
};
uint8_t segEntry[7];

struct Stroke { uint8_t seg, from; };
const Stroke STROKES[11][7] = {
  {{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR},{D,CORNER_BR},{E,CORNER_BL},{F,CORNER_ML}},          // 0
  {{B,CORNER_TR},{C,CORNER_MR}},                                                                    // 1
  {{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{E,CORNER_ML},{D,CORNER_BL}},                         // 2
  {{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{C,CORNER_MR},{D,CORNER_BR}},                         // 3
  {{F,CORNER_TL},{G,CORNER_ML},{B,CORNER_TR},{C,CORNER_MR}},                                       // 4
  {{A,CORNER_TR},{F,CORNER_TL},{G,CORNER_ML},{C,CORNER_MR},{D,CORNER_BR}},                         // 5
  {{A,CORNER_TR},{F,CORNER_TL},{E,CORNER_ML},{D,CORNER_BL},{C,CORNER_BR},{G,CORNER_MR}},          // 6
  {{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR}},                                                      // 7
  {{F,CORNER_ML},{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{E,CORNER_ML},{D,CORNER_BL},{C,CORNER_BR}}, // 8
  {{G,CORNER_MR},{F,CORNER_ML},{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR},{D,CORNER_BR}},          // 9
  {{G,CORNER_ML}}                                                                                   // dash
};
const uint8_t STROKE_COUNT[11] = { 6, 2, 5, 5, 4, 5, 6, 3, 7, 6, 1 };
const uint8_t CHAR_DASH = 10, CHAR_BLANK = 255;

uint16_t pathLeds[NUM_LEDS];   // lit LEDs in "writing" order for this frame
uint8_t  pathDigit[NUM_LEDS];  // which digit each path LED belongs to (4 = colon)
uint16_t pathLen = 0;
uint16_t digPathStart[NUM_DIGITS], digPathLen[NUM_DIGITS];

bool segmentsShareCorner(uint8_t s1, uint8_t s2, uint8_t& corner) {
  for (uint8_t i = 0; i < 2; i++)
    for (uint8_t j = 0; j < 2; j++)
      if (SEG_ENDS[s1][i] == SEG_ENDS[s2][j]) { corner = SEG_ENDS[s1][i]; return true; }
  return false;
}

void computeSegmentDirections() {
  for (uint8_t k = 0; k < 7; k++) {
    uint8_t s = SEGMENT_ORDER[k], c;
    uint8_t entry = SEG_ENDS[s][0];
    if (k < 6 && segmentsShareCorner(s, SEGMENT_ORDER[k + 1], c))
      entry = (SEG_ENDS[s][0] == c) ? SEG_ENDS[s][1] : SEG_ENDS[s][0];
    else if (k > 0 && segmentsShareCorner(s, SEGMENT_ORDER[k - 1], c))
      entry = c;
    segEntry[s] = entry;
  }
}

Preferences prefs;
WebServer server(80);

// Light settings (Google Home or phone page)
bool     lightOn       = true;
CRGB     mainColor     = CRGB(DEFAULT_COLOR);
uint8_t  brightnessPct = DEFAULT_BRIGHTNESS;   // 0-100

// Display settings
uint8_t  displayMode = MODE_SOLID;
uint8_t  lastEffect  = MODE_SNAKE;
uint8_t  effectSpeed = 128;           // 1-255
uint32_t color2      = 0x0040FF;
bool     color2Auto  = true;
int16_t  shadeAmount = 90;

// ---- version 2 settings ----
bool     perDigit    = false;                                        // separate digit colors
uint32_t digitColor[4] = { 0xFF3C00, 0xFF3C00, 0x00C8FF, 0x00C8FF };  // hour tens, hour ones, min tens, min ones
uint32_t colonColor  = 0xFFFFFF;
bool     use24h      = DEFAULT_24_HOUR;
bool     leadZero    = DEFAULT_LEADING_ZERO;
bool     blinkColon  = DEFAULT_BLINK_COLON;
bool     nightDimOn  = false;
uint16_t nightFrom   = 23 * 60, nightTo = 7 * 60;                    // minutes after midnight
uint8_t  nightLevel  = 10;                                           // percent
uint8_t  transStyle  = 1;                                            // 0 none, 1 wipe, 2 melt
const uint16_t TRANS_MS = 900;
bool     alarmFx     = true;                                         // countdown + flash
bool     offDimRed   = true;                                         // when off: time in dim red (false = dark)
volatile uint32_t timerEndMs = 0;                                    // 0 = no timer
volatile uint32_t flashUntil = 0;
// Dynamic mode (palette + effect, from the Light Deck app)
uint32_t dynPal[6]   = { 0xFF3A3A, 0xFF8A00, 0, 0, 0, 0 };
uint8_t  dynN = 2, dynGrad = 1, dynLoop = 1, dynSpeed = 50;          // grad: 0 none,1 flow,2 shooting star,3 sparkle,4 rainbow; loop: 0 jump,1 gradual,2 pulse
// Music sync (beats from the hub)
uint32_t musicPal[6] = { 0xFF3EF0, 0x29F0FF, 0xFFD23F, 0, 0, 0 };
uint8_t  musicN = 3;
volatile uint32_t beatAtMs = 0;
volatile uint8_t  beatLvl  = 0;
volatile uint32_t beatIdx  = 0;
volatile uint32_t beatStepMs = 0;          // when the music last moved to the next color
float musicSm = 0;                         // smoothed music brightness (updated once per frame)

// WiZ lamps + remote
// The ACTIVE setup's lamps (copied in/out of the setup arrays below when you switch).
// A slot is in use when it has a name or an IP.
String   lampIp[MAX_LAMPS];
String   lampName[MAX_LAMPS];
String   lampMac[MAX_LAMPS];               // filled in when known; used to find a lamp again after its IP changes
uint32_t lampHeardMs[MAX_LAMPS] = {0};
int      lampScene[MAX_LAMPS]   = {-1, -1, -1, -1, -1, -1};
uint32_t lampKey[MAX_LAMPS]     = {0};
// Both saved setups
uint8_t  activeSetup = 0;
String   setupIp[NUM_SETUPS][MAX_LAMPS], setupName[NUM_SETUPS][MAX_LAMPS], setupMac[NUM_SETUPS][MAX_LAMPS];
int8_t   setupFollow[NUM_SETUPS] = {-1, -1};
uint32_t lastRegisterMs = 0;               // 0 = register with the lamps right away
// "Find lamps" (broadcast search; works on home routers, blocked on school Wi-Fi)
struct FoundLamp { String ip, mac, module; };
const uint8_t MAX_FOUND = 10;
FoundLamp found[MAX_FOUND];
uint8_t  foundN = 0;
uint32_t scanUntil = 0, scanNextSend = 0;
bool     scanQuiet = false;                // background search for a lamp that went quiet (not shown on the page)
uint32_t lastAutoFindMs = 0;
// Blink a lamp so you can see which one it is
String   blinkIp;                          // lamp being blinked ("" = none)
uint8_t  blinkStep = 0;                    // 0 waiting for its current state, 1..8 flashing, 9 restore
uint32_t blinkNextMs = 0, blinkQuietUntil = 0;
String   blinkSaved;
String   blinkLastIp;                      // stays set after the blink, for the quiet period                       // the lamp's state before blinking (its getPilot reply)
int8_t   followLamp     = -1;          // -1 off, else copy that lamp's color and on/off
uint32_t remoteQuietUntil = 0;         // ignore lamp updates right after a remote press
volatile uint8_t  pendingBtn = 0;
volatile uint32_t lastSeq = 0;
volatile uint8_t  lastRemoteMac[6] = {0};
// Raw ESP-NOW packets for the Remote monitor (the receive callback fills this small queue)
struct RawPkt { uint8_t len; uint8_t mac[6]; int8_t rssi; uint8_t data[24]; };
const uint8_t RAW_Q = 8;
volatile RawPkt rawQ[RAW_Q];
volatile uint8_t rawHead = 0, rawTail = 0;
// Remote monitor log (newest last), shown on the page
struct MonEntry { uint32_t ms; String text; };
const uint8_t MON_N = 30;
MonEntry monLog[MON_N];
uint32_t monCount = 0;                     // total entries ever added (the page asks for newer ones)
void monAdd(const String& t) {
  MonEntry& e = monLog[monCount % MON_N];
  e.ms = millis(); e.text = t; monCount++;
}
uint8_t  lastBtn = 0;
uint32_t lastBtnMs = 0;
uint8_t  remoteMac[6] = {0};
bool     remoteLocked = false;
bool     espNowOk = false;

// Looks: what the clock switches to for remote buttons 1-4 + Night, and for WiZ scenes
// (the Look type itself is defined near the top of the file)
Look btnLooks[5];                       // 0-3 = preset buttons 1-4, 4 = Night
Trigger triggers[5];                    // learned lamp states for those same buttons
int8_t   learnSlot = -1;                // button being learned, -1 = not learning
uint32_t learnUntil = 0, learnCloseAt = 0;
uint8_t  learnMask = 0;
uint32_t learnKeys[MAX_LAMPS];
uint8_t  learnResult = 0;               // 0 none, 1 learned, 2 timed out (shown on the page)
int8_t   lastTrigSlot = -1;
uint32_t lastTrigMs = 0;
uint8_t  offAct = 0;                    // all lamps turn off:  0 nothing, 1 clock off, 2 Night look
uint8_t  onAct  = 0;                    // a lamp comes back on: 0 nothing, 1 clock on
bool     followDim = true;              // remote brighter/dimmer (lamp brightness changes) also change the clock
uint32_t lampBase[MAX_LAMPS] = {0};     // each lamp's fingerprint without brightness
int      lampDim[MAX_LAMPS]  = {0};
uint32_t lastDimMs = 0;
int8_t   lampOn[MAX_LAMPS] = {-1, -1, -1, -1, -1, -1};
Trigger  setupTrig[NUM_SETUPS][5];      // only used once, to merge older per-setup learned buttons
const uint32_t LEARN_WAIT_MS = 30000, LEARN_COLLECT_MS = 2500;
const uint8_t MAX_SCENE_LOOKS = 6;
SceneLook sceneLooks[MAX_SCENE_LOOKS];

// Changes made on the clock/page that Google Home should hear about
bool     reportLight = false, reportMode = false;
uint32_t lastLocalChange = 0;

// IP scroll (quick tap on BOOT)
char     scrollText[40] = "";
uint32_t scrollStart = 0;
bool     scrolling = false;

// Reliability / diagnostics
volatile bool     renderPaused   = false;
volatile uint32_t frameCount     = 0;
volatile uint32_t lastFrameMs    = 0;
volatile uint32_t displayFps     = 0;
volatile bool     sinricOnline   = false;
uint32_t sinricOnlineSince = 0, sinricOfflineSince = 0;
uint32_t wifiDisconnects   = 0;
volatile uint8_t  lastDisconnectReason = 0;
uint32_t slowestLoopMs     = 0;
uint32_t slowestLoopEver   = 0;
const char* bootReason     = "unknown";
String diagText();
String linkDiag();
void restartClock(const char* why);

// Light panel / hub link (WiZ-style UDP)
const uint16_t PANEL_PORT = 38899;
const uint16_t LAMP_PUSH_PORT = 38900;     // WiZ lamps push "syncPilot" here
WiFiUDP  panelUdp;
WiFiUDP  lampUdp;
bool     panelSaveDue = false;
uint32_t panelLastChange = 0;

const uint8_t DIGIT_MASK[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
const uint8_t MASK_DASH  = 0x40;
const uint8_t MASK_BLANK = 0x00;
const uint8_t MASK_A     = 0x77;
const uint8_t MASK_P     = 0x73;
const uint8_t MASK_U     = 0x3E;
const CRGB    MARK       = CRGB(255, 255, 255);

// Keys and the update password live in the clock's flash ("keys" settings). The first time
// a build that has them compiled in runs, they're copied there; builds without them
// (like the automatic updates from GitHub) keep using the saved ones.
String skAppKey, skAppSecret, skClockId, skModeId, skSnakeId, updPass;
// Automatic updates
bool     autoUpdate = true;                 // saved setting "aupd"
uint32_t lastUpdCheckMs = 0;
bool     updCheckNow = false;               // "Check now" on the page
uint32_t latestVersion = 0;
String   updStatus = "Not checked yet";
void loadSecrets() {
  Preferences k;
  k.begin("keys", false);
  auto pick = [&](const char* name, const char* built) -> String {
    String v = k.getString(name, "");
    String b = built ? String(built) : String("");
    if (b == "change-me") b = "";                      // placeholder from secrets.example.h
    if (b.length() && v != b) { k.putString(name, b); v = b; }   // a build with real values updates the saved ones
    return v;
  };
  skAppKey    = pick("app",  SINRIC_APP_KEY);
  skAppSecret = pick("sec",  SINRIC_APP_SECRET);
  skClockId   = pick("clk",  CLOCK_DEVICE_ID);
  skModeId    = pick("mode", MODE_DEVICE_ID);
  skSnakeId   = pick("snk",  SNAKE2_DEVICE_ID);
  updPass     = pick("upd",  UPDATE_PASSWORD);
  if (!updPass.length()) updPass = "change-me";        // only if no password was ever set
  k.end();
  Serial.printf("Keys: Google Home %s, update password %s\n", skAppKey.length() ? "set" : "not set", "set");
}

bool sinricEnabled() { return skAppKey.length() > 0 && skClockId.length() > 0; }
uint32_t rgbOf(const CRGB& c) { return (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b; }
void markSave() { panelSaveDue = true; panelLastChange = millis(); }

// ---------- settings ----------

// ---------- Light setups (School / Home) ----------

void startLampScan(bool quiet);
void addTriggerKey(Trigger& T, uint32_t key);
bool triggerHas(const Trigger& T, uint32_t key);

bool lampUsed(uint8_t i) { return i < MAX_LAMPS && (lampIp[i].length() || lampName[i].length()); }

uint8_t lampCount() { uint8_t n = 0; for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampUsed(i)) n++; return n; }

// Forget what we last heard from each lamp (after switching setups or changing a lamp)
void resetLampState(int8_t only) {          // only = one lamp slot, or -1 for all
  for (uint8_t i = 0; i < MAX_LAMPS; i++) {
    if (only >= 0 && i != only) continue;
    lampHeardMs[i] = 0; lampScene[i] = -1; lampKey[i] = 0;
    lampBase[i] = 0; lampDim[i] = 0; lampOn[i] = -1; learnKeys[i] = 0;
  }
  lastRegisterMs = 0;                       // sign up with the (new) lamps right away
}

// Copy the active lamps into their setup's saved slots
void storeActiveSetup() {
  for (uint8_t i = 0; i < MAX_LAMPS; i++) {
    setupIp[activeSetup][i] = lampIp[i]; setupName[activeSetup][i] = lampName[i]; setupMac[activeSetup][i] = lampMac[i];
  }
  setupFollow[activeSetup] = followLamp;
}

// Make setup s the active one
void loadActiveSetup(uint8_t s) {
  activeSetup = s < NUM_SETUPS ? s : 0;
  for (uint8_t i = 0; i < MAX_LAMPS; i++) {
    lampIp[i] = setupIp[activeSetup][i]; lampName[i] = setupName[activeSetup][i]; lampMac[i] = setupMac[activeSetup][i];
  }
  followLamp = setupFollow[activeSetup];
  if (followLamp < -1 || followLamp >= MAX_LAMPS || (followLamp >= 0 && !lampUsed(followLamp))) followLamp = -1;
  learnSlot = -1;
  foundN = 0;
  resetLampState(-1);
}

void switchSetup(uint8_t s) {
  if (s >= NUM_SETUPS || s == activeSetup) return;
  storeActiveSetup();
  loadActiveSetup(s);
  Serial.printf("Light setup -> %s (%u lamps)\n", SETUP_NAME[activeSetup], lampCount());
  if (activeSetup == 1) startLampScan(false);           // Home: look for lamps right away
}

// Read both setups from flash. The first time this firmware runs, the old 3-lamp
// settings become the "School" setup, so nothing has to be set up again.
void loadLampSetups() {
  memset(setupTrig, 0, sizeof(setupTrig));
  if (prefs.getBool("lampv2", false)) {
    char key[12];
    for (uint8_t s = 0; s < NUM_SETUPS; s++) {
      for (uint8_t i = 0; i < MAX_LAMPS; i++) {
        snprintf(key, sizeof(key), "s%uip%u", s, i); setupIp[s][i]   = prefs.getString(key, "");
        snprintf(key, sizeof(key), "s%unm%u", s, i); setupName[s][i] = prefs.getString(key, "");
        snprintf(key, sizeof(key), "s%umc%u", s, i); setupMac[s][i]  = prefs.getString(key, "");
      }
      snprintf(key, sizeof(key), "s%ufol", s); setupFollow[s] = prefs.getChar(key, -1);
      snprintf(key, sizeof(key), "s%utrig", s);
      if (prefs.isKey(key) && prefs.getBytesLength(key) == sizeof(setupTrig[s])) prefs.getBytes(key, setupTrig[s], sizeof(setupTrig[s]));
    }
  } else {
    for (uint8_t s = 0; s < NUM_SETUPS; s++) for (uint8_t i = 0; i < MAX_LAMPS; i++) { setupIp[s][i] = ""; setupName[s][i] = ""; setupMac[s][i] = ""; }
    for (uint8_t i = 0; i < 3; i++) {
      setupIp[0][i]   = prefs.getString((String("lamp") + i).c_str(), DEFAULT_LAMP_IP[i]);
      setupName[0][i] = LAMP_NAME[i];
    }
    setupFollow[0] = prefs.getChar("follow", -1); if (setupFollow[0] > 2) setupFollow[0] = -1;
    setupFollow[1] = -1;
    TriggerV1 old[5];
    if (prefs.isKey("trig") && prefs.getBytesLength("trig") == sizeof(old)) {
      prefs.getBytes("trig", old, sizeof(old));
      for (uint8_t n = 0; n < 5; n++) {
        setupTrig[0][n].valid = old[n].valid; setupTrig[0][n].mask = old[n].mask;
        for (uint8_t i = 0; i < 3; i++) setupTrig[0][n].key[i] = old[n].key[i];
      }
    }
    Serial.println("Lamp settings moved into the \"School\" setup");
  }
  // Learned remote buttons, shared by both setups
  memset(triggers, 0, sizeof(triggers));
  if (prefs.isKey("trigs") && prefs.getBytesLength("trigs") == sizeof(triggers)) prefs.getBytes("trigs", triggers, sizeof(triggers));
  else {                                         // merge the older per-setup buttons (per-lamp keys) into the shared list
    for (uint8_t s = 0; s < NUM_SETUPS; s++)
      for (uint8_t n = 0; n < 5; n++) {
        if (!setupTrig[s][n].valid) continue;
        for (uint8_t i = 0; i < MAX_LAMPS; i++) if (setupTrig[s][n].mask & (1 << i)) addTriggerKey(triggers[n], setupTrig[s][n].key[i]);
      }
  }
  loadActiveSetup(prefs.getUChar("setup", 0));
}

// Add one lamp state to a button's list (skip duplicates; when full, drop the oldest)
void addTriggerKey(Trigger& T, uint32_t key) {
  if (!key) return;
  for (uint8_t k = 0; k < MAX_LAMPS; k++) if ((T.mask & (1 << k)) && T.key[k] == key) { T.valid = 1; return; }
  for (uint8_t k = 0; k < MAX_LAMPS; k++)
    if (!(T.mask & (1 << k))) { T.key[k] = key; T.mask |= 1 << k; T.valid = 1; return; }
  for (uint8_t k = 0; k + 1 < MAX_LAMPS; k++) T.key[k] = T.key[k + 1];
  T.key[MAX_LAMPS - 1] = key; T.valid = 1;
}

bool triggerHas(const Trigger& T, uint32_t key) {
  if (!T.valid) return false;
  for (uint8_t k = 0; k < MAX_LAMPS; k++) if ((T.mask & (1 << k)) && T.key[k] == key) return true;
  return false;
}

// Lamp names: keep them short and free of characters that would break the page
String cleanName(String v, uint8_t slot) {
  String o;
  for (unsigned i = 0; i < v.length() && o.length() < 20; i++) {
    char c = v[i];
    if (c >= 32 && c < 127 && c != '"' && c != '\\' && c != '<' && c != '>' && c != '&') o += c;
  }
  o.trim();
  if (!o.length()) o = "Lamp " + String(slot + 1);
  return o;
}

int8_t firstFreeLamp() { for (uint8_t i = 0; i < MAX_LAMPS; i++) if (!lampUsed(i)) return i; return -1; }

void removeLamp(uint8_t i) {
  if (i >= MAX_LAMPS) return;
  lampIp[i] = ""; lampName[i] = ""; lampMac[i] = "";
  if (followLamp == i) followLamp = -1;
  resetLampState(i);
}

// Add a lamp to the first free slot (ip may be empty: you type it in afterwards)
void addLamp(const String& ip, const String& mac) {
  int8_t i = firstFreeLamp();
  if (i < 0) return;
  lampIp[i] = ip; lampMac[i] = mac; lampName[i] = "Lamp " + String(i + 1);
  resetLampState(i);
}

// Start a search for WiZ lamps on this network
void startLampScan(bool quiet) {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!quiet) foundN = 0;
  scanQuiet = quiet;
  scanUntil = millis() + 3500;
  scanNextSend = 0;
}

// Called from loop(): sends the search a few times while it's running
void lampScanTick() {
  if (!scanUntil) return;
  uint32_t now = millis();
  if ((int32_t)(now - scanUntil) >= 0) { scanUntil = 0; return; }
  if (scanNextSend && (int32_t)(now - scanNextSend) < 0) return;
  scanNextSend = now + 1000;
  char reg[200];
  snprintf(reg, sizeof(reg),
           "{\"method\":\"registration\",\"params\":{\"phoneMac\":\"%s\",\"register\":false,\"phoneIp\":\"%s\",\"id\":\"1\"}}",
           macPlain(), WiFi.localIP().toString().c_str());
  const char* msgs[2] = { "{\"method\":\"getSystemConfig\",\"params\":{}}", reg };
  IPAddress targets[2] = { WiFi.broadcastIP(), IPAddress(255, 255, 255, 255) };
  for (uint8_t t = 0; t < 2; t++) for (uint8_t m = 0; m < 2; m++) { panelUdp.beginPacket(targets[t], PANEL_PORT); panelUdp.print(msgs[m]); panelUdp.endPacket(); }
}

// A lamp answered (search reply or registration reply)
void lampReply(const String& s, const String& from) {
  String mac;
  int m = s.indexOf("\"mac\":\"");
  if (m >= 0) { int e = s.indexOf('"', m + 7); if (e > m) mac = s.substring(m + 7, e); }
  mac.toLowerCase();
  if (from == WiFi.localIP().toString()) return;   // our own broadcast
  // a lamp we know by IP: remember its MAC
  for (uint8_t i = 0; i < MAX_LAMPS; i++)
    if (lampUsed(i) && lampIp[i] == from && mac.length() && lampMac[i] != mac) { lampMac[i] = mac; markSave(); }
  if (!mac.length()) return;
  // a lamp we know by MAC at a new IP (moved after a power outage): update it
  for (uint8_t i = 0; i < MAX_LAMPS; i++)
    if (lampUsed(i) && lampMac[i] == mac && lampIp[i] != from) {
      Serial.printf("%s moved to %s, updated\n", lampName[i].c_str(), from.c_str());
      lampIp[i] = from; resetLampState(i); markSave();
    }
  if (scanQuiet || !scanUntil) return;
  String mod;
  int k = s.indexOf("\"moduleName\":\"");
  if (k >= 0) { int e = s.indexOf('"', k + 14); if (e > k) mod = s.substring(k + 14, e); }
  for (unsigned c = 0; c < mod.length(); c++) if (!isalnum((unsigned char)mod[c]) && mod[c] != '_' && mod[c] != '-') mod[c] = '_';
  for (uint8_t f = 0; f < foundN; f++)
    if (found[f].mac == mac) { if (mod.length()) found[f].module = mod; return; }   // already listed (fill in its model)
  if (foundN >= MAX_FOUND) return;
  found[foundN++] = { from, mac, mod };
  Serial.printf("Found WiZ lamp %s (%s %s)\n", from.c_str(), mac.c_str(), mod.c_str());
}

// Every minute: if a lamp with a known MAC has gone quiet for 3 minutes, search for it
void autoFindLamps() {
  uint32_t now = millis();
  if (now - lastAutoFindMs < 60000 || scanUntil) return;
  lastAutoFindMs = now;
  if (activeSetup == 1) { startLampScan(true); return; }    // Home network allows searching: keep lamp IPs fresh
  for (uint8_t i = 0; i < MAX_LAMPS; i++)
    if (lampUsed(i) && lampMac[i].length() && (!lampHeardMs[i] || now - lampHeardMs[i] > 180000)) { startLampScan(true); return; }
}

// ---------- Blink a lamp (which light is which?) ----------

void lampSend(const String& ip, const String& msg) {
  IPAddress a;
  if (!a.fromString(ip)) return;
  panelUdp.beginPacket(a, PANEL_PORT); panelUdp.print(msg); panelUdp.endPacket();
}

void startBlink(const String& ip) {
  bool known = false;
  for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampUsed(i) && lampIp[i] == ip) known = true;
  for (uint8_t f = 0; f < foundN; f++) if (found[f].ip == ip) known = true;
  if (!known || WiFi.status() != WL_CONNECTED) return;
  if (blinkIp.length() && blinkIp != ip && blinkStep >= 1) lampSend(blinkIp, "{\"method\":\"setPilot\",\"params\":{\"state\":true}}");
  blinkIp = ip; blinkLastIp = ip; blinkSaved = ""; blinkStep = 0;
  blinkNextMs = millis() + 700;                  // wait up to 0.7 s for its current state
  blinkQuietUntil = millis() + 8000;
  lampSend(ip, "{\"method\":\"getPilot\",\"params\":{}}");
  Serial.printf("Blinking lamp %s\n", ip.c_str());
}

// Put the lamp back the way it was (from its getPilot reply)
void restoreBlink() {
  const String& s = blinkSaved;
  String m;
  if (!s.length()) m = "{\"method\":\"setPilot\",\"params\":{\"state\":true,\"temp\":2700,\"dimming\":60}}";
  else if (s.indexOf("\"state\":false") >= 0) m = "{\"method\":\"setPilot\",\"params\":{\"state\":false}}";
  else {
    int scene = 0, r = -1, g = -1, b = -1, c = -1, w = -1, temp = 0, dim = 100, speed = 0;
    panelInt(s, "sceneId", scene); panelInt(s, "r", r); panelInt(s, "g", g); panelInt(s, "b", b);
    panelInt(s, "c", c); panelInt(s, "w", w); panelInt(s, "temp", temp); panelInt(s, "dimming", dim); panelInt(s, "speed", speed);
    m = "{\"method\":\"setPilot\",\"params\":{\"state\":true,\"dimming\":" + String(constrain(dim, 10, 100));
    if (scene > 0) { m += ",\"sceneId\":" + String(scene); if (speed > 0) m += ",\"speed\":" + String(speed); }
    else if (temp > 0) m += ",\"temp\":" + String(temp);
    else if (r >= 0 && g >= 0 && b >= 0) {
      m += ",\"r\":" + String(r) + ",\"g\":" + String(g) + ",\"b\":" + String(b);
      if (c >= 0) m += ",\"c\":" + String(c);
      if (w >= 0) m += ",\"w\":" + String(w);
    }
    m += "}}";
  }
  lampSend(blinkIp, m);
}

// Called from loop(): 4 bright flashes, then restore
void blinkTick() {
  if (!blinkIp.length() || (int32_t)(millis() - blinkNextMs) < 0) return;
  if (blinkStep >= 9) { restoreBlink(); blinkIp = ""; blinkQuietUntil = millis() + 3000; return; }
  blinkStep++;
  if (blinkStep == 9) { blinkNextMs = millis() + 300; return; }
  bool on = blinkStep % 2 == 1;
  lampSend(blinkIp, on ? "{\"method\":\"setPilot\",\"params\":{\"state\":true,\"r\":0,\"g\":180,\"b\":255,\"dimming\":100}}"
                       : "{\"method\":\"setPilot\",\"params\":{\"state\":false}}");
  blinkNextMs = millis() + 450;
}

void saveSettings() {
  prefs.putBool("on", lightOn);
  prefs.putUInt("rgb", rgbOf(mainColor));
  prefs.putUChar("bri", brightnessPct);
  prefs.putUChar("mode", displayMode);
  prefs.putUChar("last", lastEffect);
  prefs.putUChar("speed", effectSpeed);
  prefs.putUInt("c2", color2);
  prefs.putBool("c2auto", color2Auto);
  prefs.putShort("shade2", shadeAmount);
  // version 2
  prefs.putBool("pd", perDigit);
  prefs.putBytes("dc", digitColor, sizeof(digitColor));
  prefs.putUInt("colon", colonColor);
  prefs.putBool("h24", use24h);
  prefs.putBool("lead", leadZero);
  prefs.putBool("blink", blinkColon);
  prefs.putBool("ndon", nightDimOn);
  prefs.putUShort("ndf", nightFrom);
  prefs.putUShort("ndt", nightTo);
  prefs.putUChar("ndl", nightLevel);
  prefs.putUChar("trans", transStyle);
  prefs.putBool("afx", alarmFx);
  prefs.putBool("offred", offDimRed);
  prefs.putBytes("dpal", dynPal, sizeof(dynPal));
  prefs.putUChar("dn", dynN); prefs.putUChar("dg", dynGrad); prefs.putUChar("dl", dynLoop); prefs.putUChar("dsp", dynSpeed);
  prefs.putBytes("mpal", musicPal, sizeof(musicPal));
  prefs.putUChar("mn", musicN);
  storeActiveSetup();
  prefs.putUChar("setup", activeSetup);
  for (uint8_t s = 0; s < NUM_SETUPS; s++) {
    char key[12];
    for (uint8_t i = 0; i < MAX_LAMPS; i++) {
      snprintf(key, sizeof(key), "s%uip%u", s, i); prefs.putString(key, setupIp[s][i]);
      snprintf(key, sizeof(key), "s%unm%u", s, i); prefs.putString(key, setupName[s][i]);
      snprintf(key, sizeof(key), "s%umc%u", s, i); prefs.putString(key, setupMac[s][i]);
    }
    snprintf(key, sizeof(key), "s%ufol", s); prefs.putChar(key, setupFollow[s]);
  }
  prefs.putBytes("trigs", triggers, sizeof(triggers));   // learned remote buttons (shared by both setups)
  prefs.putBool("lampv2", true);
  prefs.putBytes("rmac", remoteMac, 6);
  prefs.putBool("rlock", remoteLocked);
  prefs.putBytes("looks", btnLooks, sizeof(btnLooks));
  prefs.putBytes("slooks", sceneLooks, sizeof(sceneLooks));
  prefs.putUChar("offa", offAct);
  prefs.putUChar("ona", onAct);
  prefs.putBool("fdim", followDim);
  prefs.putBool("aupd", autoUpdate);
}

void loadSettings() {
  lightOn       = prefs.getBool("on", true);
  mainColor     = CRGB(prefs.getUInt("rgb", DEFAULT_COLOR));
  brightnessPct = prefs.getUChar("bri", DEFAULT_BRIGHTNESS);
  if (brightnessPct > 100) brightnessPct = DEFAULT_BRIGHTNESS;
  displayMode   = prefs.getUChar("mode", MODE_SOLID);
  if (displayMode >= MODE_COUNT) displayMode = MODE_SOLID;
  lastEffect    = prefs.getUChar("last", MODE_SNAKE);
  if (lastEffect == MODE_SOLID || lastEffect >= MODE_COUNT) lastEffect = MODE_SNAKE;
  effectSpeed   = prefs.getUChar("speed", 128);
  if (effectSpeed == 0) effectSpeed = 128;
  color2        = prefs.getUInt("c2", 0x0040FF);
  color2Auto    = prefs.getBool("c2auto", true);
  shadeAmount   = prefs.getShort("shade2", 90);
  if (shadeAmount < -200 || shadeAmount > 230) shadeAmount = 90;
  // version 2 (defaults when not saved yet)
  perDigit   = prefs.getBool("pd", false);
  if (prefs.isKey("dc")) prefs.getBytes("dc", digitColor, sizeof(digitColor));
  colonColor = prefs.getUInt("colon", 0xFFFFFF);
  use24h     = prefs.getBool("h24", DEFAULT_24_HOUR);
  leadZero   = prefs.getBool("lead", DEFAULT_LEADING_ZERO);
  blinkColon = prefs.getBool("blink", DEFAULT_BLINK_COLON);
  nightDimOn = prefs.getBool("ndon", false);
  nightFrom  = prefs.getUShort("ndf", 23 * 60) % 1440;
  nightTo    = prefs.getUShort("ndt", 7 * 60) % 1440;
  nightLevel = constrain(prefs.getUChar("ndl", 10), 1, 100);
  transStyle = prefs.getUChar("trans", 1); if (transStyle > 2) transStyle = 1;
  alarmFx    = prefs.getBool("afx", true);
  offDimRed  = prefs.getBool("offred", true);
  if (prefs.isKey("dpal")) prefs.getBytes("dpal", dynPal, sizeof(dynPal));
  dynN = constrain(prefs.getUChar("dn", 2), 1, 6);
  dynGrad = prefs.getUChar("dg", 1); if (dynGrad > 4) dynGrad = 1;
  dynLoop = prefs.getUChar("dl", 1); if (dynLoop > 2) dynLoop = 1;
  dynSpeed = constrain(prefs.getUChar("dsp", 50), 5, 150);
  if (prefs.isKey("mpal")) prefs.getBytes("mpal", musicPal, sizeof(musicPal));
  musicN = constrain(prefs.getUChar("mn", 3), 1, 6);
  loadLampSetups();
  if (prefs.isKey("rmac")) prefs.getBytes("rmac", remoteMac, 6);
  remoteLocked = prefs.getBool("rlock", false);
  if (prefs.isKey("looks") && prefs.getBytesLength("looks") == sizeof(btnLooks)) prefs.getBytes("looks", btnLooks, sizeof(btnLooks));
  if (prefs.isKey("slooks") && prefs.getBytesLength("slooks") == sizeof(sceneLooks)) prefs.getBytes("slooks", sceneLooks, sizeof(sceneLooks));
  bool oldOffWith = prefs.getBool("offw", false);          // the earlier single on/off switch
  offAct = prefs.getUChar("offa", oldOffWith ? 1 : 0); if (offAct > 2) offAct = 0;
  onAct  = prefs.getUChar("ona",  oldOffWith ? 1 : 0); if (onAct > 1) onAct = 0;
  followDim = prefs.getBool("fdim", true);
  autoUpdate = prefs.getBool("aupd", true);
}

void setMode(uint8_t m) {
  if (m >= MODE_COUNT) return;
  displayMode = m;
  if (m != MODE_SOLID) lastEffect = m;
}

uint8_t pctToMode(int pct) {
  if (pct < 5) return MODE_SOLID;
  int m = (pct + 5) / 10;
  return m >= MODE_COUNT ? MODE_COUNT - 1 : m;
}
int modeToPct(uint8_t m) { return m * 10; }

CRGB normalizeColor(CRGB c) {
  uint8_t mx = max(c.r, max(c.g, c.b));
  if (mx == 0) return CRGB(255, 255, 255);
  return CRGB((uint16_t)c.r * 255 / mx, (uint16_t)c.g * 255 / mx, (uint16_t)c.b * 255 / mx);
}

// A single color from Google Home / panel / lamp: back to one color for every digit
void setMainColor(CRGB c) { mainColor = normalizeColor(c); perDigit = false; }

// ---------- looks (remote buttons and WiZ scenes) ----------

Look captureLook() {
  Look L;
  memset(&L, 0, sizeof(L));
  L.valid = 1; L.on = lightOn; L.mode = displayMode; L.bri = brightnessPct; L.speed = effectSpeed;
  L.c2auto = color2Auto; L.perDigit = perDigit;
  L.color = rgbOf(mainColor); L.color2 = color2; L.colon = colonColor;
  memcpy(L.dc, digitColor, sizeof(L.dc));
  return L;
}

void applyLook(const Look& L) {
  if (!L.valid) return;
  lightOn = L.on;
  setMode(L.mode < MODE_COUNT ? L.mode : MODE_SOLID);
  brightnessPct = constrain(L.bri, 1, 100);
  effectSpeed = L.speed ? L.speed : 128;
  color2Auto = L.c2auto; perDigit = L.perDigit;
  mainColor = CRGB(L.color); color2 = L.color2; colonColor = L.colon;
  memcpy(digitColor, L.dc, sizeof(digitColor));
  reportLight = reportMode = true;
  lastLocalChange = millis();
  markSave();
}

// ---------- drawing ----------

uint16_t digitStart(uint8_t d) {
  uint8_t p = STRIP_STARTS_RIGHT ? (NUM_DIGITS - 1 - d) : d;
  return p * LEDS_PER_DIGIT + (p >= COLON_AFTER_DIGIT ? COLON_LEDS : 0);
}

void drawMask(uint8_t d, uint8_t mask, const CRGB& color) {
  uint16_t base = digitStart(d);
  for (uint8_t s = 0; s < 7; s++) {
    if (mask & (1 << s)) {
      uint16_t start = base + segPos[s] * LEDS_PER_SEGMENT;
      for (uint8_t i = 0; i < LEDS_PER_SEGMENT; i++) leds[start + i] = color;
    }
  }
}

// LEDs of digit d showing ch, in writing order (no drawing)
void digitPathList(uint8_t d, uint8_t ch, uint16_t* out, uint16_t& n) {
  n = 0;
  if (ch == CHAR_BLANK || ch > CHAR_DASH) return;
  uint16_t base = digitStart(d);
  for (uint8_t k = 0; k < STROKE_COUNT[ch]; k++) {
    const Stroke& st = STROKES[ch][k];
    uint16_t start = base + segPos[st.seg] * LEDS_PER_SEGMENT;
    bool forward = (st.from == segEntry[st.seg]);
    for (uint8_t i = 0; i < LEDS_PER_SEGMENT; i++)
      out[n++] = start + (forward ? i : LEDS_PER_SEGMENT - 1 - i);
  }
}

void drawDigitPath(uint8_t d, uint8_t ch, const CRGB& color) {
  uint16_t list[LEDS_PER_DIGIT], n;
  digitPathList(d, ch, list, n);
  for (uint16_t k = 0; k < n; k++) {
    leds[list[k]] = color;
    pathDigit[pathLen] = d;
    pathLeds[pathLen++] = list[k];
  }
}

void drawColonPath(bool on, const CRGB& color) {
  uint16_t start = COLON_AFTER_DIGIT * LEDS_PER_DIGIT;
  for (uint8_t i = 0; i < COLON_LEDS; i++) {
    leds[start + i] = on ? color : CRGB::Black;
    pathDigit[pathLen] = 4;
    pathLeds[pathLen++] = start + i;
  }
}

uint8_t charMask(char c) {
  if (c >= '0' && c <= '9') return DIGIT_MASK[c - '0'];
  if (c == '.' || c == '-') return MASK_DASH;
  return MASK_BLANK;
}

CRGB secondColor() {
  if (!color2Auto) return CRGB(color2);
  CRGB base = mainColor;
  uint8_t mn = min(base.r, min(base.g, base.b));
  if (mn > 150) {
    CHSV h = rgb2hsv_approximate(base);
    return CHSV(h.h, 255, 255);
  }
  if (shadeAmount >= 0) return blend(base, CRGB(255, 255, 255), shadeAmount);
  CRGB c = base;
  c.nscale8_video(255 + shadeAmount);
  return c;
}

// Base color for a path LED: its digit's color (or the colon's), or the main color
CRGB baseFor(uint8_t d) {
  if (!perDigit) return mainColor;
  if (d >= 4) return CRGB(colonColor);
  return CRGB(digitColor[d]);
}

// ---- helpers for the Dynamic mode (same math as the Light Deck app) ----
static inline float fracf(float x) { return x - floorf(x); }
CRGB scaled(CRGB c, float lv) { if (lv < 0) lv = 0; if (lv > 1) lv = 1; c.nscale8_video((uint8_t)(lv * 255)); return c; }
CRGB palAt(const uint32_t* pal, uint8_t n, float x) {
  if (n == 0) return CRGB::White;
  float y = fracf(x) * n;
  uint8_t i = (uint8_t)y % n;
  float f = y - floorf(y);
  return blend(CRGB(pal[i]), CRGB(pal[(i + 1) % n]), (uint8_t)(f * 255));
}
CRGB dynLoopColor(float t) {
  float x = t * 0.22f * (dynSpeed / 50.0f);
  uint8_t i = (uint32_t)x % dynN;
  float f = fracf(x);
  CRGB a(dynPal[i]), b(dynPal[(i + 1) % dynN]);
  if (dynLoop == 0) return f > 0.85f ? blend(a, b, (uint8_t)((f - 0.85f) / 0.15f * 255)) : a;   // jump, with a quick fade
  if (dynLoop == 2) return scaled(a, 0.12f + 0.88f * sinf(PI * f));  // pulse
  return blend(a, b, (uint8_t)(f * 255));                       // gradual
}
CRGB dynGradColor(float p, float t) {
  float sp = dynSpeed / 50.0f;
  switch (dynGrad) {
    case 1: return palAt(dynPal, dynN, p * 0.999f - t * 0.12f * sp);                      // flow
    case 2: {                                                                             // shooting star
      float head = fracf(t * 0.32f * sp), d = fracf(head - p);
      CRGB c0(dynPal[0]), c1(dynPal[dynN > 1 ? 1 : 0]);
      if (d < 0.3f) return scaled(blend(c0, c1, (uint8_t)(d / 0.3f * 255)), 1 - d * 2.2f);
      return scaled(c1, 0.18f);
    }
    case 3: {                                                                             // sparkle
      CRGB base = palAt(dynPal, dynN, p);
      float tt = t * 2.5f * sp, tick = floorf(tt), ph = tt - tick;      // slow twinkles that fade in and out
      float s = fracf(sinf((floorf(p * 40) * 7.1f + tick * 0.37f) * 12.9898f) * 43758.5453f);
      if (s > 0.84f) { float w = sinf(PI * ph); return scaled(blend(base, CRGB::White, (uint8_t)(115 * w)), 0.45f + 0.55f * w); }
      return scaled(base, 0.45f);
    }
    case 4: return CHSV((uint8_t)(fmodf(p * 360 + t * 60 * sp, 360) * 255 / 360), 255, 255); // rainbow
    default: return dynLoopColor(t);                                                       // no gradient
  }
}

// Color for path LED i at time 'now' in the current mode
CRGB effectColor(uint16_t i, uint16_t total, uint32_t now, const CRGB& base, const CRGB& second) {
  uint32_t t = (uint64_t)now * effectSpeed / 64;
  switch (displayMode) {
    case MODE_SNAKE: {
      const uint16_t len = 30;
      uint16_t head = (t / 15) % total;
      uint16_t dist = (head + total - i) % total;
      CRGB c = base;
      c.nscale8_video(dist < len ? 255 - dist * 200 / len : 45);
      return c;
    }
    case MODE_SNAKE2: {
      const uint16_t len = 30;
      uint16_t head = (t / 15) % total;
      uint16_t dist = (head + total - i) % total;
      if (dist >= len) return second;
      return blend(second, base, 255 - dist * 255 / len);
    }
    case MODE_BREATHE: {
      CRGB c = base;
      c.nscale8_video(70 + scale8(sin8((uint8_t)(t / 12)), 185));
      return c;
    }
    case MODE_BREATHE2: {
      uint32_t p = t / 12;
      uint32_t pulse = (p + 64) >> 8;
      CRGB c = (pulse & 1) ? second : base;
      c.nscale8_video(15 + scale8(sin8((uint8_t)p), 240));
      return c;
    }
    case MODE_RAINBOW:                 // rainbow along the writing path
      return CHSV((uint8_t)((uint32_t)i * 255 / total + t / 42), 255, 255);
    case MODE_FIRE: {                  // a calm, slowly shifting warm glow (no harsh flicker)
      uint8_t z = inoise8((uint16_t)(i * 40), (uint16_t)((uint64_t)now * effectSpeed / 1536));
      CRGB c = CHSV(5 + scale8(z, 16), 255, 255);
      c.nscale8_video(165 + scale8(z, 90));
      return c;
    }
    case MODE_MUSIC: {                 // brightness follows the music's loudness; each beat fades to the next color
      uint8_t n = musicN ? musicN : 1;
      uint32_t off = (uint32_t)i * n / total;
      CRGB a(musicPal[(beatIdx + n - 1 + off) % n]), b(musicPal[(beatIdx + off) % n]);
      float q = fminf(1.f, (float)(now - beatStepMs) / 450.f);
      return scaled(blend(a, b, (uint8_t)(q * 255)), 0.12f + 0.88f * musicSm);
    }
    case MODE_DYNAMIC:
      return dynGradColor(total > 1 ? (float)i / (total - 1) : 0.5f, now / 1000.0f);
    default:
      return base;
  }
}

void applyEffect() {
  uint32_t now = millis();
  CRGB second = secondColor();
  if (pathLen == 0) return;
  if (displayMode == MODE_MUSIC) {               // smooth the music level once per frame (rises quickly, settles slowly)
    float tgt = beatLvl / 100.0f * expf(-(float)(now - beatAtMs) / 1500.0f);
    musicSm += (tgt - musicSm) * (tgt > musicSm ? 0.25f : 0.06f);
  }
  for (uint16_t k = 0; k < pathLen; k++) {
    uint16_t i = pathLeds[k];
    if (leds[i]) leds[i] = effectColor(k, pathLen, now, baseFor(pathDigit[k]), second);
  }
}

// Minute-change animation for the digits that changed (p = 0..1)
void applyTransition(const uint8_t* newCh, const uint8_t* oldCh, float p) {
  for (uint8_t d = 0; d < NUM_DIGITS; d++) {
    if (newCh[d] == oldCh[d]) continue;
    CRGB base = baseFor(d);
    uint16_t oldList[LEDS_PER_DIGIT], oldN;
    digitPathList(d, oldCh[d], oldList, oldN);
    uint16_t s = digPathStart[d], n = digPathLen[d];
    if (transStyle == 1) {                       // wipe: erase the old digit, then write the new one
      if (p < 0.5f) {
        for (uint16_t k = 0; k < n; k++) leds[pathLeds[s + k]] = CRGB::Black;
        uint16_t show = (uint16_t)roundf((1 - 2 * p) * oldN);
        for (uint16_t k = 0; k < show; k++) leds[oldList[k]] = base;
      } else {
        uint16_t show = (uint16_t)roundf((2 * p - 1) * n);
        for (uint16_t k = show; k < n; k++) leds[pathLeds[s + k]] = CRGB::Black;
      }
    } else {                                     // melt: crossfade
      uint8_t a = (uint8_t)(p * 255);
      for (uint16_t k = 0; k < n; k++) leds[pathLeds[s + k]].nscale8_video(a);
      CRGB o = base; o.nscale8_video(255 - a);
      for (uint16_t k = 0; k < oldN; k++) leds[oldList[k]] += o;
    }
  }
}

const char* macAddress() {
  static char buf[18] = "";
  if (!buf[0]) {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }
  return buf;
}

const char* macPlain() {              // lowercase, no colons (WiZ "phoneMac")
  static char buf[13] = "";
  if (!buf[0]) {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(buf, sizeof(buf), "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  }
  return buf;
}

void showStatus(uint8_t m0, uint8_t m1, uint8_t m2, uint8_t m3) {
  FastLED.clear();
  FastLED.setBrightness(60);
  drawMask(0, m0, CRGB::Blue);
  drawMask(1, m1, CRGB::Blue);
  drawMask(2, m2, CRGB::Blue);
  drawMask(3, m3, CRGB::Blue);
  FastLED.show();
}

void startIpScroll() {
  snprintf(scrollText, sizeof(scrollText), "    %s    ", WiFi.localIP().toString().c_str());
  scrollStart = millis();
  scrolling = true;
  Serial.printf("Control page: http://%s\n", WiFi.localIP().toString().c_str());
}

bool drawIpScroll() {
  const uint32_t STEP_MS = 350;
  size_t len = strlen(scrollText);
  uint32_t step = (millis() - scrollStart) / STEP_MS;
  if (step + NUM_DIGITS > len) return false;
  for (uint8_t d = 0; d < NUM_DIGITS; d++)
    drawMask(d, charMask(scrollText[step + d]), CRGB::Blue);
  return true;
}

void runWiringTest() {
  static uint8_t block = 0;
  FastLED.clear();
  uint16_t start = block * LEDS_PER_SEGMENT;
  for (uint8_t i = 0; i < LEDS_PER_SEGMENT; i++) leds[start + i] = CRGB::White;
  FastLED.show();
  Serial.printf("Block %u lit -> whichever segment (a-g) this is goes in SEGMENT_ORDER[%u]\n", block, block);
  block = (block + 1) % 7;
  delay(2000);
}

// ---------- Google Home (Sinric Pro) ----------

bool onClockPower(const String&, bool& state) {
  lightOn = state; saveSettings();
  Serial.printf("Google Home -> clock %s\n", state ? "ON" : "OFF");
  return true;
}
bool onClockBrightness(const String&, int& b) {
  brightnessPct = constrain(b, 0, 100); saveSettings();
  Serial.printf("Google Home -> brightness %d%%\n", brightnessPct);
  return true;
}
bool onClockAdjustBrightness(const String&, int& delta) {
  brightnessPct = constrain((int)brightnessPct + delta, 1, 100);
  delta = brightnessPct;
  saveSettings();
  return true;
}
bool onClockColor(const String&, byte& r, byte& g, byte& b) {
  setMainColor(CRGB(r, g, b)); saveSettings();
  Serial.printf("Google Home -> color %u,%u,%u\n", r, g, b);
  return true;
}
CRGB kelvinToColor(int kelvin) {
  if      (kelvin <= 2400) return CRGB(255, 140,  40);
  else if (kelvin <= 3000) return CRGB(255, 170,  90);
  else if (kelvin <= 4200) return CRGB(255, 210, 160);
  else if (kelvin <= 5500) return CRGB(255, 235, 220);
  return CRGB(235, 240, 255);
}
bool onClockColorTemp(const String&, int& kelvin) {
  mainColor = kelvinToColor(kelvin); perDigit = false;
  saveSettings();
  return true;
}

void turnClockOnIfOff() {
  if (!lightOn) { lightOn = true; reportLight = true; }
}

bool onModePower(const String&, bool& state) {
  setMode(state ? lastEffect : MODE_SOLID);
  reportMode = true;
  if (state) turnClockOnIfOff();
  saveSettings();
  Serial.printf("Google Home -> mode %u\n", displayMode);
  return true;
}
bool onModeBrightness(const String&, int& pct) {
  setMode(pctToMode(pct));
  reportMode = true;
  if (displayMode != MODE_SOLID) turnClockOnIfOff();
  saveSettings();
  Serial.printf("Google Home -> mode %u (%d%%)\n", displayMode, pct);
  return true;
}
bool onModeAdjustBrightness(const String&, int& delta) {
  int m = (int)displayMode + (delta > 0 ? 1 : -1);
  if (m < 0) m = 0;
  if (m >= MODE_COUNT) m = MODE_COUNT - 1;
  setMode(m);
  reportMode = true;
  delta = modeToPct(displayMode);
  saveSettings();
  return true;
}
bool onModeColor(const String&, byte& r, byte& g, byte& b) {
  if (min(r, min(g, b)) > 200) {
    color2Auto = true;
  } else {
    CRGB c = normalizeColor(CRGB(r, g, b));
    color2 = rgbOf(c);
    color2Auto = false;
  }
  saveSettings();
  Serial.printf("Google Home -> second color %s\n", color2Auto ? "Match" : "custom");
  return true;
}
bool onModeColorTemp(const String&, int&) {
  color2Auto = true;
  saveSettings();
  return true;
}

bool onSnake2Power(const String&, bool& state) {
  if (state) { setMode(MODE_SNAKE2); turnClockOnIfOff(); }
  else if (displayMode == MODE_SNAKE2) setMode(MODE_SOLID);
  reportMode = true;
  saveSettings();
  Serial.printf("Google Home -> two-color snake %s\n", state ? "ON" : "OFF");
  return true;
}

void startSinric() {
  if (!sinricEnabled()) {
    Serial.println("Sinric Pro not set up: Google Home off, phone page still works.");
    return;
  }
  SinricProLight& clock = SinricPro[skClockId.c_str()];
  clock.onPowerState(onClockPower);
  clock.onBrightness(onClockBrightness);
  clock.onAdjustBrightness(onClockAdjustBrightness);
  clock.onColor(onClockColor);
  clock.onColorTemperature(onClockColorTemp);

  if (skModeId.length() > 0) {
    SinricProLight& mode = SinricPro[skModeId.c_str()];
    mode.onPowerState(onModePower);
    mode.onBrightness(onModeBrightness);
    mode.onAdjustBrightness(onModeAdjustBrightness);
    mode.onColor(onModeColor);
    mode.onColorTemperature(onModeColorTemp);
  }
  if (skSnakeId.length() > 0) {
    SinricProSwitch& snake2 = SinricPro[skSnakeId.c_str()];
    snake2.onPowerState(onSnake2Power);
  }
  SinricPro.onConnected([]() {
    sinricOnline = true; sinricOnlineSince = millis();
    Serial.println("Connected to Sinric Pro (Google Home ready)");
  });
  SinricPro.onDisconnected([]() {
    sinricOnline = false; sinricOfflineSince = millis();
    Serial.println("Disconnected from Sinric Pro");
  });
  sinricOfflineSince = millis();
  SinricPro.begin(skAppKey.c_str(), skAppSecret.c_str());
}

void reportChanges() {
  if (!sinricEnabled()) { reportLight = reportMode = false; return; }
  if (!(reportLight || reportMode)) return;
  if (!sinricOnline) return;
  if (millis() - lastLocalChange < 1000) return;
  lastLocalChange = millis();

  if (reportLight) {
    SinricProLight& clock = SinricPro[skClockId.c_str()];
    bool ok = clock.sendPowerStateEvent(lightOn);
    ok = clock.sendBrightnessEvent(brightnessPct) && ok;
    ok = clock.sendColorEvent(mainColor.r, mainColor.g, mainColor.b) && ok;
    if (ok) reportLight = false;
  }
  if (reportMode) {
    bool ok = true;
    if (skModeId.length() > 0) {
      SinricProLight& mode = SinricPro[skModeId.c_str()];
      ok = mode.sendPowerStateEvent(displayMode != MODE_SOLID) && ok;
      if (displayMode != MODE_SOLID) ok = mode.sendBrightnessEvent(modeToPct(displayMode)) && ok;
      if (color2Auto) ok = mode.sendColorEvent(255, 255, 255) && ok;
      else ok = mode.sendColorEvent((color2 >> 16) & 0xFF, (color2 >> 8) & 0xFF, color2 & 0xFF) && ok;
    }
    if (skSnakeId.length() > 0) {
      SinricProSwitch& snake2 = SinricPro[skSnakeId.c_str()];
      ok = snake2.sendPowerStateEvent(displayMode == MODE_SNAKE2) && ok;
    }
    if (ok) reportMode = false;
  }
}

// ---------- settings by name (phone page /set, and "clk" from the hub) ----------

uint32_t hexv(const String& v) { return strtoul(v.c_str(), nullptr, 16) & 0xFFFFFF; }

// "ff0000,00ff00,..." -> palette (1-6 colors)
uint8_t parsePalette(const String& v, uint32_t* pal) {
  uint8_t n = 0; int from = 0;
  while (n < 6 && from < (int)v.length()) {
    int comma = v.indexOf(',', from);
    String part = comma < 0 ? v.substring(from) : v.substring(from, comma);
    part.trim();
    if (part.length()) pal[n++] = hexv(part);
    if (comma < 0) break;
    from = comma + 1;
  }
  return n;
}

void applySetting(const String& k, const String& v) {
  int iv = v.toInt();
  // the original settings
  if (k == "on")          { lightOn = iv != 0; reportLight = true; }
  else if (k == "color")  { mainColor = normalizeColor(CRGB(hexv(v))); perDigit = false; reportLight = true; }
  else if (k == "bri")    { brightnessPct = constrain(iv, 1, 100); reportLight = true; }
  else if (k == "mode")   { if (iv >= 0 && iv < MODE_COUNT) { setMode(iv); reportMode = true; } }
  else if (k == "speed")  { effectSpeed = constrain(iv, 1, 255); }
  else if (k == "c2")     { color2 = hexv(v); color2Auto = false; reportMode = true; }
  else if (k == "c2auto") { color2Auto = iv != 0; reportMode = true; }
  else if (k == "shade")  { shadeAmount = constrain(iv, -200, 230); }
  // digit colors and display
  else if (k == "pd")     { perDigit = iv != 0; }
  else if (k.length() == 3 && k.startsWith("dc") && k[2] >= '0' && k[2] <= '3') { digitColor[k[2] - '0'] = hexv(v); perDigit = true; }
  else if (k == "colon")  { colonColor = hexv(v); perDigit = true; }
  else if (k == "h24")    { use24h = iv != 0; }
  else if (k == "lead")   { leadZero = iv != 0; }
  else if (k == "blink")  { blinkColon = iv != 0; }
  else if (k == "ndon")   { nightDimOn = iv != 0; }
  else if (k == "ndf")    { nightFrom = constrain(iv, 0, 1439); }
  else if (k == "ndt")    { nightTo = constrain(iv, 0, 1439); }
  else if (k == "ndl")    { nightLevel = constrain(iv, 1, 100); }
  else if (k == "trans")  { transStyle = constrain(iv, 0, 2); }
  else if (k == "afx")    { alarmFx = iv != 0; }
  else if (k == "offred") { offDimRed = iv != 0; }
  else if (k == "timer")  { timerEndMs = iv > 0 ? millis() + (uint32_t)constrain(iv, 1, 5999) * 1000 : 0; if (timerEndMs == 0 && iv > 0) timerEndMs = 1; }
  else if (k == "flash")  { flashUntil = millis() + 4000; }
  // dynamic mode and music sync palettes
  else if (k == "dpal")   { uint8_t n = parsePalette(v, dynPal); if (n) dynN = n; }
  else if (k == "dgrad")  { dynGrad = constrain(iv, 0, 4); }
  else if (k == "dloop")  { dynLoop = constrain(iv, 0, 2); }
  else if (k == "dspeed") { dynSpeed = constrain(iv, 5, 150); }
  else if (k == "mpal")   { uint8_t n = parsePalette(v, musicPal); if (n) musicN = n; }
  // WiZ lamps and remote
  else if (k.length() == 2 && k[0] == 'l' && k[1] >= '0' && k[1] < '0' + MAX_LAMPS) {     // lamp IP
    uint8_t i = k[1] - '0';
    IPAddress a; String ip = v; ip.trim();
    if (ip.length() == 0 || a.fromString(ip)) {
      if (ip != lampIp[i]) { lampIp[i] = ip; lampMac[i] = ""; resetLampState(i); }
      if (!lampName[i].length()) lampName[i] = cleanName("", i);
    }
  }
  else if (k.length() == 3 && k[0] == 'l' && k[1] == 'n' && k[2] >= '0' && k[2] < '0' + MAX_LAMPS) {  // lamp name
    lampName[k[2] - '0'] = cleanName(v, k[2] - '0');
  }
  else if (k == "setup")   { switchSetup(constrain(iv, 0, NUM_SETUPS - 1)); }
  else if (k == "rmlamp")  { if (iv >= 0 && iv < MAX_LAMPS) removeLamp(iv); }
  else if (k == "newlamp") { addLamp("", ""); }
  else if (k == "addlamp") {                     // add a lamp from the search results (v = its IP)
    for (uint8_t f = 0; f < foundN; f++) if (found[f].ip == v) { addLamp(found[f].ip, found[f].mac); break; }
  }
  else if (k == "scan")    { startLampScan(false); }
  else if (k == "blink")   { startBlink(v); }
  else if (k == "aupd")    { autoUpdate = iv != 0; }
  else if (k == "updcheck") { updCheckNow = true; updStatus = "Checking..."; }
  else if (k == "follow") { followLamp = constrain(iv, -1, MAX_LAMPS - 1); if (followLamp >= 0 && !lampUsed(followLamp)) followLamp = -1; }
  else if (k == "savelook")  { if (iv >= 0 && iv < 5) btnLooks[iv] = captureLook(); }
  else if (k == "clearlook") { if (iv >= 0 && iv < 5) { btnLooks[iv].valid = 0; triggers[iv].valid = 0; triggers[iv].mask = 0; } }
  else if (k == "learn") {                     // save the current look to button iv, then learn its lamp states
    if (iv >= 0 && iv < 5) {
      if (!btnLooks[iv].valid) btnLooks[iv] = captureLook();   // a starting look; change it anytime on the page
      learnSlot = iv; learnUntil = millis() + LEARN_WAIT_MS; learnCloseAt = 0; learnMask = 0; learnResult = 0;
      Serial.printf("Learning remote button %d: press it now\n", iv < 4 ? iv + 1 : 0);
    } else learnSlot = -1;
  }
  else if (k == "offwith") { offAct = onAct = iv ? 1 : 0; }
  else if (k == "offact")  { offAct = constrain(iv, 0, 2); }
  else if (k == "onact")   { onAct = constrain(iv, 0, 1); }
  else if (k == "fdim")    { followDim = iv != 0; }
  else if (k == "cleartrig") { if (iv >= 0 && iv < 5) { triggers[iv].valid = 0; triggers[iv].mask = 0; } }
  // edit what a button does, separately from its learned trigger: lk<0-4>_<field>
  else if (k.length() > 4 && k[0] == 'l' && k[1] == 'k' && k[2] >= '0' && k[2] <= '4' && k[3] == '_') {
    Look& L = btnLooks[k[2] - '0'];
    String f = k.substring(4);
    if (!L.valid) L = captureLook();
    if (f == "mode")       { if (iv < 0) L.on = 0; else { L.on = 1; L.mode = constrain(iv, 0, MODE_COUNT - 1); } }
    else if (f == "color") { L.color = rgbOf(normalizeColor(CRGB(hexv(v)))); L.perDigit = 0; }
    else if (f == "bri")   { L.bri = constrain(iv, 1, 100); }
    else if (f == "speed") { L.speed = constrain(iv, 1, 255); }
    else if (f == "cur")   { L = captureLook(); }
    else if (f == "apply") { applyLook(L); }
    L.valid = 1;
  }
  else if (k == "scenelook") {                 // save the current look for WiZ scene id iv
    if (iv > 0 && iv < 256) {
      int slot = -1;
      for (uint8_t i = 0; i < MAX_SCENE_LOOKS; i++) if (sceneLooks[i].look.valid && sceneLooks[i].sceneId == iv) slot = i;
      for (uint8_t i = 0; slot < 0 && i < MAX_SCENE_LOOKS; i++) if (!sceneLooks[i].look.valid) slot = i;
      if (slot >= 0) { sceneLooks[slot].sceneId = iv; sceneLooks[slot].look = captureLook(); }
    }
  }
  else if (k == "rmscene") {
    for (uint8_t i = 0; i < MAX_SCENE_LOOKS; i++) if (sceneLooks[i].sceneId == iv) sceneLooks[i].look.valid = 0;
  }
  else if (k == "lockremote") {
    if (iv) { for (uint8_t i = 0; i < 6; i++) remoteMac[i] = lastRemoteMac[i]; remoteLocked = true; }
    else remoteLocked = false;
  }
}

// "a=1&b=2" -> applySetting for each pair
void applySettingString(const String& s) {
  int from = 0;
  while (from < (int)s.length()) {
    int amp = s.indexOf('&', from);
    String pair = amp < 0 ? s.substring(from) : s.substring(from, amp);
    int eq = pair.indexOf('=');
    if (eq > 0) applySetting(pair.substring(0, eq), pair.substring(eq + 1));
    if (amp < 0) break;
    from = amp + 1;
  }
}

// ---------- light panel / hub (WiZ-style UDP on 38899) ----------
//   {"method":"getPilot","params":{}}                       -> we reply with our state
//   {"method":"setPilot","params":{"state":true,"dimming":60,"r":255,"g":0,"b":0}}
//   {"method":"setPilot","params":{"temp":2700}}            -> warm white
//   {"method":"setPilot","params":{"clk":"mode=8&dpal=ff0000,0000ff&dgrad=1"}}  -> any page setting
//   {"method":"beat","params":{"lvl":80}}                   -> music sync beat

bool panelInt(const String& s, const char* key, int& out) {
  String k = String("\"") + key + "\":";
  int i = s.indexOf(k);
  if (i < 0) return false;
  i += k.length();
  while (i < (int)s.length() && s[i] == ' ') i++;
  if (i >= (int)s.length() || !(isDigit(s[i]) || s[i] == '-')) return false;
  out = s.substring(i).toInt();
  return true;
}

bool panelStr(const String& s, const char* key, String& out) {
  String k = String("\"") + key + "\":\"";
  int i = s.indexOf(k);
  if (i < 0) return false;
  i += k.length();
  int j = s.indexOf('"', i);
  if (j < 0) return false;
  out = s.substring(i, j);
  return true;
}

void panelReply(const char* json) {
  panelUdp.beginPacket(panelUdp.remoteIP(), panelUdp.remotePort());
  panelUdp.print(json);
  panelUdp.endPacket();
}

void panelSendState() {
  char buf[220];
  snprintf(buf, sizeof(buf),
           "{\"method\":\"getPilot\",\"env\":\"pro\",\"result\":{\"mac\":\"%s\",\"state\":%s,"
           "\"dimming\":%u,\"r\":%u,\"g\":%u,\"b\":%u,\"mode\":%u,\"clock\":2}}",
           macAddress(), lightOn ? "true" : "false", brightnessPct < 10 ? 10 : brightnessPct,
           mainColor.r, mainColor.g, mainColor.b, displayMode);
  panelReply(buf);
}

void panelSetPilot(const String& s) {
  int v, r, g, b;
  bool hasState = s.indexOf("\"state\":") >= 0;
  bool turnOn   = s.indexOf("\"state\":true") >= 0;

  if (hasState && !turnOn) {
    lightOn = false;
  } else {
    if (hasState) lightOn = true;
    if (panelInt(s, "r", r) && panelInt(s, "g", g) && panelInt(s, "b", b)) {
      setMainColor(CRGB(constrain(r, 0, 255), constrain(g, 0, 255), constrain(b, 0, 255)));
      lightOn = true;
    } else if (panelInt(s, "temp", v) && v > 0) {
      mainColor = kelvinToColor(v); perDigit = false;
      lightOn = true;
    }
    if (panelInt(s, "dimming", v)) {
      brightnessPct = constrain(v, 1, 100);
      lightOn = true;
    }
  }
  String clk;
  if (panelStr(s, "clk", clk)) applySettingString(clk);
  reportLight = true;
  lastLocalChange = millis();
  markSave();
  panelReply("{\"method\":\"setPilot\",\"env\":\"pro\",\"result\":{\"success\":true}}");
  Serial.printf("Panel -> %s, %u%%, color %02x%02x%02x\n", lightOn ? "on" : "off",
                brightnessPct, mainColor.r, mainColor.g, mainColor.b);
}

// ---------- link with the Light Deck hub (IP changes) ----------
// The clock tells the hub its IP every minute over Wi-Fi, and the hub does the same, so each can follow
// the other when an IP changes. If both changed at once, the clock leaves its IP (encrypted) on the relay,
// where the hub picks it up. The relay connection is short: only when the IP changed, when the hub has
// been silent for 10 minutes (at most every 6 h), or after pairing. Pair at http://<clock IP>/link.
const char RELAY_ROOT_CA[] = R"PEM(-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBhMQswCQYDVQQG
EwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3d3cuZGlnaWNlcnQuY29tMSAw
HgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBHMjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUx
MjAwMDBaMGExCzAJBgNVBAYTAlVTMRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3
dy5kaWdpY2VydC5jb20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkq
hkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI2/Ou8jqJ
kTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx1x7e/dfgy5SDN67sH0NO
3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQq2EGnI/yuum06ZIya7XzV+hdG82MHauV
BJVJ8zUtluNJbd134/tJS7SsVQepj5WztCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyM
UNGPHgm+F6HmIcr9g+UQvIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQAB
o0IwQDAPBgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV5uNu
5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY1Yl9PMWLSn/pvtsr
F9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4NeF22d+mQrvHRAiGfzZ0JFrabA0U
WTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NGFdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBH
QRFXGU7Aj64GxJUTFy8bJZ918rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/
iyK5S9kJRaTepLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)PEM";

bool hexToKey(const String& h, uint8_t* key) {
  if (h.length() != 64) return false;
  for (int i = 0; i < 32; i++) key[i] = (uint8_t)strtoul(h.substring(i * 2, i * 2 + 2).c_str(), nullptr, 16);
  return true;
}
String linkSeal(const uint8_t* key, const String& plain) {
  size_t n = plain.length(), olen = 0;
  if (n > 160) return "";
  uint8_t raw[12 + 160 + 16]; unsigned char out[280];
  esp_fill_random(raw, 12);
  mbedtls_gcm_context g; mbedtls_gcm_init(&g);
  mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
  int rc = mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, n, raw, 12, nullptr, 0,
                                     (const unsigned char*)plain.c_str(), raw + 12, 16, raw + 12 + n);
  mbedtls_gcm_free(&g);
  if (rc != 0 || mbedtls_base64_encode(out, sizeof(out), &olen, raw, 12 + n + 16) != 0) return "";
  return String((const char*)out);
}
bool linkOpen(const uint8_t* key, const String& b64, String& plain) {
  uint8_t raw[12 + 160 + 16]; char out[161]; size_t len = 0;
  if (mbedtls_base64_decode(raw, sizeof(raw), &len, (const unsigned char*)b64.c_str(), b64.length()) != 0 || len < 29) return false;
  size_t n = len - 28;
  mbedtls_gcm_context g; mbedtls_gcm_init(&g);
  mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
  int rc = mbedtls_gcm_auth_decrypt(&g, n, raw, 12, nullptr, 0, raw + 12 + n, 16, raw + 12, (unsigned char*)out);
  mbedtls_gcm_free(&g);
  if (rc != 0) return false;                  // wrong key or tampered
  out[n] = 0; plain = out;
  return true;
}
// "role|mac|ip|time" -> its parts
bool linkParse(const String& p, String& role, String& mac, String& ip, uint32_t& t) {
  int a = p.indexOf('|'), b = p.indexOf('|', a + 1), c = p.indexOf('|', b + 1);
  if (a < 0 || b < 0 || c < 0) return false;
  role = p.substring(0, a); mac = p.substring(a + 1, b); ip = p.substring(b + 1, c);
  t = strtoul(p.substring(c + 1).c_str(), nullptr, 10);
  IPAddress x; return x.fromString(ip) && t > 1700000000UL;
}

const uint16_t HUB_UDP_PORT = 38897;
const uint32_t LINK_MIN_HEAP = 95000, LINK_MIN_BLOCK = 45000;   // don't start TLS with less memory than this
uint8_t  linkKey[32]; bool linkOk = false;
String   linkHost, linkUser, linkPass, linkHubId, linkHubIp, linkPubIp;
uint16_t linkPort = 8883;
uint32_t linkHubHeardMs = 0, linkHubT = 0, linkHeapLow = 0;
String   linkStatus = "not paired";
esp_mqtt_client_handle_t linkMq = nullptr;
volatile bool linkUp = false, linkSent = false;
String   linkTopic, linkMsg, linkUri, linkCid, linkSendingIp;   // kept while the client uses them
uint32_t linkMqStart = 0, linkNextTry = 0, linkWait = 60000, linkLastPub = 0;

void loadLink() {
  linkHost = prefs.getString("lkhost", ""); linkPort = prefs.getUShort("lkport", 8883);
  linkUser = prefs.getString("lkuser", ""); linkPass = prefs.getString("lkpass", "");
  linkHubId = prefs.getString("lkhub", ""); linkHubIp = prefs.getString("lkhubip", ""); linkPubIp = prefs.getString("lkpub", "");
  linkOk = linkHost.length() && linkHubId.length() && hexToKey(prefs.getString("lkkey", ""), linkKey);
  linkStatus = linkOk ? "paired, not checked in since restart" : "not paired";
  linkNextTry = millis() + 60000;                       // let Google Home connect first
}
String linkMessage() {
  return linkSeal(linkKey, String("clock|") + macPlain() + "|" + WiFi.localIP().toString() + "|" + String((uint32_t)time(nullptr)));
}
void linkHello(const String& s) {                       // the hub telling us its IP
  String x, plain, role, mac, ip; uint32_t t, now = (uint32_t)time(nullptr);
  if (!linkOk || !panelStr(s, "x", x) || !linkOpen(linkKey, x, plain) || !linkParse(plain, role, mac, ip, t)) return;
  if (role != "hub" || ip != panelUdp.remoteIP().toString()) return;
  if ((now > t ? now - t : t - now) > 600 || t < linkHubT) return;       // old message (replay)
  linkHubT = t; linkHubHeardMs = millis();
  if (ip != linkHubIp) { linkHubIp = ip; prefs.putString("lkhubip", ip); Serial.printf("Hub is now at %s\n", ip.c_str()); }
}
void linkMqEvent(void*, esp_event_base_t, int32_t id, void*) {
  if (id == MQTT_EVENT_CONNECTED) { linkUp = true; esp_mqtt_client_publish(linkMq, linkTopic.c_str(), linkMsg.c_str(), linkMsg.length(), 1, 1); }
  else if (id == MQTT_EVENT_PUBLISHED) linkSent = true;
}
void linkMqStop() { if (linkMq) { esp_mqtt_client_stop(linkMq); esp_mqtt_client_destroy(linkMq); linkMq = nullptr; } }
void linkRetryLater(const String& why) {
  linkStatus = why; linkNextTry = millis() + linkWait; linkWait = min((uint32_t)1800000, linkWait * 3);
}
void linkTick() {
  static uint32_t lastHello = 0; static String lastIp, lastHub;
  if (linkMq) {                                         // a check-in is running
    uint32_t h = ESP.getFreeHeap(); if (!linkHeapLow || h < linkHeapLow) linkHeapLow = h;
    if (linkSent) {
      linkMqStop(); linkPubIp = linkSendingIp; prefs.putString("lkpub", linkPubIp);
      linkLastPub = millis() ? millis() : 1; linkWait = 60000; linkStatus = "checked in through the relay";
    } else if (h < 40000) { linkMqStop(); linkRetryLater("stopped: memory got low"); }
    else if (millis() - linkMqStart > 25000) { bool up = linkUp; linkMqStop(); linkRetryLater(up ? "relay didn't confirm" : "relay didn't connect (address, login or internet)"); }
  }
  if (!linkOk || WiFi.status() != WL_CONNECTED || time(nullptr) < 1700000000) return;
  String ip = WiFi.localIP().toString();
  if (linkHubIp.length() && (!lastHello || ip != lastIp || linkHubIp != lastHub || millis() - lastHello > 60000)) {
    lastHello = millis(); lastIp = ip; lastHub = linkHubIp;
    IPAddress a; String m = linkMessage();
    if (m.length() && a.fromString(linkHubIp)) {
      panelUdp.beginPacket(a, HUB_UDP_PORT); panelUdp.print("{\"method\":\"ldHello\",\"params\":{\"x\":\"" + m + "\"}}"); panelUdp.endPacket();
    }
  }
  if (linkMq || (int32_t)(millis() - linkNextTry) < 0) return;
  bool silent = millis() - linkHubHeardMs > 600000 && (!linkLastPub || millis() - linkLastPub > 21600000UL);
  if (ip == linkPubIp && !silent) return;
  if (ESP.getFreeHeap() < LINK_MIN_HEAP || ESP.getMaxAllocHeap() < LINK_MIN_BLOCK) { linkRetryLater("waiting for more free memory"); return; }
  linkMsg = linkMessage(); if (!linkMsg.length()) return;
  linkSendingIp = ip; linkUp = linkSent = false; linkMqStart = millis();
  linkTopic = "ld/" + linkHubId + "/ip/clock"; linkUri = "mqtts://" + linkHost + ":" + String(linkPort);
  linkCid = String("ldclk-") + macPlain();
  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.uri = linkUri.c_str();
  cfg.broker.verification.certificate = RELAY_ROOT_CA;
  cfg.credentials.username = linkUser.c_str();
  cfg.credentials.authentication.password = linkPass.c_str();
  cfg.credentials.client_id = linkCid.c_str();
  cfg.buffer.size = 1024; cfg.buffer.out_size = 1024;
  cfg.network.disable_auto_reconnect = true;
  linkMq = esp_mqtt_client_init(&cfg);
  if (!linkMq) { linkRetryLater("relay client couldn't start"); return; }
  esp_mqtt_client_register_event(linkMq, (esp_mqtt_event_id_t)ESP_EVENT_ANY_ID, linkMqEvent, nullptr);
  esp_mqtt_client_start(linkMq);
  linkStatus = "checking in...";
}
String linkDiag() {
  String s = " | hub link: " + linkStatus;
  if (linkOk) s += ", hub " + (linkHubIp.length() ? linkHubIp : String("?")) +
                   (linkHubHeardMs ? " heard " + String((millis() - linkHubHeardMs) / 1000) + " s ago" : String(" not heard"));
  if (linkHeapLow) s += ", lowest memory during check-in " + String(linkHeapLow / 1024) + " KB";
  return s;
}

void handlePanel() {
  for (uint8_t guard = 0; guard < 6; guard++) {          // a few packets per pass (beats can be frequent)
    int n = panelUdp.parsePacket();
    if (n <= 0) break;
    char buf[640];
    int len = panelUdp.read(buf, sizeof(buf) - 1);
    buf[len > 0 ? len : 0] = 0;
    String s(buf);
    if (s.indexOf("\"ldHello\"") >= 0)       linkHello(s);
    else if (s.indexOf("\"result\"") >= 0) {         // a lamp REPLYING to something we sent (never a command for the clock)
      String from = panelUdp.remoteIP().toString();
      if (s.indexOf("\"getPilot\"") >= 0 && blinkIp.length() && blinkStep == 0 && from == blinkIp) { blinkSaved = s; blinkNextMs = millis(); }
      else if (s.indexOf("\"mac\"") >= 0) lampReply(s, from);
    }
    else if (s.indexOf("\"getPilot\"") >= 0) panelSendState();
    else if (s.indexOf("\"setPilot\"") >= 0) panelSetPilot(s);
    else if (s.indexOf("\"beat\"") >= 0) {               // music: a loudness update ("step":0) or a beat (next color)
      int lvl = 80, step = 1; panelInt(s, "lvl", lvl); panelInt(s, "step", step);
      beatLvl = constrain(lvl, 0, 100); beatAtMs = millis();
      if (step) { beatIdx = beatIdx + 1; beatStepMs = millis(); }
    }
    // anything else is ignored
  }
  if (panelSaveDue && millis() - panelLastChange > 1500) {
    panelSaveDue = false;
    saveSettings();
  }
}

// ---------- WiZ lamps: change updates (method 1) ----------

// Ask each lamp to push its changes to us (lamps forget after a while, so repeat)
void registerLamps() {
  if (lastRegisterMs && millis() - lastRegisterMs < 30000) return;
  lastRegisterMs = millis();
  if (WiFi.status() != WL_CONNECTED) return;
  char msg[200];
  snprintf(msg, sizeof(msg),
           "{\"method\":\"registration\",\"params\":{\"phoneMac\":\"%s\",\"register\":true,\"phoneIp\":\"%s\",\"id\":\"1\"}}",
           macPlain(), WiFi.localIP().toString().c_str());
  for (uint8_t i = 0; i < MAX_LAMPS; i++) {
    IPAddress a;
    if (lampIp[i].length() && a.fromString(lampIp[i])) {
      panelUdp.beginPacket(a, PANEL_PORT);
      panelUdp.print(msg);
      panelUdp.endPacket();
    }
  }
}

void handleLamps() {
  for (uint8_t guard = 0; guard < 4; guard++) {
    int n = lampUdp.parsePacket();
    if (n <= 0) break;
    char buf[512];
    int len = lampUdp.read(buf, sizeof(buf) - 1);
    buf[len > 0 ? len : 0] = 0;
    String s(buf);
    String from = lampUdp.remoteIP().toString();
    int idx = -1;
    for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampIp[i].length() && lampIp[i] == from) idx = i;
    if (idx < 0 || s.indexOf("syncPilot") < 0) continue;
    lampHeardMs[idx] = millis();

    int scene = 0, r = -1, g = -1, b = -1, temp = 0, dim = 0;
    panelInt(s, "sceneId", scene);
    panelInt(s, "r", r); panelInt(s, "g", g); panelInt(s, "b", b);
    panelInt(s, "temp", temp);
    panelInt(s, "dimming", dim);
    bool hasState = s.indexOf("\"state\":") >= 0;
    bool on = s.indexOf("\"state\":true") >= 0;
    // fingerprint of what the lamp is showing; only react to real changes (lamps also send heartbeats)
    uint32_t key = (uint32_t)scene * 7919u ^ (uint32_t)(r & 255) << 16 ^ (uint32_t)(g & 255) << 8 ^ (uint32_t)(b & 255)
                 ^ (uint32_t)temp * 31u ^ (uint32_t)dim * 2654435761u ^ (on ? 0x80000000u : 0);
    bool sceneChanged = scene != lampScene[idx];
    bool changed = key != lampKey[idx];
    bool firstReport = lampKey[idx] == 0;
    // brightness-only change (the remote's brighter/dimmer buttons): same scene/color, new dimming
    uint32_t base = key ^ (uint32_t)dim * 2654435761u;
    bool dimOnly = !firstReport && on && base == lampBase[idx] && dim > 0 && lampDim[idx] > 0 && dim != lampDim[idx];
    int dimDelta = dim - lampDim[idx];
    lampBase[idx] = base; lampDim[idx] = dim;
    lampScene[idx] = scene; lampKey[idx] = key;
    if (blinkQuietUntil && (int32_t)(millis() - blinkQuietUntil) < 0 && from == blinkLastIp) {
      if (hasState) lampOn[idx] = on ? 1 : 0;        // its state is already stored above, so no "change" later
      continue;
    }
    if (changed) {                                    // Remote monitor: what the lamp now reports
      int ps = s.indexOf("\"params\":");
      String pr = ps >= 0 ? s.substring(ps + 9) : s;
      pr.replace("\"mac\":\"" + lampMac[idx] + "\",", "");
      pr.trim();
      if (pr.length() && pr[pr.length() - 1] == '}') pr = pr.substring(0, pr.length() - 1);   // drop the outer message's closing brace
      if (pr.length() > 170) pr = pr.substring(0, 170) + "...";
      monAdd("Lamp " + lampName[idx] + " (" + from + "): " + pr);
    }
    if (!changed || firstReport) { if (hasState) lampOn[idx] = on ? 1 : 0; continue; }
    uint32_t now = millis();

    // on/off with the lamps
    if (hasState) {
      bool wasAllOff = true, allOff = true;
      for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampOn[i] == 1) wasAllOff = false;
      lampOn[idx] = on ? 1 : 0;
      for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampOn[i] == 1) allOff = false;
      if (learnSlot < 0) {
        if (allOff && !wasAllOff) {
          if (offAct == 1 && lightOn) { lightOn = false; reportLight = true; markSave(); Serial.println("All lamps off -> clock off"); }
          else if (offAct == 2 && btnLooks[4].valid) { applyLook(btnLooks[4]); Serial.println("All lamps off -> Night look"); }
        } else if (on && wasAllOff && onAct == 1 && !lightOn) {
          lightOn = true; reportLight = true; markSave(); Serial.println("Lamps on -> clock on");
        }
      }
    }

    // learning a remote button: record what each lamp changes to
    if (learnSlot >= 0) {
      if (on) {
        if (!learnCloseAt) learnCloseAt = now + LEARN_COLLECT_MS;
        learnMask |= 1 << idx;
        learnKeys[idx] = key;
      }
      continue;
    }

    // remote brighter/dimmer: move the clock's brightness by the same amount.
    // All lamps report the same press, so only the first report within 0.8 s counts.
    if (dimOnly) {
      if (followDim && lightOn && now - lastDimMs > 800) {
        brightnessPct = constrain((int)brightnessPct + dimDelta, 1, 100);
        reportLight = true; lastLocalChange = now; markSave();
        Serial.printf("Lamp brightness %+d -> clock %u%%\n", dimDelta, brightnessPct);
      }
      lastDimMs = now;
      continue;
    }

    // a learned button's lamp state -> that button's look
    if (on) {
      for (uint8_t n = 0; n < 5; n++) {
        if (!triggerHas(triggers[n], key)) continue;
        if (!(lastTrigSlot == n && now - lastTrigMs < 3000) && btnLooks[n].valid) {
          applyLook(btnLooks[n]);
          Serial.printf("Lamps match remote %s -> clock look\n", n < 4 ? String(n + 1).c_str() : "Night");
        }
        lastTrigSlot = n; lastTrigMs = now;
        break;
      }
    }
    if (now < remoteQuietUntil || (lastTrigSlot >= 0 && now - lastTrigMs < 3000)) continue;

    (void)sceneChanged;                               // (WiZ scene -> clock look was removed from the page)
    if (followLamp == idx) {
      if (hasState && !on) { if (lightOn) { lightOn = false; reportLight = true; markSave(); } }
      else if (scene == 0) {
        if (r >= 0 && g >= 0 && b >= 0 && (r || g || b)) setMainColor(CRGB(r, g, b));
        else if (temp > 0) { mainColor = kelvinToColor(temp); perDigit = false; }
        lightOn = true; reportLight = true; lastLocalChange = millis(); markSave();
      }
    }
  }
}

// Finish (or time out) learning a remote button
void learnTick() {
  if (learnSlot < 0) return;
  uint32_t now = millis();
  if (learnCloseAt && (int32_t)(now - learnCloseAt) >= 0) {
    Trigger& T = triggers[learnSlot];
    for (uint8_t i = 0; i < MAX_LAMPS; i++) if (learnMask & (1 << i)) addTriggerKey(T, learnKeys[i]);   // adds to what was learned before (other setup too)
    Serial.printf("Learned remote button %d (%s setup lamps added)\n", learnSlot < 4 ? learnSlot + 1 : 0, SETUP_NAME[activeSetup]);
    lastTrigSlot = learnSlot; lastTrigMs = now;     // don't re-trigger from the same press
    learnSlot = -1; learnResult = 1;
    markSave();
  } else if (!learnCloseAt && (int32_t)(now - learnUntil) >= 0) {
    Serial.println("Learning timed out: the lamps didn't change");
    learnSlot = -1; learnResult = 2;
  }
}

// ---------- WiZ remote over ESP-NOW (method 2, receive only) ----------
// Packet layout (from WLED's WiZmote support):
//   [0] program 0x91 (On) / 0x81 (others)   [1..4] sequence number, LSB first
//   [5] 0x32 (older remotes) or 0x20 (newer) [6] button   [7] 0x01   [8] battery %
//   newer remotes add 4 more bytes (a checksum) after the battery byte
// Buttons: 1 On, 2 Off, 3 Night, 8 dimmer, 9 brighter, 16-19 presets 1-4

const char* remoteButtonName(uint8_t b) {
  switch (b) {
    case 1: return "On"; case 2: return "Off"; case 3: return "Night";
    case 8: return "Dimmer"; case 9: return "Brighter";
    case 16: return "1"; case 17: return "2"; case 18: return "3"; case 19: return "4";
    default: return "unknown";
  }
}

void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  uint8_t next = (rawHead + 1) % RAW_Q;               // queue a copy for the Remote monitor
  if (next != rawTail) {
    volatile RawPkt& q = rawQ[rawHead];
    q.len = len > 24 ? 24 : len;
    for (uint8_t i = 0; i < q.len; i++) q.data[i] = data[i];
    for (uint8_t i = 0; i < 6; i++) q.mac[i] = info->src_addr[i];
    q.rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
    rawHead = next;
  }
  if (len < 9 || (data[5] != 0x32 && data[5] != 0x20) || (data[0] != 0x91 && data[0] != 0x81)) return;
  if (remoteLocked && memcmp(info->src_addr, remoteMac, 6) != 0) return;
  uint32_t seq = data[1] | (uint32_t)data[2] << 8 | (uint32_t)data[3] << 16 | (uint32_t)data[4] << 24;
  if (seq == lastSeq) return;                         // the remote repeats each press
  lastSeq = seq;
  for (uint8_t i = 0; i < 6; i++) lastRemoteMac[i] = info->src_addr[i];
  pendingBtn = data[6];
}

void startEspNow() {
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW listen: could not start"); return; }
  esp_now_register_recv_cb(onEspNowRecv);
  espNowOk = true;
  Serial.println("Listening for the WiZ remote (ESP-NOW, receive only)");
}

void handleRemote() {
  while (rawTail != rawHead) {                      // log raw packets (Serial + Remote monitor)
    volatile RawPkt& q = rawQ[rawTail];
    char line[200];
    int n = snprintf(line, sizeof(line), "ESP-NOW %02X:%02X:%02X:%02X:%02X:%02X %ddBm |",
                     q.mac[0], q.mac[1], q.mac[2], q.mac[3], q.mac[4], q.mac[5], q.rssi);
    for (uint8_t i = 0; i < q.len && n < (int)sizeof(line) - 4; i++) n += snprintf(line + n, sizeof(line) - n, " %02X", q.data[i]);
    String t(line);
    if (q.len >= 9 && (q.data[5] == 0x32 || q.data[5] == 0x20) && (q.data[0] == 0x91 || q.data[0] == 0x81)) {
      uint32_t seq = q.data[1] | (uint32_t)q.data[2] << 8 | (uint32_t)q.data[3] << 16 | (uint32_t)q.data[4] << 24;
      static uint32_t lastLoggedSeq = 0xFFFFFFFF;
      t += " -> button " + String(remoteButtonName(q.data[6])) + " (code " + String(q.data[6]) + "), seq " + String(seq) +
           ", battery " + String(q.data[8]) + "%" + (seq == lastLoggedSeq ? " (repeat)" : "");
      lastLoggedSeq = seq;
    } else t += " -> not a WiZ remote packet";
    Serial.println(t);
    monAdd(t);
    rawTail = (rawTail + 1) % RAW_Q;
  }
  if (!pendingBtn) return;
  uint8_t b = pendingBtn; pendingBtn = 0;
  lastBtn = b; lastBtnMs = millis();
  remoteQuietUntil = millis() + 3000;               // button wins over the lamps' follow-up updates
  Serial.printf("WiZ remote: %s (code %u)\n", remoteButtonName(b), b);
  switch (b) {
    case 1:  lightOn = true; break;
    case 2:  lightOn = false; break;
    case 3:  if (btnLooks[4].valid) applyLook(btnLooks[4]); break;
    case 8:  brightnessPct = max(1, (int)brightnessPct - 10); break;
    case 9:  brightnessPct = min(100, (int)brightnessPct + 10); lightOn = true; break;
    case 16: case 17: case 18: case 19:
      if (btnLooks[b - 16].valid) applyLook(btnLooks[b - 16]);
      break;
    default: return;
  }
  reportLight = reportMode = true;
  lastLocalChange = millis();
  markSave();
}

// ---------- phone control page ----------

const char PAGE[] = R"HTML(<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#08090b">
<title>LED Clock</title>
<style>
/* LED instrument: smoked-acrylic panels, glowing 7-segment preview, accent = the clock's own color */
:root{--bg:#08090b;--pane:rgba(255,255,255,.035);--pane2:rgba(255,255,255,.065);--edge:rgba(255,255,255,.085);--fg:#eceef2;--mut:#8b919c;--acc:#ff3c00;--acc-ink:#fff;--good:#3ddc84;--warn:#f5b942;--bad:#ff5c5c;color-scheme:dark}
*{box-sizing:border-box}
body{margin:0;min-height:100vh;color:var(--fg);font:15px/1.45 system-ui,-apple-system,'Segoe UI',Roboto,sans-serif;
 background:radial-gradient(130% 55% at 50% -12%,color-mix(in srgb,var(--acc) 16%,transparent),transparent 62%),var(--bg);background-attachment:fixed}
a{color:inherit;text-decoration:none}
button,input,select{font:inherit;color:inherit}
button{cursor:pointer}
button:disabled{opacity:.4;cursor:default}
:focus-visible{outline:2px solid var(--acc);outline-offset:2px}
.wrap{max-width:560px;margin:0 auto;padding:18px 16px 56px;display:flex;flex-direction:column;gap:14px}
.num{font-variant-numeric:tabular-nums;font-family:ui-monospace,'SF Mono',Consolas,monospace}

header{display:flex;align-items:center;justify-content:space-between;gap:12px}
.brand h1{margin:0;font-size:14px;font-weight:800;letter-spacing:.34em;text-transform:uppercase}
.pill{display:inline-flex;align-items:center;gap:7px;font-size:12px;color:var(--mut);margin-top:4px}
#dot{width:7px;height:7px;border-radius:50%;flex:none}

/* the bezel around the preview */
.bezel{position:relative;border-radius:24px;padding:28px 14px 18px;background:linear-gradient(#0d0e11,#040405);border:1px solid var(--edge);
 box-shadow:inset 0 2px 22px rgba(0,0,0,.85),0 12px 40px rgba(0,0,0,.5);overflow:hidden}
.bezel::after{content:"";position:absolute;inset:0;background:repeating-linear-gradient(0deg,rgba(255,255,255,.02) 0 1px,transparent 1px 3px);pointer-events:none}
#stage{display:flex;justify-content:center;align-items:center;overflow:hidden}
.digits{display:flex;align-items:center;gap:10px;transform-origin:center center}
.dg{position:relative;width:54px;height:97px}.sg{position:absolute;border-radius:5px;transition:background .08s}
.colon{display:flex;flex-direction:column;gap:26px;padding:0 2px}.colon div{width:9px;height:9px;border-radius:5px}
.readout{position:relative;z-index:1;display:flex;justify-content:space-between;align-items:center;gap:10px;margin-top:18px;font-size:11px;color:var(--mut);letter-spacing:.18em;text-transform:uppercase}
.readout b{color:var(--fg);font-weight:600}
.ctl{display:flex;align-items:center;gap:14px;padding:4px 2px}
#pwr{width:56px;height:56px;border-radius:50%;border:1px solid var(--edge);display:flex;align-items:center;justify-content:center;flex:none;transition:background .2s,box-shadow .2s}
.rail{flex:1;min-width:0;display:flex;flex-direction:column;gap:2px}
.rail .top{display:flex;justify-content:space-between;font-size:12px;color:var(--mut);letter-spacing:.14em;text-transform:uppercase}
.rail .top b{color:var(--fg);letter-spacing:0}

/* tabs */
.tabs{position:sticky;top:8px;z-index:5;display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:3px;padding:5px;background:rgba(10,11,14,.88);
 -webkit-backdrop-filter:blur(12px);backdrop-filter:blur(12px);border:1px solid var(--edge);border-radius:16px}
.tabs button{border:0;background:none;color:var(--mut);font-size:11.5px;font-weight:600;padding:8px 2px 7px;border-radius:11px;display:flex;flex-direction:column;align-items:center;gap:4px;min-height:52px}
.tabs svg{width:19px;height:19px}
.tabs button[aria-selected=true]{background:var(--pane2);color:var(--fg);box-shadow:inset 0 -2px 0 var(--acc)}
.panel{display:flex;flex-direction:column;gap:14px}
[hidden]{display:none!important}

/* cards */
.card{background:var(--pane);border:1px solid var(--edge);border-radius:18px;padding:16px;display:flex;flex-direction:column;gap:12px}
.lbl{display:flex;align-items:center;gap:9px;font-size:11.5px;font-weight:700;letter-spacing:.2em;text-transform:uppercase;color:var(--mut)}
.lbl::before{content:"";width:14px;height:4px;border-radius:2px;background:var(--acc);box-shadow:0 0 8px var(--acc);flex:none}
.row{display:flex;justify-content:space-between;align-items:center;gap:10px 12px;flex-wrap:wrap}
.mut{font-size:12.5px;color:var(--mut)}
.hdr{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap}

input[type=range]{width:100%;height:28px;margin:0;accent-color:var(--acc)}
input.grad{-webkit-appearance:none;appearance:none;height:14px;border-radius:7px}
input.grad::-webkit-slider-thumb{-webkit-appearance:none;width:26px;height:26px;border-radius:50%;background:#fff;border:3px solid #0b0c0f;box-shadow:0 1px 6px rgba(0,0,0,.6)}
input.grad::-moz-range-thumb{width:20px;height:20px;border-radius:50%;background:#fff;border:3px solid #0b0c0f}
input.grad::-moz-range-track{background:transparent}

/* color wheel */
.wheelbox{display:flex;flex-direction:column;align-items:center;gap:8px;padding:6px 0 8px}
.wheel{position:relative;border-radius:50%;border:0;padding:0;cursor:crosshair;touch-action:none;background:conic-gradient(#f00,#ff0,#0f0,#0ff,#00f,#f0f,#f00)}
.wheel .wash{position:absolute;inset:0;border-radius:50%;background:radial-gradient(circle closest-side,#fff,rgba(255,255,255,0) 100%);pointer-events:none}
.wheel .mk{position:absolute;width:30px;height:30px;border-radius:50%;border:3px solid #fff;box-shadow:0 2px 8px rgba(0,0,0,.55);pointer-events:none}
.sw{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:10px}
.sw button{aspect-ratio:1;min-height:42px;width:100%;border-radius:50%;border:3px solid #111317}
.sw button.on{box-shadow:0 0 0 2px var(--fg)}

/* digit colors */
.dcs{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:8px}
.dcs label{display:flex;flex-direction:column;align-items:center;gap:6px;font-size:11px;color:var(--mut);letter-spacing:.12em;text-transform:uppercase}
input[type=color]{width:46px;height:46px;border:1px solid var(--edge);border-radius:12px;background:none;padding:3px;cursor:pointer}
input[type=color]::-webkit-color-swatch-wrapper{padding:0}input[type=color]::-webkit-color-swatch{border:0;border-radius:8px}
input[type=color]::-moz-color-swatch{border:0;border-radius:8px}

/* modes */
.modes{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px}
.mode{display:flex;align-items:center;gap:10px;min-height:58px;padding:9px 11px;border-radius:14px;text-align:left;background:var(--pane2);border:1px solid transparent;min-width:0}
.mode .ic{width:34px;height:34px;flex:none;border-radius:10px;display:flex;align-items:center;justify-content:center;background:rgba(255,255,255,.06);color:#c9ced6}
.mode span.n{font-size:14px;font-weight:600;display:block}.mode span.p{font-size:11.5px;color:var(--mut);display:block}

/* small controls */
.seg{display:grid;grid-auto-flow:column;grid-auto-columns:minmax(0,1fr);gap:4px;background:rgba(0,0,0,.35);border:1px solid var(--edge);border-radius:12px;padding:3px}
.seg button{min-height:38px;border-radius:9px;font-size:13.5px;font-weight:600;border:0;background:transparent;color:var(--mut)}
.seg button.on{background:var(--pane2);color:var(--fg);box-shadow:inset 0 -2px 0 var(--acc)}
.tg{position:relative;width:50px;height:28px;border-radius:14px;border:1px solid var(--edge);background:rgba(0,0,0,.4);font-size:0;flex:none;padding:0}
.tg::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;border-radius:50%;background:#5b616c;transition:transform .18s,background .18s}
.tg[aria-pressed=true]{background:color-mix(in srgb,var(--acc) 30%,#111);border-color:var(--acc)}
.tg[aria-pressed=true]::after{transform:translateX(22px);background:var(--acc);box-shadow:0 0 8px var(--acc)}
.in{background:rgba(0,0,0,.35);border:1px solid var(--edge);border-radius:10px;padding:8px 10px;min-width:0;min-height:40px}
.btns{display:flex;flex-wrap:wrap;gap:8px}
.bt{min-height:38px;padding:6px 13px;border-radius:11px;border:1px solid var(--edge);background:var(--pane2);font-weight:600;font-size:13.5px}
.bt.has{border-color:color-mix(in srgb,var(--good) 60%,transparent);color:var(--good)}
.bt.pri{background:var(--acc);border-color:var(--acc);color:var(--acc-ink)}
#c2sq{width:42px;height:42px;border-radius:12px;flex:none;border:1px solid var(--edge)}
.lrow{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 0;border-top:1px solid var(--edge)}
#rsub{margin-bottom:2px}
.rsec[hidden]{display:none}
.tip summary{color:var(--fg);opacity:.75;font-size:12.5px}.tip[open] summary{margin-bottom:4px}
.fold{border-top:1px solid var(--edge);padding:2px 0}.fold:first-child{border-top:0}
.fold>summary{list-style:none;display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 0;font-weight:600;font-size:14px}
.fold>summary::-webkit-details-marker{display:none}
.fold>summary::after{content:"";width:8px;height:8px;border-right:2px solid var(--mut);border-bottom:2px solid var(--mut);transform:rotate(45deg);margin:0 4px 3px 0;flex:none;transition:transform .15s}
.fold[open]>summary::after{transform:rotate(225deg);margin-bottom:-3px}
.fold>summary>.mut{margin-left:auto;font-weight:400;text-align:right}
.fbody{display:flex;flex-direction:column;gap:10px;padding:0 0 12px}
.bslot>summary{padding:12px 0}
.sw{width:14px;height:14px;border-radius:50%;flex:none;border:1px solid var(--edge)}
#monlog{font:12px/1.45 ui-monospace,Menlo,Consolas,monospace;max-height:260px;overflow:auto;background:rgba(0,0,0,.35);border:1px solid var(--edge);border-radius:12px;padding:8px 10px;white-space:pre-wrap;word-break:break-all}
.lrow:first-child{border-top:0}
.slot{border-top:1px solid var(--edge);padding:4px 0 8px}.slot:first-child{border-top:0}
.slot details{background:rgba(0,0,0,.25);border:1px solid var(--edge);border-radius:12px;padding:8px 12px}
.slot summary{padding:2px 0}.slot summary span{color:var(--fg)}
.act{display:flex;flex-direction:column;gap:4px;padding-top:6px}
.big{font-size:40px;font-weight:600;letter-spacing:.04em;line-height:1}
.dev{padding:0 16px;gap:0}
.dev>*{display:flex;justify-content:space-between;align-items:center;padding:14px 0;font-size:14px;border-bottom:1px solid var(--edge)}
.dev>*:last-child{border-bottom:0}
details summary{cursor:pointer}
@media (prefers-reduced-motion:reduce){*{transition:none!important}}
</style></head><body><div class="wrap">

<header>
 <div class="brand"><h1>LED Clock</h1><div class="pill"><span id="dot"></span><span id="status">Connecting…</span></div></div>
</header>

<section class="bezel" aria-label="Clock preview">
 <div id="stage"><div class="digits" id="digits" role="img" aria-label="Clock preview"></div></div>
 <div class="readout"><span>Mode <b id="pmode"></b></span><span>Level <b class="num" id="pbri"></b></span></div>
</section>

<div class="ctl">
 <button id="pwr" aria-label="Turn clock off"><svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" aria-hidden="true"><path d="M12 3v9"/><path d="M6.3 6.8a8 8 0 1 0 11.4 0"/></svg></button>
 <div class="rail"><div class="top"><label for="bri">Brightness</label><b class="num" id="briv"></b></div><input id="bri" type="range" min="1" max="100"></div>
</div>

<nav class="tabs" role="tablist" aria-label="Settings">
 <button role="tab" data-tab="color" aria-controls="t-color"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><circle cx="12" cy="12" r="9"/><circle cx="12" cy="7.5" r="1.5"/><circle cx="7.5" cy="12" r="1.5"/><circle cx="16.5" cy="12" r="1.5"/></svg>Color</button>
 <button role="tab" data-tab="modes" aria-controls="t-modes"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M3 12h4l3-6 4 12 3-6h4"/></svg>Modes</button>
 <button role="tab" data-tab="display" aria-controls="t-display"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><rect x="3" y="6" width="18" height="12" rx="2"/><path d="M8 10v4M11 10v4M14 10.5v.01M14 13.5v.01M17 10v4"/></svg>Display</button>
 <button role="tab" data-tab="timer" aria-controls="t-timer"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><circle cx="12" cy="13" r="8"/><path d="M12 9v4l2.5 2M9 2h6"/></svg>Timer</button>
 <button role="tab" data-tab="remote" aria-controls="t-remote"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><rect x="7" y="2" width="10" height="20" rx="3"/><circle cx="12" cy="7" r="1.5"/><path d="M10 12h.01M14 12h.01M10 16h.01M14 16h.01"/></svg>Remote</button>
 <button role="tab" data-tab="device" aria-controls="t-device"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M5 12.5a10 10 0 0 1 14 0M8.5 16a5 5 0 0 1 7 0M12 19.5h.01"/></svg>Device</button>
</nav>

<!-- COLOR -->
<section class="panel" id="t-color" role="tabpanel">
 <div class="card">
  <div class="hdr"><span class="lbl">Main color</span><span class="mut">Tap or drag the wheel</span></div>
  <div class="wheelbox"><button class="wheel" id="w1" aria-label="Color wheel. Drag to pick a color; arrow keys change hue and strength."><span class="wash"></span><span class="mk" id="w1m"></span></button></div>
  <div class="sw" id="sw"></div>
 </div>
 <div class="card">
  <div class="hdr"><span class="lbl">Digit colors</span><button class="tg" id="pdbtn" aria-pressed="false" aria-label="Separate digit colors"></button></div>
  <div class="mut" id="pdhint"></div>
  <div class="dcs" id="dcbox">
   <label>Hour<input type="color" id="dc0"></label><label>Hour<input type="color" id="dc1"></label>
   <label>Colon<input type="color" id="dcc"></label>
   <label>Min<input type="color" id="dc2"></label><label>Min<input type="color" id="dc3"></label>
  </div>
  <label class="mut" style="display:flex;gap:8px;align-items:center"><input type="checkbox" id="dlink" checked> Hours and minutes as pairs</label>
 </div>
</section>

<!-- MODES -->
<section class="panel" id="t-modes" role="tabpanel" hidden>
 <div class="card">
  <div class="hdr"><span class="lbl">Animation</span><span class="mut">Google Home: "Clock Mode" %</span></div>
  <div class="modes" id="modes"></div>
 </div>
 <div class="card">
  <div class="hdr"><label class="lbl" for="speed">Speed</label><span id="spl" class="mut"></span></div>
  <input id="speed" type="range" min="1" max="255">
  <div class="row mut"><span>Calm</span><span>Fast</span></div>
 </div>
 <div class="card" id="c2card">
  <div class="hdr"><div style="display:flex;flex-direction:column;gap:4px"><span class="lbl">Second color</span><span class="mut" id="c2hint"></span></div><div id="c2sq" aria-hidden="true"></div></div>
  <div class="seg"><button id="m1">Match main color</button><button id="m0">Custom</button></div>
  <div id="shadebox" style="display:flex;flex-direction:column;gap:8px">
   <label for="shade" class="row mut"><span>Darker</span><span>Shade</span><span>Lighter</span></label>
   <input id="shade" class="grad" type="range" min="-200" max="230">
  </div>
  <div id="w2box" class="wheelbox" style="display:none">
   <button class="wheel" id="w2" aria-label="Second color wheel. Drag to pick a color; arrow keys change hue and strength."><span class="wash"></span><span class="mk" id="w2m"></span></button>
  </div>
 </div>
</section>

<!-- DISPLAY -->
<section class="panel" id="t-display" role="tabpanel" hidden>
 <div class="card">
  <span class="lbl">Format</span>
  <div class="lrow"><span>24-hour time</span><button class="tg" id="h24" aria-label="24-hour time"></button></div>
  <div class="lrow"><span>Leading zero <span class="mut num">09:05</span></span><button class="tg" id="lead" aria-label="Leading zero"></button></div>
  <div class="lrow"><span>Blink the colon</span><button class="tg" id="blink" aria-label="Blink the colon"></button></div>
 </div>
 <div class="card">
  <span class="lbl">When the clock is off</span>
  <div class="seg"><button data-off="0">Dark</button><button data-off="1">Dim red</button></div>
  <span class="mut">Dim red keeps the time readable at night at about 1% brightness, without lighting up the room.</span>
 </div>
 <div class="card">
  <span class="lbl">When the minute changes</span>
  <div class="seg" id="transseg"><button data-tr="0">None</button><button data-tr="1">Wipe</button><button data-tr="2">Melt</button></div>
  <span class="mut">Wipe erases the old digit along its writing path and writes the new one. Melt crossfades.</span>
 </div>
 <div class="card">
  <div class="hdr"><span class="lbl">Night dim</span><button class="tg" id="ndon" aria-label="Night dim"></button></div>
  <div class="lrow"><span>From</span><input class="in num" type="time" id="ndf" aria-label="Night dim from"></div>
  <div class="lrow"><span>Until</span><input class="in num" type="time" id="ndt" aria-label="Night dim until"></div>
  <div class="row"><label for="ndl">Night brightness</label><span class="num mut" id="ndlv"></span></div>
  <input id="ndl" type="range" min="1" max="60">
 </div>
</section>

<!-- TIMER -->
<section class="panel" id="t-timer" role="tabpanel" hidden>
 <div class="card">
  <span class="lbl">Timer</span>
  <div class="big num" id="tleft" aria-live="polite">--:--</div>
  <div class="btns"><button class="bt" data-tm="300">5 min</button><button class="bt" data-tm="900">15 min</button><button class="bt" data-tm="1800">30 min</button><button class="bt" data-tm="3600">60 min</button><button class="bt" data-tm="0">Cancel</button></div>
 </div>
 <div class="card">
  <div class="hdr"><span>Count down on the digits and flash at the end</span><button class="tg" id="afx" aria-label="Countdown and flash"></button></div>
  <button class="bt" id="tflash" style="align-self:flex-start">Test the flash</button>
 </div>
</section>

<!-- REMOTE -->
<section class="panel" id="t-remote" role="tabpanel" hidden>
 <div class="seg" id="rsub" role="tablist" aria-label="Remote sections"><button data-rs="btn">Buttons</button><button data-rs="lamps">Lamps</button><button data-rs="more">More</button></div>

 <div class="card rsec" id="rs-btn">
  <div class="hdr"><span class="lbl">Remote buttons</span><span class="mut" id="rstat"></span></div>
  <details class="mut tip"><summary>How it works</summary>Tap <b>Learn</b>, then press that button on your WiZ remote. The clock remembers what your lamps do for it (at school and at home), then switches to the look you pick under <b>What the clock does</b>. If the lamps already show that preset, press a different button first.</details>
  <div id="learnmsg" class="mut" role="status" style="color:var(--warn)"></div>
  <div id="looks"></div>
 </div>

 <div class="card rsec" id="rs-lamps" hidden>
  <div class="hdr"><span class="lbl">WiZ lamps</span><span class="mut">Up to 6 per setup</span></div>
  <div class="seg" id="setupseg"><button data-su="0">School</button><button data-su="1">Home</button></div>
  <div id="lamps"></div>
  <div class="btns"><button class="bt" id="newlamp">Add lamp</button><button class="bt" id="scanbtn">Find lamps</button></div>
  <div id="found"></div>
  <details class="mut tip"><summary>Tips</summary>Tap a name to rename it. <b>Blink</b> flashes that lamp so you can see which one it is. If a lamp gets a new IP after an outage, type it in, or tap Find lamps at home (the clock also re-checks every minute there).</details>
 </div>

 <div class="card rsec" id="rs-more" hidden>
  <details class="fold"><summary><span>When lamps turn on or off</span><span class="mut" id="fsum-onoff"></span></summary><div class="fbody">
   <div class="lrow"><span>When all lamps turn off</span><select class="in" id="offact" aria-label="When all lamps turn off"><option value="0">Clock does nothing</option><option value="1">Turn the clock off</option><option value="2">Switch to the Night look</option></select></div>
   <div class="lrow"><span>When a lamp turns back on</span><select class="in" id="onact" aria-label="When a lamp turns back on"><option value="0">Clock does nothing</option><option value="1">Turn the clock back on</option></select></div>
   <div class="lrow"><span>Remote brightness buttons change the clock too</span><button class="tg" id="fdim" aria-label="Remote brightness buttons change the clock"></button></div>
   <div class="lrow"><span>Copy a lamp's color and on/off</span><select class="in" id="follow"><option value="-1">Off</option></select></div>
   <span class="mut">"Off" shows dim red or goes dark, set on the Display tab.</span>
  </div></details>
  <details class="fold" id="monfold"><summary><span>Remote monitor</span><span class="mut" id="fsum-mon">See what the remote sends</span></summary><div class="fbody">
   <div class="mut">Turn on Live and press remote buttons: raw packets the clock hears (sender, signal, bytes, button) and what each lamp reports back.</div>
   <div class="btns"><button class="bt" id="monlive">Live: off</button><button class="bt" id="monclr">Clear</button></div>
   <div id="monlog">Nothing yet.</div>
  </div></details>
  <details class="fold"><summary><span>Direct remote listening</span><span class="mut" id="fsum-esp"></span></summary><div class="fbody">
   <div class="row"><span id="rlockt"></span><button class="bt" id="rlock">Only this remote</button></div>
  </div></details>
 </div>
</section>

<!-- DEVICE -->
<section class="panel" id="t-device" role="tabpanel" hidden>
 <div class="card dev">
  <div><span class="mut">MAC address</span><span class="num" id="mac"></span></div>
  <div><span class="mut">IP address</span><span class="num" id="ip"></span></div>
  <a href="/diag"><span>Diagnostics</span><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></a>
  <div><span class="mut">Firmware</span><span class="num" id="fwv"></span></div>
  <div><span>Install updates automatically<br><span class="mut" id="upds"></span></span><button class="tg" id="aupd" aria-label="Install updates automatically"></button></div>
  <div><span class="mut">Checks GitHub every 6 hours, installs at 3-5 AM</span><button class="bt" id="updchk">Check now</button></div>
  <a href="/update"><span>Update from a file</span><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></a>
  <a href="/link"><span>Link to Light Deck</span><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></a>
 </div>
</section>

</div>
<script>
const $=id=>document.getElementById(id);
let S={on:1,color:'ff3c00',bri:50,mode:0,speed:128,c2:'0040ff',c2auto:1,shade:90,mac:'',ip:'',google:'',
 pd:0,dc:['ff3c00','ff3c00','00c8ff','00c8ff'],colon:'ffffff',h24:0,lead:0,blink:1,ndon:0,ndf:1380,ndt:420,ndl:10,trans:1,afx:1,timer:0,
 dpal:['ff3a3a','ff8a00'],mpal:['ff3ef0','29f0ff','ffd23f'],fw:0,aupd:1,upds:'',lamps:[],found:[],scan:0,scanned:0,setup:0,follow:-1,looks:[0,0,0,0,0],trig:[0,0,0,0,0],learn:-1,lstage:0,lres:0,offact:0,onact:0,fdim:1,offred:1,lkd:[{},{},{},{},{}],scenes:[],rbtn:0,rago:-1,rmac:'',rlock:0,espnow:0};
let lastTouch=0, online=true;

// ---- tabs (remembered on this phone) ----
const TABS=[...document.querySelectorAll('[role=tab]')];
function showTab(id){TABS.forEach(b=>{const on=b.dataset.tab===id;b.setAttribute('aria-selected',on);b.tabIndex=on?0:-1;$('t-'+b.dataset.tab).hidden=!on;});try{localStorage.setItem('clockTab',id);}catch(e){}}
TABS.forEach((b,i)=>{b.onclick=()=>showTab(b.dataset.tab);b.onkeydown=e=>{const d={ArrowRight:1,ArrowLeft:-1}[e.key];if(!d)return;const n=TABS[(i+d+TABS.length)%TABS.length];n.focus();showTab(n.dataset.tab);};});
let startTab='color';try{startTab=localStorage.getItem('clockTab')||'color';}catch(e){}
showTab(TABS.some(b=>b.dataset.tab===startTab)?startTab:'color');

const hex2rgb=h=>[0,2,4].map(i=>parseInt(h.slice(i,i+2),16)||0);
const rgb2hex=c=>c.map(v=>Math.max(0,Math.min(255,Math.round(v))).toString(16).padStart(2,'0')).join('');
const norm=c=>{const m=Math.max(...c);return m?c.map(v=>v*255/m):[255,255,255];};
const css=c=>'rgb('+c.map(Math.round).join(',')+')';
const rgba=(c,a)=>'rgba('+c.map(Math.round).join(',')+','+a+')';
function hsvRgb(h,s){const f=n=>{const k=(n+h/60)%6;return 1-s*Math.max(0,Math.min(k,4-k,1));};return [f(5)*255,f(3)*255,f(1)*255];}
const hsv2hex=(h,s)=>rgb2hex(hsvRgb(h,s));
function rgb2hs(c){const[r,g,b]=c.map(v=>v/255),mx=Math.max(r,g,b),mn=Math.min(r,g,b),d=mx-mn;let h=0;
 if(d>0){if(mx===r)h=((g-b)/d)%6;else if(mx===g)h=(b-r)/d+2;else h=(r-g)/d+4;}return[(h*60+360)%360,mx?d/mx:0];}
function second(main){
 if(!S.c2auto)return hex2rgb(S.c2);
 if(S.shade>=0)return main.map(v=>v+(255-v)*S.shade/255);
 return main.map(v=>v*(255+S.shade)/255);
}
const m2t=m=>String(Math.floor(m/60)).padStart(2,'0')+':'+String(m%60).padStart(2,'0');
const t2m=t=>{const[a,b]=t.split(':').map(Number);return a*60+b;};

// ---- talking to the clock ----
let pending={},timer=null;
function send(params,now){Object.assign(pending,params);lastTouch=Date.now();if(timer)return;timer=setTimeout(flush,now?0:250);}
function flush(){
 timer=null;const q=new URLSearchParams(pending).toString();pending={};
 fetch('/set?'+q).then(r=>r.json()).then(st=>{online=true;if(Date.now()-lastTouch>900)apply(st);else{Object.assign(S,{mac:st.mac,ip:st.ip,google:st.google,looks:st.looks,trig:st.trig,learn:st.learn,lstage:st.lstage,lres:st.lres,scenes:st.scenes,timer:st.timer,blink:st.blink,setup:st.setup,lamps:st.lamps,found:st.found,scan:st.scan,follow:st.follow});status();drawExtra();}})
  .catch(()=>{online=false;status();});
}
function poll(){if(Date.now()-lastTouch<2000||timer)return;fetch('/state').then(r=>r.json()).then(st=>{online=true;apply(st);}).catch(()=>{online=false;status();});}
function apply(st){if(S.scan&&!st.scan)S.scanned=1;Object.assign(S,st);draw();}

// ---- modes ----
const MODES=[['Solid','Clock Mode off','solid'],['Snake','Clock Mode 10%','snake'],['Breathe','Clock Mode 20%','breathe'],['Two-color breathe','Clock Mode 30%','breathe'],['Two-color snake','Clock Mode 40%','snake'],
 ['Rainbow','Clock Mode 50%','rainbow'],['Fire','Clock Mode 60%','fire'],['Music','Needs the hub · 70%','music'],['Dynamic','From Light Deck · 80%','dyn']];
const ICON={solid:'<rect x="5" y="5" width="14" height="14" rx="3"/>',snake:'<path d="M4 7h11a3 3 0 0 1 0 6H9a3 3 0 0 0 0 6h11"/>',breathe:'<circle cx="12" cy="12" r="3"/><circle cx="12" cy="12" r="8" stroke-opacity=".45"/>',
 rainbow:'<path d="M4 17a8 8 0 0 1 16 0"/><path d="M8 17a4 4 0 0 1 8 0"/>',fire:'<path d="M12 3c1 4 5 5 5 10a5 5 0 0 1-10 0c0-3 2-4 2-6 1 1 2 2 2 3 1-2 1-4 1-7z"/>',
 music:'<path d="M9 18V6l10-2v12"/><circle cx="7" cy="18" r="2"/><circle cx="17" cy="16" r="2"/>',dyn:'<path d="M3 12h4l3-6 4 12 3-6h4"/>'};
MODES.forEach((m,i)=>{const b=document.createElement('button');b.className='mode';b.id='mo'+i;
 b.innerHTML='<span class="ic"><svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'+ICON[m[2]]+'</svg></span><span style="min-width:0"><span class="n">'+m[0]+'</span><span class="p">'+m[1]+'</span></span>';
 b.onclick=()=>{S.mode=i;send({mode:i},1);draw();};$('modes').appendChild(b);});
const SW=[['Warm orange','ff3c00'],['Amber','ffa000'],['Red','ff1a1a'],['Pink','ff2e88'],['Purple','8a2bff'],['Blue','1e5bff'],['Cyan','00c8ff'],['Green','00e05a'],['Warm white','ffb46a'],['Cool white','e8eeff']];
SW.forEach(([n,h])=>{const b=document.createElement('button');b.style.background='#'+h;b.title=n;b.setAttribute('aria-label',n);b.dataset.c=rgb2hex(norm(hex2rgb(h)));
 b.onclick=()=>{S.color=h;S.on=1;S.pd=0;send({color:h,on:1},1);draw();};$('sw').appendChild(b);});

// ---- preview digits ----
const GEO={a:[9,0,36,9],b:[45,9,9,35],c:[45,53,9,35],d:[9,88,36,9],e:[0,53,9,35],f:[0,9,9,35],g:[9,44,36,9]};
const STROKES={'0':'abcdef','1':'bc','2':'abged','3':'abgcd','4':'fgbc','5':'afgcd','6':'afedcg','7':'abc','8':'fabgedc','9':'gfabcd',' ':''};
const segEls=[],colonEls=[];
for(let d=0;d<4;d++){
 if(d===2){const c=document.createElement('div');c.className='colon';for(let k=0;k<2;k++){const x=document.createElement('div');c.appendChild(x);colonEls.push(x);}$('digits').appendChild(c);}
 const dg=document.createElement('div');dg.className='dg';const segs={};
 for(const k in GEO){const e=document.createElement('div');e.className='sg';const g=GEO[k];
  e.style.cssText+='left:'+g[0]+'px;top:'+g[1]+'px;width:'+g[2]+'px;height:'+g[3]+'px';dg.appendChild(e);segs[k]=e;}
 segEls.push(segs);$('digits').appendChild(dg);
}
// scale the preview to the screen width
function fit(){const d=$('digits'),w=$('stage').clientWidth,nat=d.scrollWidth||270,z=Math.max(.6,Math.min(1.5,(w-8)/nat));d.style.transform='scale('+z+')';$('stage').style.height=(97*z+4)+'px';}
window.addEventListener('resize',fit);
function paint(el,lit){
 if(!lit){el.style.background='rgba(255,255,255,0.045)';el.style.boxShadow='none';return;}
 el.style.background=rgba(lit.col,lit.level.toFixed(3));el.style.boxShadow='0 0 16px '+rgba(lit.col,(0.6*lit.level).toFixed(3))+',0 0 3px '+rgba(lit.col,(0.9*lit.level).toFixed(3));
}
function palAt(p,x){const n=p.length,y=(x-Math.floor(x))*n,i=Math.floor(y)%n,f=y-Math.floor(y),a=hex2rgb(p[i]),b=hex2rgb(p[(i+1)%n]);return a.map((v,j)=>v+(b[j]-v)*f);}
function preview(){
 const main=norm(hex2rgb(S.color)),sec=second(main),now=new Date();
 let h=now.getHours();if(!S.h24){h=h%12;if(!h)h=12;}const hs=String(h).padStart(2,'0'),mm=String(now.getMinutes()).padStart(2,'0');
 const ch=[hs[0]==='0'&&!S.lead?' ':hs[0],hs[1],mm[0],mm[1]];
 const path=[];ch.forEach((c,d)=>{for(const k of STROKES[c])path.push(d+k);});
 const L=Math.max(path.length,1),t=Date.now()/1000*S.speed/128,head=(t*9)%L;
 const phase=t/2.6,pulse=Math.floor(phase+.25),wave=.5+.5*Math.sin(phase*Math.PI*2),briF=.35+.65*S.bri/100,ms=Date.now()/1000;
 const base=d=>S.pd?norm(hex2rgb(d===4?S.colon:S.dc[d])):main;
 ch.forEach((c,d)=>{for(const k in GEO){
  const idx=path.indexOf(d+k);let lit=null;
  if(S.on&&idx>=0){let col=base(d),lv=1;
   if(S.mode==1){const ds=(head-idx+L)%L;lv=ds<3?1-ds/3*.75:.18;}
   else if(S.mode==2){lv=.3+.7*wave;}
   else if(S.mode==3){col=pulse%2?sec:col;lv=.06+.94*wave;}
   else if(S.mode==4){const ds=(head-idx+L)%L;col=ds<3?sec.map((v,j)=>v+(col[j]-v)*(1-ds/3)):sec;}
   else if(S.mode==5){col=hsvRgb((idx/L*360+t*40)%360,1);}
   else if(S.mode==6){const z=.5+.5*Math.sin(ms*9+idx*2.3)*Math.sin(ms*5.1+idx);col=hsvRgb(5+25*z,1);lv=.4+.6*z;}
   else if(S.mode==7){const b=Math.floor(ms*2),e=Math.exp(-(ms*2-b)*4);col=hex2rgb(S.mpal[(b+Math.floor(idx/L*S.mpal.length))%S.mpal.length]);lv=.15+.85*e;}
   else if(S.mode==8){col=palAt(S.dpal,idx/L-ms*.12);}
   lit={col,level:lv*briF};}
  else if(!S.on&&S.offred&&idx>=0)lit={col:[255,0,0],level:.14};
  paint(segEls[d][k],lit);}});
 const colon=S.on&&(!S.blink||now.getSeconds()%2===0)?{col:S.mode==4?sec:base(4),level:(S.mode==2||S.mode==3?.3+.7*wave:1)*briF}:null;
 const offColon=!S.on&&S.offred&&(!S.blink||now.getSeconds()%2===0)?{col:[255,0,0],level:.14}:null;
 colonEls.forEach(e=>paint(e,colon||offColon));
 $('digits').setAttribute('aria-label',S.on?'Clock preview showing '+ch.join('').trim():'Clock is off');
}

// ---- color wheels ----
function wheelSetup(id,size,get,set){
 const w=$(id);w.style.width=w.style.height=size+'px';let drag=false;
 const pick=e=>{const r=w.getBoundingClientRect(),dx=e.clientX-(r.left+r.width/2),dy=e.clientY-(r.top+r.height/2);
  set(hsv2hex((Math.atan2(dx,-dy)*180/Math.PI+360)%360,Math.min(1,Math.hypot(dx,dy)/(r.width/2))));};
 w.onpointerdown=e=>{w.setPointerCapture(e.pointerId);drag=true;pick(e);};
 w.onpointermove=e=>{if(drag)pick(e);};
 w.onpointerup=w.onpointercancel=()=>{drag=false;};
 w.onkeydown=e=>{let[h,s]=rgb2hs(norm(hex2rgb(get())));
  if(e.key=='ArrowRight')h=(h+10)%360;else if(e.key=='ArrowLeft')h=(h+350)%360;
  else if(e.key=='ArrowUp')s=Math.min(1,s+.1);else if(e.key=='ArrowDown')s=Math.max(0,s-.1);else return;
  e.preventDefault();set(hsv2hex(h,s));};
}
function wheelDraw(id,size,rgb){
 const[h,s]=rgb2hs(rgb),r=size/2,m=$(id+'m');
 m.style.left=(r+s*r*Math.sin(h*Math.PI/180)-15)+'px';m.style.top=(r-s*r*Math.cos(h*Math.PI/180)-15)+'px';m.style.background=css(rgb);
 $(id).style.boxShadow='0 0 0 6px #0b0c0f,0 0 0 7px rgba(255,255,255,.09),0 0 40px '+rgba(rgb,.35);
}
wheelSetup('w1',240,()=>S.color,h=>{S.color=h;S.on=1;S.pd=0;send({color:h,on:1});draw();});
wheelSetup('w2',200,()=>S.c2,h=>{S.c2=h;S.c2auto=0;send({c2:h});draw();});

// ---- controls ----
$('pwr').onclick=()=>{S.on=S.on?0:1;send({on:S.on},1);draw();};
$('bri').oninput=e=>{S.bri=+e.target.value;S.on=1;send({bri:S.bri,on:1});draw();};
$('speed').oninput=e=>{S.speed=+e.target.value;send({speed:S.speed});draw();};
$('shade').oninput=e=>{S.shade=+e.target.value;send({shade:S.shade});draw();};
$('m1').onclick=()=>{S.c2auto=1;send({c2auto:1},1);draw();};
$('m0').onclick=()=>{S.c2auto=0;send({c2auto:0},1);draw();};
$('pdbtn').onclick=()=>{S.pd=S.pd?0:1;send({pd:S.pd},1);draw();};
[0,1,2,3].forEach(i=>{$('dc'+i).oninput=e=>{const h=e.target.value.slice(1);S.dc[i]=h;const p={['dc'+i]:h};
 if($('dlink').checked){const j=i^1;S.dc[j]=h;p['dc'+j]=h;}S.pd=1;send(p);draw();};});
$('dcc').oninput=e=>{S.colon=e.target.value.slice(1);S.pd=1;send({colon:S.colon});draw();};
['h24','lead','blink','ndon','afx','fdim'].forEach(k=>{$(k).onclick=()=>{S[k]=S[k]?0:1;send({[k]:S[k]},1);draw();};});
document.querySelectorAll('[data-tr]').forEach(b=>b.onclick=()=>{S.trans=+b.dataset.tr;send({trans:S.trans},1);draw();});
document.querySelectorAll('[data-off]').forEach(b=>b.onclick=()=>{S.offred=+b.dataset.off;send({offred:S.offred},1);draw();});
$('ndf').onchange=e=>{S.ndf=t2m(e.target.value);send({ndf:S.ndf},1);};
$('ndt').onchange=e=>{S.ndt=t2m(e.target.value);send({ndt:S.ndt},1);};
$('ndl').oninput=e=>{S.ndl=+e.target.value;$('ndlv').textContent=S.ndl+'%';send({ndl:S.ndl});};
document.querySelectorAll('[data-tm]').forEach(b=>b.onclick=()=>{S.timer=+b.dataset.tm;send({timer:S.timer},1);drawExtra();});
$('tflash').onclick=()=>send({flash:1},1);
const LOOKN=['Button 1','Button 2','Button 3','Button 4','Night'];
// each button: its learned trigger, plus "what the clock does" (editable anytime)
const MOPT='<option value="-1">Turn the clock off</option>'+MODES.map((m,j)=>'<option value="'+j+'">'+m[0]+'</option>').join('');
LOOKN.forEach((n,i)=>{const r=document.createElement('details');r.className='fold bslot';
 r.innerHTML='<summary><span class="sw" id="lksw'+i+'"></span><span style="flex:1;min-width:0"><b>'+n+'</b><br><span class="mut" id="lks'+i+'"></span></span><button class="bt" id="lk'+i+'">Learn</button></summary>'+
  '<div class="fbody">'+
  '<div class="lrow" style="border-top:0"><span>Mode</span><select class="in" id="lkm'+i+'" aria-label="'+n+' mode">'+MOPT+'</select></div>'+
  '<div class="lrow" id="lkcr'+i+'"><span>Color</span><input type="color" id="lkcol'+i+'" aria-label="'+n+' color"></div>'+
  '<div id="lkbr'+i+'"><div class="row"><label for="lkb'+i+'">Brightness</label><span class="num mut" id="lkbv'+i+'"></span></div><input type="range" min="1" max="100" id="lkb'+i+'"></div>'+
  '<div class="btns"><button class="bt" id="lku'+i+'">Copy the clock as it is</button><button class="bt pri" id="lkt'+i+'">Try it</button><button class="bt" id="lkc'+i+'">Forget remote</button></div></div>';
 $('looks').appendChild(r);
 const L=()=>S.lkd[i];
 $('lk'+i).addEventListener('click',e=>e.preventDefault(),true);
 $('lkc'+i).onclick=()=>{send({cleartrig:i},1);S.trig[i]=0;drawExtra();};
 $('lkm'+i).onchange=e=>{const v=+e.target.value;send({['lk'+i+'_mode']:v},1);if(v<0)L().on=0;else{L().on=1;L().mode=v;}L().v=1;drawExtra();};
 $('lkcol'+i).oninput=e=>{const h=e.target.value.slice(1);Object.assign(L(),{color:h,pd:0,v:1});send({['lk'+i+'_color']:h});drawExtra();};
 $('lkb'+i).oninput=e=>{L().bri=+e.target.value;L().v=1;$('lkbv'+i).textContent=L().bri+'%';send({['lk'+i+'_bri']:L().bri});drawExtra();};
 $('lku'+i).onclick=()=>{send({['lk'+i+'_cur']:1},1);Object.assign(L(),{v:1,on:S.on,mode:S.mode,bri:S.bri,color:S.color,pd:S.pd});drawExtra();};
 $('lkt'+i).onclick=()=>send({['lk'+i+'_apply']:1},1);
});
$('offact').onchange=e=>{S.offact=+e.target.value;send({offact:S.offact},1);};
$('onact').onchange=e=>{S.onact=+e.target.value;send({onact:S.onact},1);};
function fastPoll(){let n=0;const iv=setInterval(()=>{fetch('/state').then(r=>r.json()).then(st=>{online=true;apply(st);if(st.learn<0||++n>40)clearInterval(iv);}).catch(()=>{});},1000);}
$('rlock').onclick=()=>{S.rlock=S.rlock?0:1;send({lockremote:S.rlock},1);drawExtra();};
const WIZ=[['Ocean',1],['Romance',2],['Sunset',3],['Party',4],['Fireplace',5],['Cozy',6],['Forest',7],['Pastel colors',8],['Wake up',9],['Bedtime',10],['Warm white',11],['Daylight',12],['Cool white',13],['Night light',14],['Focus',15],['Relax',16],['True colors',17],['TV time',18],['Plant growth',19],['Spring',20],['Summer',21],['Fall',22],['Deep dive',23],['Jungle',24],['Mojito',25],['Club',26],['Christmas',27],['Halloween',28],['Candlelight',29],['Golden white',30],['Pulse',31],['Steampunk',32]];
const wizName=id=>(WIZ.find(w=>w[1]==id)||['Scene '+id])[0];
$('follow').onchange=e=>{S.follow=+e.target.value;send({follow:S.follow},1);};
document.querySelectorAll('[data-su]').forEach(b=>b.onclick=()=>{S.setup=+b.dataset.su;S.lamps=[];S.found=[];send({setup:S.setup},1);drawExtra();});
let rsub='btn';try{rsub=localStorage.getItem('rsub')||'btn';}catch(e){}
function showRsub(k){rsub=k;document.querySelectorAll('[data-rs]').forEach(b=>{b.classList.toggle('on',b.dataset.rs===k);b.setAttribute('aria-selected',b.dataset.rs===k);});
 document.querySelectorAll('.rsec').forEach(c=>c.hidden=c.id!=='rs-'+k);try{localStorage.setItem('rsub',k);}catch(e){}}
document.querySelectorAll('[data-rs]').forEach(b=>b.onclick=()=>showRsub(b.dataset.rs));showRsub(rsub);
$('monfold').addEventListener('toggle',()=>{if(!$('monfold').open&&monOn)$('monlive').click();});
$('aupd').onclick=()=>{S.aupd=S.aupd?0:1;send({aupd:S.aupd},1);drawExtra();};
$('updchk').onclick=()=>{S.upds='Checking...';send({updcheck:1},1);drawExtra();setTimeout(()=>fetch('/state').then(r=>r.json()).then(apply),5000);};
$('newlamp').onclick=()=>send({newlamp:1},1);
// ---- Remote monitor ----
let monOn=false,monAfter=0,monTimer=null,monRows=[];
function monDraw(){const el=$('monlog');el.textContent=monRows.length?monRows.join('\n'):'Nothing yet.';el.scrollTop=el.scrollHeight;}
function monPoll(){fetch('/remlog?after='+monAfter).then(r=>r.json()).then(d=>{if(d.n<monAfter)monAfter=0;
 d.e.forEach(e=>{const t=new Date(Date.now()-e.ago*1000);monRows.push(t.toLocaleTimeString()+'  '+e.t);});
 monAfter=d.n;if(monRows.length>200)monRows=monRows.slice(-200);if(d.e.length)monDraw();}).catch(()=>{});}
$('monlive').onclick=()=>{monOn=!monOn;$('monlive').textContent='Live: '+(monOn?'on':'off');$('monlive').classList.toggle('pri',monOn);
 clearInterval(monTimer);if(monOn){monPoll();monTimer=setInterval(monPoll,1000);}};
$('monclr').onclick=()=>{monRows=[];monDraw();};
$('scanbtn').onclick=()=>{S.scan=1;S.found=[];send({scan:1},1);drawExtra();setTimeout(()=>fetch('/state').then(r=>r.json()).then(apply),4000);};
const BTN={1:'On',2:'Off',3:'Night',8:'Dimmer',9:'Brighter',16:'1',17:'2',18:'3',19:'4'};
function fmtAgo(s){return s<60?s+'s ago':s<3600?Math.floor(s/60)+' min ago':Math.floor(s/3600)+' h ago';}

function drawExtra(){
 $('pdbtn').setAttribute('aria-pressed',!!S.pd);$('dcbox').style.opacity=S.pd?1:.4;
 $('pdhint').textContent=S.pd?'Each part uses its own color. Picking a main color switches back to one color.':'All digits use the main color. Turn on to color the hours, minutes and colon separately.';
 [0,1,2,3].forEach(i=>{if(document.activeElement!==$('dc'+i))$('dc'+i).value='#'+S.dc[i];});
 if(document.activeElement!==$('dcc'))$('dcc').value='#'+S.colon;
 ['h24','lead','blink','ndon','afx','fdim'].forEach(k=>$(k).setAttribute('aria-pressed',!!S[k]));
 document.querySelectorAll('[data-tr]').forEach(b=>b.classList.toggle('on',+b.dataset.tr===S.trans));
 document.querySelectorAll('[data-off]').forEach(b=>b.classList.toggle('on',+b.dataset.off===S.offred));
 if(document.activeElement!==$('ndf'))$('ndf').value=m2t(S.ndf);
 if(document.activeElement!==$('ndt'))$('ndt').value=m2t(S.ndt);
 if(document.activeElement!==$('ndl')){$('ndl').value=S.ndl;$('ndlv').textContent=S.ndl+'%';}
 $('tleft').textContent=S.timer>0?String(Math.floor(S.timer/60)).padStart(2,'0')+':'+String(S.timer%60).padStart(2,'0'):'--:--';
 LOOKN.forEach((n,i)=>{const learning=S.learn===i,b=$('lk'+i),L=S.lkd[i]||{},off=L.v&&!L.on;
  $('lks'+i).textContent=learning?(S.lstage?'Got it, finishing…':'Press it on your remote now…'):S.trig[i]?'Trigger learned ✓':'Trigger not learned yet';
  b.textContent=learning?'Cancel':S.trig[i]?'Re-learn':'Learn';b.classList.toggle('has',!!S.trig[i]);b.classList.toggle('pri',learning);
  b.onclick=learning?()=>{send({learn:-1},1);S.learn=-1;drawExtra();}:()=>{S.learn=i;S.lstage=0;S.lres=0;send({learn:i},1);drawExtra();fastPoll();};
  $('lkc'+i).disabled=!S.trig[i];
  const what=!L.v?'look not set':off?'clock off':(MODES[L.mode]||MODES[0])[0]+(L.pd?', digit colors':'')+' · '+L.bri+'%';
  if(!learning)$('lks'+i).textContent=(S.trig[i]?'Learned':'Not learned')+' · '+what;
  $('lksw'+i).style.background=!L.v||off?'transparent':'#'+(L.color||'ff3c00');
  if(document.activeElement!==$('lkm'+i))$('lkm'+i).value=off?-1:(L.mode||0);
  if(document.activeElement!==$('lkcol'+i))$('lkcol'+i).value='#'+(L.color||'ff3c00');
  if(document.activeElement!==$('lkb'+i)){$('lkb'+i).value=L.bri||50;$('lkbv'+i).textContent=(L.bri||50)+'%';}
  $('lkcr'+i).style.opacity=$('lkbr'+i).style.opacity=off?.35:1;});
 $('fwv').textContent=S.fw?String(S.fw).replace(/^(\d{4})(\d{2})(\d{2})(\d{2})$/,'$1-$2-$3 #$4'):'';
 $('aupd').setAttribute('aria-pressed',S.aupd?'true':'false');$('aupd').classList.toggle('on',!!S.aupd);
 $('upds').textContent=S.upds||'';
 $('fsum-onoff').textContent=['Nothing','Clock off','Night look'][S.offact]||'';
 $('fsum-esp').textContent=!S.espnow?'Off':S.rlock?'One remote':(S.rmac?'Heard '+S.rmac:'Nothing heard yet');
 if(document.activeElement!==$('offact'))$('offact').value=S.offact;
 if(document.activeElement!==$('onact'))$('onact').value=S.onact;
 $('learnmsg').textContent=S.lres==2?'The lamps didn\'t change within 30 seconds. If they were already showing that preset, press a different button first, then tap Learn again.':'';
 const heard=S.lamps.filter(l=>l.ago>=0&&l.ago<120).length;
 $('rstat').textContent=S.rbtn?'Last direct press: '+(BTN[S.rbtn]||'code '+S.rbtn):heard+' of '+S.lamps.length+' lamps connected ('+(['School','Home'][S.setup]||'')+')';
 $('rlockt').textContent=!S.espnow?'Listening is off':S.rlock?'Only listening to '+S.rmac:(S.rmac?'Last remote: '+S.rmac:'Nothing heard yet');
 $('rlock').textContent=S.rlock?'Any remote':'Only this remote';$('rlock').disabled=!S.rlock&&!S.rmac;
 document.querySelectorAll('[data-su]').forEach(b=>b.classList.toggle('on',+b.dataset.su===S.setup));
 const L=$('lamps'),lkey=S.setup+':'+S.lamps.map(l=>l.i).join(',');
 if(L.dataset.k!==lkey){L.dataset.k=lkey;L.innerHTML='';S.lamps.forEach(lp=>{const i=lp.i,r=document.createElement('div');r.className='lrow';
  r.style.flexWrap='wrap';r.style.rowGap='6px';
  r.innerHTML='<input class="in" id="lnm'+i+'" maxlength="20" style="flex:1;min-width:0;font-weight:600" aria-label="Lamp name">'+
   '<button class="bt" id="lbk'+i+'" aria-label="Blink this lamp">Blink</button><button class="bt" id="lrm'+i+'" aria-label="Remove lamp">×</button>'+
   '<div style="display:flex;align-items:center;gap:10px;width:100%"><input class="in num" id="lip'+i+'" style="width:150px" inputmode="decimal" placeholder="IP address" aria-label="Lamp IP address"><span class="mut" id="lh'+i+'" style="flex:1;min-width:0"></span></div>';L.appendChild(r);
  $('lbk'+i).onclick=()=>{const ip=$('lip'+i).value.trim();if(ip)send({blink:ip},1);};
  $('lnm'+i).onchange=e=>send({['ln'+i]:e.target.value.trim()},1);
  $('lip'+i).onchange=e=>send({['l'+i]:e.target.value.trim()},1);
  $('lrm'+i).onclick=()=>{if(confirm('Remove '+$('lnm'+i).value+' from the '+(['School','Home'][S.setup])+' setup?'))send({rmlamp:i},1);};});}
 S.lamps.forEach(lp=>{const i=lp.i;if(document.activeElement!==$('lnm'+i))$('lnm'+i).value=lp.name;if(document.activeElement!==$('lip'+i))$('lip'+i).value=lp.ip;
  $('lbk'+i).textContent=S.blink&&S.blink===lp.ip?'Blinking…':'Blink';$('lbk'+i).disabled=!lp.ip;
  $('lh'+i).textContent=(lp.ago<0?'not heard yet':'heard '+fmtAgo(lp.ago))+(lp.mac?' · '+lp.mac.toUpperCase().match(/../g).join(':'):'');});
 if(!S.lamps.length)L.innerHTML='<div class="mut" style="padding:8px 0">No lamps in this setup yet. Tap Find lamps or Add lamp.</div>',L.dataset.k='';
 $('newlamp').disabled=S.lamps.length>=6;$('scanbtn').disabled=!!S.scan;$('scanbtn').textContent=S.scan?'Searching…':'Find lamps';
 const F=$('found');F.innerHTML='';(S.found||[]).forEach(f=>{const r=document.createElement('div');r.className='lrow';
  r.innerHTML='<span>WiZ lamp '+f.ip+'<br><span class="mut">'+(f.mod||'')+' · '+f.mac.toUpperCase().match(/../g).join(':')+'</span></span><span class="btns" style="flex-wrap:nowrap"><button class="bt">Blink</button><button class="bt pri">Add</button></span>';
  const bs=r.querySelectorAll('button');bs[0].onclick=()=>send({blink:f.ip},1);bs[1].onclick=()=>send({addlamp:f.ip},1);F.appendChild(r);});
 if(!S.scan&&S.scanned&&!(S.found||[]).length)F.innerHTML='<div class="mut" style="padding:8px 0">No new lamps answered. On school Wi-Fi the search is blocked, so type the IP instead.</div>';
 const fo=$('follow'),fk=S.lamps.map(l=>l.i+l.name).join('|');if(fo.dataset.k!==fk){fo.dataset.k=fk;fo.innerHTML='<option value="-1">Off</option>'+S.lamps.map(l=>'<option value="'+l.i+'">'+l.name+'</option>').join('');}
 if(document.activeElement!==fo)fo.value=S.follow;
}

function status(){
 const g=S.google=='connected'?'Google Home connected':S.google=='offline'?'Google Home offline':'Google Home not set up';
 $('status').textContent=online?'Online · '+g:'Can\'t reach the clock';
 $('dot').style.background=online?(S.google=='offline'?'var(--warn)':'var(--good)'):'var(--bad)';
 $('dot').style.boxShadow='0 0 8px '+$('dot').style.background;
}
function draw(){
 const main=norm(hex2rgb(S.color)),mc=css(main),sec=second(main);
 const lum=(.299*main[0]+.587*main[1]+.114*main[2])/255,txt=lum>.6?'#121318':'#ffffff';
 document.documentElement.style.setProperty('--acc',mc);document.documentElement.style.setProperty('--acc-ink',txt);
 const p=$('pwr');p.setAttribute('aria-label',S.on?'Turn clock off':'Turn clock on');
 p.style.background=S.on?mc:'rgba(255,255,255,.05)';p.style.color=S.on?txt:'var(--mut)';p.style.boxShadow=S.on?'0 0 26px '+rgba(main,.5):'none';
 $('pmode').textContent=S.on?(MODES[S.mode]||MODES[0])[0]:(S.offred?'Off · dim red':'Off');$('pbri').textContent=S.bri+'%';$('briv').textContent=S.bri+'%';
 if(document.activeElement!==$('bri'))$('bri').value=S.bri;
 if(document.activeElement!==$('speed'))$('speed').value=S.speed;
 if(document.activeElement!==$('shade'))$('shade').value=S.shade;
 $('spl').textContent=S.speed<70?'Calm':S.speed<170?'Normal':'Fast';
 const cur=rgb2hex(main);document.querySelectorAll('#sw button').forEach(b=>b.classList.toggle('on',!S.pd&&b.dataset.c===cur));
 MODES.forEach((m,i)=>{const b=$('mo'+i),sel=S.mode==i,ic=b.firstChild;
  b.style.background=sel?rgba(main,.14):'';b.style.borderColor=sel?mc:'transparent';b.setAttribute('aria-pressed',sel);
  ic.style.background=sel?mc:'';ic.style.color=sel?txt:'';});
 const two=S.mode==3||S.mode==4;
 $('c2card').style.opacity=two?1:.6;$('c2hint').textContent=two?'Used by '+MODES[S.mode][0]:'Used by the two-color modes';
 $('c2sq').style.background='linear-gradient(135deg,'+mc+' 0 50%,'+css(sec)+' 50% 100%)';
 $('m1').classList.toggle('on',!!S.c2auto);$('m0').classList.toggle('on',!S.c2auto);
 $('shadebox').style.display=S.c2auto?'flex':'none';$('w2box').style.display=S.c2auto?'none':'flex';
 $('shade').style.background='linear-gradient(90deg,'+css(main.map(v=>v*55/255))+','+mc+' 46%,'+css(main.map(v=>v+(255-v)*230/255))+')';
 wheelDraw('w1',240,main);wheelDraw('w2',200,norm(hex2rgb(S.c2)));
 $('mac').textContent=S.mac;$('ip').textContent=S.ip;
 status();preview();drawExtra();
}
draw();fit();
fetch('/state').then(r=>r.json()).then(apply).catch(()=>{online=false;status();});
setInterval(preview,60);
setInterval(poll,4000);
setInterval(()=>{if(S.timer>0){S.timer--;drawExtra();}},1000);
</script></body></html>
)HTML";

void sendState() {
  String j; j.reserve(1800);
  char b[160];
  const char* google = !sinricEnabled() ? "none" : (sinricOnline ? "connected" : "offline");
  auto hex = [](uint32_t v) { char h[9]; snprintf(h, sizeof(h), "\"%06lx\"", (unsigned long)(v & 0xFFFFFF)); return String(h); };
  auto pal = [&](const uint32_t* p, uint8_t n) { String s = "["; for (uint8_t i = 0; i < n; i++) { if (i) s += ','; s += hex(p[i]); } return s + "]"; };
  uint32_t now = millis();

  snprintf(b, sizeof(b), "{\"on\":%d,\"color\":\"%02x%02x%02x\",\"bri\":%u,\"mode\":%u,\"speed\":%u,",
           lightOn ? 1 : 0, mainColor.r, mainColor.g, mainColor.b, brightnessPct, displayMode, effectSpeed);
  j += b;
  j += "\"c2\":" + hex(color2) + ",\"c2auto\":" + String(color2Auto ? 1 : 0) + ",\"shade\":" + String(shadeAmount) + ",";
  j += "\"mac\":\"" + String(macAddress()) + "\",\"ip\":\"" + WiFi.localIP().toString() + "\",\"google\":\"" + google + "\",";
  j += "\"pd\":" + String(perDigit ? 1 : 0) + ",\"dc\":" + pal(digitColor, 4) + ",\"colon\":" + hex(colonColor) + ",";
  snprintf(b, sizeof(b), "\"h24\":%d,\"lead\":%d,\"blink\":%d,\"ndon\":%d,\"ndf\":%u,\"ndt\":%u,\"ndl\":%u,\"trans\":%u,\"afx\":%d,",
           use24h, leadZero, blinkColon, nightDimOn, nightFrom, nightTo, nightLevel, transStyle, alarmFx);
  j += b;
  uint32_t te = timerEndMs;
  j += "\"offred\":" + String(offDimRed ? 1 : 0) + ",";
  j += "\"timer\":" + String(te && (int32_t)(te - now) > 0 ? (te - now + 999) / 1000 : 0) + ",";
  j += "\"dpal\":" + pal(dynPal, dynN) + ",\"dgrad\":" + String(dynGrad) + ",\"dloop\":" + String(dynLoop) + ",\"dspeed\":" + String(dynSpeed) + ",";
  j += "\"mpal\":" + pal(musicPal, musicN) + ",";
  j += "\"setup\":" + String(activeSetup) + ",\"lamps\":[";
  bool firstLamp = true;
  for (uint8_t i = 0; i < MAX_LAMPS; i++) {
    if (!lampUsed(i)) continue;
    if (!firstLamp) j += ',';
    firstLamp = false;
    long ago = lampHeardMs[i] ? (long)((now - lampHeardMs[i]) / 1000) : -1;
    j += "{\"i\":" + String(i) + ",\"name\":\"" + lampName[i] + "\",\"ip\":\"" + lampIp[i] + "\",\"mac\":\"" + lampMac[i] +
         "\",\"ago\":" + String(ago) + ",\"scene\":" + String(lampScene[i]) + "}";
  }
  j += "],\"blink\":\"" + blinkIp + "\",\"scan\":" + String(scanUntil && !scanQuiet ? 1 : 0) + ",\"found\":[";
  bool firstFound = true;
  for (uint8_t f = 0; f < foundN; f++) {
    bool known = false;
    for (uint8_t i = 0; i < MAX_LAMPS; i++) if (lampUsed(i) && (lampIp[i] == found[f].ip || (lampMac[i].length() && lampMac[i] == found[f].mac))) known = true;
    if (known) continue;
    if (!firstFound) j += ',';
    firstFound = false;
    j += "{\"ip\":\"" + found[f].ip + "\",\"mac\":\"" + found[f].mac + "\",\"mod\":\"" + found[f].module + "\"}";
  }
  j += "],\"follow\":" + String(followLamp) + ",\"looks\":[";
  for (uint8_t i = 0; i < 5; i++) { if (i) j += ','; j += btnLooks[i].valid ? '1' : '0'; }
  j += "],\"trig\":[";
  for (uint8_t i = 0; i < 5; i++) { if (i) j += ','; j += triggers[i].valid ? '1' : '0'; }
  j += "],\"learn\":" + String(learnSlot) + ",\"lstage\":" + String(learnCloseAt ? 1 : 0) + ",\"lres\":" + String(learnResult) +
       ",\"offact\":" + String(offAct) + ",\"onact\":" + String(onAct) + ",\"fdim\":" + String(followDim ? 1 : 0);
  j += ",\"lkd\":[";
  for (uint8_t i = 0; i < 5; i++) {
    const Look& L = btnLooks[i];
    if (i) j += ',';
    j += "{\"v\":" + String(L.valid) + ",\"on\":" + String(L.on) + ",\"mode\":" + String(L.mode) + ",\"bri\":" + String(L.bri) +
         ",\"speed\":" + String(L.speed) + ",\"color\":" + hex(L.color) + ",\"pd\":" + String(L.perDigit) + "}";
  }
  j += "]";
  j += ",\"scenes\":[";
  bool first = true;
  for (uint8_t i = 0; i < MAX_SCENE_LOOKS; i++) if (sceneLooks[i].look.valid) { if (!first) j += ','; j += String(sceneLooks[i].sceneId); first = false; }
  j += "],";
  char rm[18];
  const volatile uint8_t* src = remoteLocked ? (const volatile uint8_t*)remoteMac : lastRemoteMac;
  bool anyMac = false; for (uint8_t i = 0; i < 6; i++) if (src[i]) anyMac = true;
  if (anyMac) snprintf(rm, sizeof(rm), "%02X:%02X:%02X:%02X:%02X:%02X", src[0], src[1], src[2], src[3], src[4], src[5]); else rm[0] = 0;
  j += "\"rbtn\":" + String(lastBtn) + ",\"rago\":" + String(lastBtnMs ? (long)((now - lastBtnMs) / 1000) : -1L) +
       ",\"rmac\":\"" + String(rm) + "\",\"rlock\":" + String(remoteLocked ? 1 : 0) + ",\"espnow\":" + String(espNowOk ? 1 : 0) +
       ",\"fw\":" + String(FW_VERSION) + ",\"fwl\":" + String(latestVersion) + ",\"aupd\":" + String(autoUpdate ? 1 : 0) +
       ",\"upds\":\"" + updStatus + "\"}";
  server.send(200, "application/json", j);
}

// Remote monitor log as JSON. ?after=N returns only entries newer than N.
void sendRemoteLog() {
  uint32_t after = server.hasArg("after") ? strtoul(server.arg("after").c_str(), nullptr, 10) : 0;
  uint32_t first = monCount > MON_N ? monCount - MON_N : 0;
  if (after > first) first = after;
  if (first > monCount) first = monCount;
  uint32_t now = millis();
  String j = "{\"n\":" + String(monCount) + ",\"e\":[";
  for (uint32_t k = first; k < monCount; k++) {
    const MonEntry& e = monLog[k % MON_N];
    if (k > first) j += ',';
    String t = e.text; t.replace("\\", "\\\\"); t.replace("\"", "\\\"");
    j += "{\"ago\":" + String((now - e.ms) / 1000) + ",\"t\":\"" + t + "\"}";
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void handleSet() {
  for (int i = 0; i < server.args(); i++) applySetting(server.argName(i), server.arg(i));
  markSave();
  lastLocalChange = millis();
  sendState();
}

// ---------- Wi-Fi updates (/update) ----------

const char UPDATE_PAGE[] = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Update LED Clock</title>
<style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;padding:20px;max-width:480px}
button{padding:14px 20px;border:0;border-radius:10px;background:#e8640c;color:#fff;font-size:16px}
#bar{height:14px;background:#2a2a2a;border-radius:7px;margin:16px 0;overflow:hidden}
#fill{height:100%;width:0;background:#e8640c}p{color:#aaa}</style></head><body>
<h1>Update LED Clock</h1>
<p>Arduino IDE: Sketch &gt; Export Compiled Binary, then pick <b>led_clock_sinric.ino.bin</b>
from the sketch's build folder.</p>
<input type="file" id="f" accept=".bin"><br><br>
<button onclick="go()">Upload</button>
<div id="bar"><div id="fill"></div></div><p id="msg"></p>
<script>
function go(){const f=document.getElementById('f').files[0];const msg=document.getElementById('msg');
 if(!f){msg.textContent='Pick the .bin file first.';return;}
 if(!/\.bin$/i.test(f.name)||/bootloader|partitions|merged/i.test(f.name)){msg.textContent='Use led_clock_sinric.ino.bin (not the bootloader/partitions file).';return;}
 const x=new XMLHttpRequest();const d=new FormData();d.append('update',f,f.name);
 x.upload.onprogress=e=>{if(e.lengthComputable)document.getElementById('fill').style.width=(e.loaded/e.total*100)+'%';};
 x.onload=()=>{msg.textContent=x.responseText;};
 x.onerror=()=>{msg.textContent='Upload failed - check the clock is on the same Wi-Fi.';};
 x.open('POST','/update');x.send(d);msg.textContent='Uploading... keep this page open.';}
</script></body></html>)HTML";

bool updateAllowed = false;
bool updateOk = false;
String updateError;

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateAllowed = server.authenticate("clock", updPass.c_str());
    updateOk = false;
    updateError = "";
    if (!updateAllowed) return;
    Serial.printf("Wi-Fi update: receiving %s\n", up.filename.c_str());
    renderPaused = true;
    delay(60);
    showStatus(MASK_BLANK, MASK_U, MASK_P, MASK_BLANK);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();
    if (updateAllowed && updateError.length() == 0 &&
        Update.write(up.buf, up.currentSize) != up.currentSize)
      updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (updateAllowed && updateError.length() == 0) {
      if (Update.end(true)) updateOk = true;
      else updateError = Update.errorString();
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (updateAllowed) { Update.abort(); updateError = "upload interrupted"; }
  }
}

void handleUpdateDone() {
  if (!updateAllowed) { server.requestAuthentication(); return; }
  if (updateOk) {
    server.send(200, "text/plain", "Update installed - the clock is restarting. Give it about 20 seconds.");
    Serial.println("Wi-Fi update installed, restarting");
    delay(500);
    restartClock("Wi-Fi update installed");
  } else {
    server.send(500, "text/plain", String("Update failed: " + updateError + ". The old code is still running.").c_str());
    Serial.printf("Wi-Fi update failed: %s\n", updateError.c_str());
    renderPaused = false;
  }
}

// ---------- pairing with the Light Deck hub (/link, same login as /update) ----------
void handleLinkPage() {
  if (!server.authenticate("clock", updPass.c_str())) return server.requestAuthentication();
  String msg;
  if (server.method() == HTTP_POST) {
    String code = server.arg("code"); code.trim();
    if (server.hasArg("forget")) {
      linkMqStop();
      for (const char* k : {"lkhost", "lkport", "lkuser", "lkpass", "lkhub", "lkhubip", "lkpub", "lkkey"}) prefs.remove(k);
      loadLink(); msg = "Unpaired.";
    } else {
      size_t n = 0; std::vector<uint8_t> raw(code.length() + 4); JsonDocument d; uint8_t k[32]; IPAddress a;
      bool ok = code.length() > 40 && code.length() < 1500 &&
                mbedtls_base64_decode(raw.data(), raw.size() - 1, &n, (const unsigned char*)code.c_str(), code.length()) == 0 &&
                deserializeJson(d, (const char*)raw.data(), n) == DeserializationError::Ok &&
                hexToKey(d["k"] | "", k) && strlen(d["h"] | "") && strlen(d["id"] | "") && a.fromString(d["hip"] | "");
      if (!ok) msg = "That code isn't complete. Copy it again from Light Deck > Settings.";
      else {
        linkMqStop();
        prefs.putString("lkhost", d["h"] | ""); prefs.putUShort("lkport", d["o"] | 8883);
        prefs.putString("lkuser", d["u"] | ""); prefs.putString("lkpass", d["p"] | "");
        prefs.putString("lkhub", d["id"] | ""); prefs.putString("lkhubip", d["hip"] | "");
        prefs.putString("lkkey", d["k"] | ""); prefs.remove("lkpub");
        loadLink(); linkHubT = 0; linkWait = 60000; linkNextTry = millis() + 2000;
        msg = "Paired. Reload this page in 30 seconds to see the check-in result.";
      }
    }
  }
  String h = "<!DOCTYPE html><html><head><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Link to Light Deck</title>"
             "<style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;padding:20px;max-width:480px}textarea{width:100%;height:110px;box-sizing:border-box;background:#1c1c1c;color:#eee;border:1px solid #444;border-radius:8px}"
             "button{padding:14px 20px;border:0;border-radius:10px;background:#e8640c;color:#fff;font-size:16px;margin:10px 8px 0 0}p{color:#aaa}a{color:#e8a06c}</style></head><body><h1>Link to Light Deck</h1><p>";
  h += msg.length() ? msg : String("On the hub's own page: Settings > Connect the clock > copy the code, then paste it here.");
  h += "</p><form method=\"POST\" action=\"/link\"><textarea name=\"code\" aria-label=\"Clock code\"></textarea><button>Pair</button><button name=\"forget\" value=\"1\">Unpair</button></form><p>";
  h += linkDiag().substring(3) + "</p><a href=\"/link\">Refresh</a> &nbsp; <a href=\"/\">Back to the clock</a></body></html>";
  server.send(200, "text/html", h);
}

void startWebServer() {
  server.on("/link", HTTP_GET, handleLinkPage);
  server.on("/link", HTTP_POST, handleLinkPage);
  server.on("/", []() { server.send(200, "text/html", PAGE); });
  server.on("/state", sendState);
  server.on("/set", handleSet);
  server.on("/remlog", sendRemoteLog);
  server.on("/diag", []() { server.send(200, "text/plain", diagText()); });
  server.on("/update", HTTP_GET, []() {
    if (!server.authenticate("clock", updPass.c_str())) return server.requestAuthentication();
    server.send(200, "text/html", UPDATE_PAGE);
  });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.begin();
  Serial.printf("Control page: http://%s\n", WiFi.localIP().toString().c_str());
}

// ---------- Wi-Fi ----------

void startWiFi(bool forcePortal) {
  static char macHtml[200];
  snprintf(macHtml, sizeof(macHtml),
           "<p style='font-size:1.1em'>Clock MAC address:<br><b>%s</b></p>"
           "<p>Register this first if your network requires it.</p>", macAddress());
  WiFiManagerParameter macInfo(macHtml);

  WiFiManager wm;
  wm.addParameter(&macInfo);
  wm.setConnectTimeout(30);
  wm.setConfigPortalTimeout(300);
  wm.setAPCallback([](WiFiManager*) {
    Serial.printf("Wi-Fi setup open: join \"%s\" (password \"%s\") on your phone\n", PORTAL_NAME, PORTAL_PASS);
    Serial.printf("Clock MAC address: %s\n", macAddress());
    showStatus(MASK_BLANK, MASK_A, MASK_P, MASK_BLANK);
  });

  showStatus(MASK_DASH, MASK_DASH, MASK_DASH, MASK_DASH);

  if (!forcePortal && wm.getWiFiIsSaved()) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin();
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
    if (WiFi.status() == WL_CONNECTED)
      Serial.printf("Wi-Fi connected, IP: %s\n", WiFi.localIP().toString().c_str());
    else
      Serial.println("Wi-Fi not available yet - will keep trying in the background");
    return;
  }

  bool ok = forcePortal ? wm.startConfigPortal(PORTAL_NAME, PORTAL_PASS)
                        : wm.autoConnect(PORTAL_NAME, PORTAL_PASS);

  if (!ok || forcePortal) {
    delay(500);
    ESP.restart();
  }
  Serial.printf("Wi-Fi connected, IP: %s\n", WiFi.localIP().toString().c_str());
}

// ---------- button ----------

void checkButton() {
  static uint32_t pressedAt = 0;
  bool down = digitalRead(BUTTON_PIN) == LOW;

  if (down) {
    if (pressedAt == 0) pressedAt = millis();
  } else if (pressedAt != 0) {
    uint32_t held = millis() - pressedAt;
    pressedAt = 0;
    if (held >= 30 && held < 1000) {
      startIpScroll();
    } else if (held >= 2000 && held <= 8000) {
      Serial.println("Opening Wi-Fi setup...");
      server.stop();
      renderPaused = true;
      delay(60);
      esp_task_wdt_delete(NULL);
      startWiFi(true);
    }
  }
}

// ---------- reliability helpers ----------

const char* resetReasonText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:  return "power on (plugged in)";
    case ESP_RST_SW:       return "restarted itself (Wi-Fi/Google Home recovery or setup)";
    case ESP_RST_PANIC:    return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog (it froze and recovered)";
    case ESP_RST_BROWNOUT: return "brownout (power dipped - check the 5 V supply)";
    default:               return "other";
  }
}

void restartClock(const char* why) {
  Serial.printf("Restarting: %s\n", why);
  prefs.putString("lastwhy", why);
  delay(300);
  ESP.restart();
}

void onWiFiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    wifiDisconnects++;
    lastDisconnectReason = info.wifi_sta_disconnected.reason;
  }
}

void networkWatchdog() {
  static uint32_t wifiDownSince = 0, lastKick = 0;
  static bool wasConnected = true;
  uint32_t now = millis();
  bool connected = WiFi.status() == WL_CONNECTED;

  if (connected) {
    if (!wasConnected)
      Serial.printf("Wi-Fi back, IP: %s\n", WiFi.localIP().toString().c_str());
    wifiDownSince = 0;
  } else {
    if (wasConnected) {
      wifiDownSince = lastKick = now;
      Serial.printf("Wi-Fi lost (reason %u) - reconnecting\n", lastDisconnectReason);
    }
    if (now - lastKick > WIFI_RETRY_MS) {
      lastKick = now;
      Serial.println("Wi-Fi still down - restarting the Wi-Fi connection");
      WiFi.disconnect();
      WiFi.begin();
    }
    if (now - wifiDownSince > WIFI_RESTART_MS) restartClock("Wi-Fi down too long");
  }
  wasConnected = connected;

  if (sinricEnabled() && connected && !sinricOnline &&
      now - sinricOfflineSince > SINRIC_RESTART_MS)
    restartClock("Google Home unreachable too long");

  if (ESP.getFreeHeap() < LOW_HEAP_RESTART) restartClock("memory running low");
}

String uptimeText() {
  uint32_t s = millis() / 1000;
  char b[32];
  snprintf(b, sizeof(b), "%lud %luh %lum", (unsigned long)(s / 86400),
           (unsigned long)(s / 3600 % 24), (unsigned long)(s / 60 % 60));
  return String(b);
}

String diagText() {
  uint32_t fps = (millis() - lastFrameMs < 2000) ? displayFps : 0;
  char b[520];
  snprintf(b, sizeof(b),
           "up %s | memory %lu KB free (lowest %lu KB) | Wi-Fi %s %d dBm ch %d, %lu drops (last reason %u) | "
           "Google Home %s | display %lu fps | slowest loop %lu ms (ever %lu ms) | WiZ remote listen %s, last press %s | last restart: %s",
           uptimeText().c_str(),
           (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getMinFreeHeap() / 1024),
           WiFi.status() == WL_CONNECTED ? "connected" : "DOWN", (int)WiFi.RSSI(), (int)WiFi.channel(),
           (unsigned long)wifiDisconnects, lastDisconnectReason,
           !sinricEnabled() ? "not set up" : (sinricOnline ? "connected" : "OFFLINE"),
           (unsigned long)fps, (unsigned long)slowestLoopMs, (unsigned long)slowestLoopEver,
           espNowOk ? "on" : "off", lastBtn ? remoteButtonName(lastBtn) : "none", bootReason);
  return String(b) + linkDiag();
}

void heartbeat() {
  static uint32_t last = 0;
  if (millis() - last < 60000) return;
  last = millis();
  Serial.println(diagText().c_str());
  slowestLoopMs = 0;
}

// ---------- LED drawing (runs in its own task) ----------

void renderFrame() {
  if (renderPaused) return;
  uint32_t now = millis();

  FastLED.clear();

  if (scrolling) {
    FastLED.setBrightness(60);
    scrolling = drawIpScroll();
    FastLED.show();
    return;
  }

  // timer finished -> flash
  uint32_t te = timerEndMs;
  if (te && (int32_t)(now - te) >= 0) { timerEndMs = 0; te = 0; if (alarmFx) flashUntil = now + 4000; }
  uint32_t fu = flashUntil;
  bool flashing = fu && (int32_t)(fu - now) > 0;
  if (!flashing && fu) flashUntil = 0;

  // off: either dark, or the time in dim red
  bool offRed = (!lightOn || brightnessPct == 0) && !flashing;
  if (offRed && !offDimRed) {
    FastLED.show();
    return;
  }

  struct tm t;
  bool haveTime = getLocalTime(&t, 0);

  // brightness, with night dim
  uint8_t pct = brightnessPct;
  if (haveTime && nightDimOn) {
    uint16_t m = t.tm_hour * 60 + t.tm_min;
    bool night = nightFrom <= nightTo ? (m >= nightFrom && m < nightTo) : (m >= nightFrom || m < nightTo);
    if (night && pct > nightLevel) pct = nightLevel;
  }
  if (flashing && pct < 60) pct = 60;
  // dim red sets the LED level directly (full brightness scale, so FastLED doesn't dither it)
  FastLED.setBrightness(offRed ? 255 : map(pct, 0, 100, 0, 255));

  // what to show: timer countdown, dashes (no time yet), or the time
  uint8_t ch[4];
  bool colonOn = false, special = false;
  if (te && alarmFx) {
    uint32_t rem = (te - now + 999) / 1000;
    uint32_t mm = rem / 60; if (mm > 99) mm = 99;
    uint32_t ss = rem % 60;
    ch[0] = mm / 10; ch[1] = mm % 10; ch[2] = ss / 10; ch[3] = ss % 10;
    colonOn = true; special = true;
  } else if (!haveTime) {
    for (uint8_t d = 0; d < 4; d++) ch[d] = CHAR_DASH;
  } else {
    int hour = t.tm_hour;
    if (!use24h) { hour %= 12; if (hour == 0) hour = 12; }
    ch[0] = hour / 10; ch[1] = hour % 10; ch[2] = t.tm_min / 10; ch[3] = t.tm_min % 10;
    if (ch[0] == 0 && !leadZero) ch[0] = CHAR_BLANK;
    colonOn = !blinkColon || (t.tm_sec % 2 == 0);
  }

  // minute-change animation bookkeeping
  static uint8_t shown[4] = {254, 254, 254, 254}, fromCh[4];
  static uint32_t transStart = 0;
  if (memcmp(ch, shown, 4) != 0) {
    if (shown[0] != 254 && transStyle && !special && haveTime) { memcpy(fromCh, shown, 4); transStart = now | 1; }
    else transStart = 0;
    memcpy(shown, ch, 4);
  }
  float p = 1;
  if (transStart) { p = (now - transStart) / (float)TRANS_MS; if (p >= 1) { p = 1; transStart = 0; } }

  pathLen = 0;
  for (uint8_t d = 0; d < NUM_DIGITS; d++) {
    digPathStart[d] = pathLen;
    drawDigitPath(d, ch[d], MARK);
    digPathLen[d] = pathLen - digPathStart[d];
    if (d == 1) drawColonPath(colonOn, MARK);
  }

  if (offRed) {
    for (uint16_t k = 0; k < pathLen; k++)
      if (leds[pathLeds[k]]) leds[pathLeds[k]] = CRGB(OFF_RED_LEVEL, 0, 0);
  } else if (flashing) {                            // timer/alarm done: blink in the clock's own colors
    if ((now / 250) % 2) FastLED.clear();
    else for (uint16_t k = 0; k < pathLen; k++)
      if (leds[pathLeds[k]]) leds[pathLeds[k]] = baseFor(pathDigit[k]);
  } else {
    applyEffect();                                  // the countdown uses the clock's colors and animation too
    if (!special && transStart && p < 1) applyTransition(ch, fromCh, p);
  }

  FastLED.show();
  frameCount++;
  lastFrameMs = millis();
  static uint32_t winStart = 0, winFrames = 0;
  winFrames++;
  if (millis() - winStart >= 1000) { displayFps = winFrames; winFrames = 0; winStart = millis(); }
}

void renderTask(void*) {
  esp_task_wdt_add(NULL);
  for (;;) {
    renderFrame();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void startWatchdog() {
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WATCHDOG_SECONDS * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
  esp_task_wdt_add(NULL);
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("LED clock firmware %lu\n", (unsigned long)FW_VERSION);
  loadSecrets();
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  for (uint8_t i = 0; i < 7; i++) segPos[SEGMENT_ORDER[i]] = i;
  computeSegmentDirections();
  memset(btnLooks, 0, sizeof(btnLooks));
  memset(sceneLooks, 0, sizeof(sceneLooks));
  memset(triggers, 0, sizeof(triggers));

  FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(SUPPLY_VOLTS, SUPPLY_MILLIAMPS);
  FastLED.clear(true);
  Serial.printf("Total LEDs: %u\n", NUM_LEDS);
  Serial.printf("Wi-Fi MAC address: %s\n", macAddress());

  if (WIRING_TEST) {
    FastLED.setBrightness(80);
    return;
  }

  prefs.begin("clock2", false);
  loadSettings();
  loadLink();

  static char why[120];
  esp_reset_reason_t rr = esp_reset_reason();
  String detail = prefs.getString("lastwhy", "");
  prefs.putString("lastwhy", "");
  snprintf(why, sizeof(why), "%s%s%s", resetReasonText(rr),
           (rr == ESP_RST_SW && detail.length()) ? ": " : "",
           (rr == ESP_RST_SW && detail.length()) ? detail.c_str() : "");
  bootReason = why;
  Serial.printf("Last restart: %s\n", bootReason);

  WiFi.onEvent(onWiFiEvent);
  startWiFi(false);
  WiFi.setSleep(false);                 // no Wi-Fi power save: faster replies, and remote presses aren't missed
  configTzTime(TZ_INFO, NTP_SERVER);
  installPendingUpdate();               // a waiting update installs here (most free memory)
  startWebServer();
  panelUdp.begin(PANEL_PORT);
  lampUdp.begin(LAMP_PUSH_PORT);
  startEspNow();
  Serial.printf("Light panel / hub: use %s as the Clock's IP\n", WiFi.localIP().toString().c_str());
  startSinric();

  startArduinoOta();
  startWatchdog();
  xTaskCreatePinnedToCore(renderTask, "leds", 6144, nullptr, 2, nullptr, 1);
}

// ---------- Arduino IDE network uploads (ArduinoOTA) ----------
// Shows up in the IDE as Tools > Port > Network ports > "led-clock" on networks that allow
// discovery (home). Same password as the /update page. Also makes http://led-clock.local work.
// ---------- Automatic updates from GitHub ----------

// How it installs: when a newer version is found, the clock saves a note and restarts, then
// downloads and installs it first thing at startup, before Google Home, the remote listener and
// the display start (that's when it has the most free memory for the secure download).
// Automatic installs wait for 3-5 AM so you don't see the restart; "Check now" installs right away.
// If the same version fails 3 times, automatic installs skip it (Check now still tries).
const uint8_t AUTO_INSTALL_FROM_HOUR = 3, AUTO_INSTALL_TO_HOUR = 5;

bool inInstallWindow() {
  struct tm t;
  if (!getLocalTime(&t, 50)) return false;
  return t.tm_hour >= AUTO_INSTALL_FROM_HOUR && t.tm_hour < AUTO_INSTALL_TO_HOUR;
}

uint8_t installTries(uint32_t ver) { return prefs.getUInt("upd_tv", 0) == ver ? prefs.getUChar("upd_tn", 0) : 0; }

void scheduleInstall(bool manual) {
  Serial.printf("Update %lu found: restarting to install it\n", (unsigned long)latestVersion);
  saveSettings();
  prefs.putUInt("upd_pend", latestVersion);
  prefs.putBool("upd_man", manual);
  prefs.putString("lastwhy", "installing update " + String(latestVersion));
  if (manual) { renderPaused = true; delay(60); showStatus(MASK_BLANK, MASK_U, MASK_P, MASK_BLANK); }
  delay(300);
  ESP.restart();
}

// Only reads version.txt (small); never downloads the firmware here
void checkForUpdate(bool manual) {
  if (WiFi.status() != WL_CONNECTED) { updStatus = "No Wi-Fi"; return; }
  uint32_t found = 0;
  int code = -1;
  {
    NetworkClientSecure client;
    client.setCACertBundle(crtBundleStart, crtBundleEnd - crtBundleStart);
    HTTPClient http;
    http.setTimeout(8000);
    if (http.begin(client, FW_VERSION_URL)) {
      esp_task_wdt_reset();
      code = http.GET();
      if (code == 200) { String b = http.getString(); b.trim(); found = strtoul(b.c_str(), nullptr, 10); }
      http.end();
    }
    esp_task_wdt_reset();
  }
  if (code != 200) { updStatus = "Check failed (" + (code < 0 ? HTTPClient::errorToString(code) : "HTTP " + String(code)) + ")"; Serial.println("Update check: " + updStatus); return; }
  if (!found) { updStatus = "Check failed (bad version file)"; return; }
  latestVersion = found;
  if (latestVersion <= FW_VERSION) { updStatus = "Up to date"; Serial.printf("Update check: up to date (%lu)\n", (unsigned long)FW_VERSION); return; }
  if (manual) { scheduleInstall(true); return; }
  if (!autoUpdate) { updStatus = "Version " + String(latestVersion) + " available"; return; }
  if (installTries(latestVersion) >= 3) { updStatus = "Version " + String(latestVersion) + " failed 3 times; tap Check now to retry"; return; }
  if (inInstallWindow()) { scheduleInstall(false); return; }
  updStatus = "Version " + String(latestVersion) + " installs tonight (3-5 AM)";
}

void updateTick() {
  uint32_t now = millis();
  // every 6 h (first 3 min after start); while an update is waiting, look every 20 min for the 3-5 AM window
  uint32_t every = (latestVersion > FW_VERSION && autoUpdate) ? 20UL * 60000UL : 6UL * 3600000UL;
  bool due = lastUpdCheckMs ? now - lastUpdCheckMs > every : now > 180000UL;
  if (!updCheckNow && !due) return;
  bool manual = updCheckNow;
  updCheckNow = false;
  lastUpdCheckMs = now ? now : 1;
  if (manual || autoUpdate) checkForUpdate(manual);
}

// Called early in setup(), right after Wi-Fi connects
void installPendingUpdate() {
  uint32_t ver = prefs.getUInt("upd_pend", 0);
  if (!ver) return;
  bool manual = prefs.getBool("upd_man", false);
  prefs.remove("upd_pend");                         // cleared first, so a problem can't make it loop
  if (ver <= FW_VERSION) { updStatus = "Updated to " + String(FW_VERSION); return; }
  uint8_t tries = installTries(ver) + 1;
  prefs.putUInt("upd_tv", ver); prefs.putUChar("upd_tn", tries);
  if (manual) showStatus(MASK_BLANK, MASK_U, MASK_P, MASK_BLANK);
  for (int i = 0; i < 200 && WiFi.status() != WL_CONNECTED; i++) delay(100);   // up to 20 s
  if (WiFi.status() != WL_CONNECTED) { updStatus = "Install skipped: no Wi-Fi"; FastLED.clear(true); return; }
  for (int i = 0; i < 150 && time(nullptr) < 1700000000; i++) delay(100);      // the HTTPS check needs the real date
  Serial.printf("Update: installing %lu (try %u, %u KB free, largest block %u KB)\n", (unsigned long)ver, tries,
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  NetworkClientSecure bin;
  bin.setCACertBundle(crtBundleStart, crtBundleEnd - crtBundleStart);
  httpUpdate.rebootOnUpdate(true);
  httpUpdate.onProgress([](int done, int total) { esp_task_wdt_reset(); });
  t_httpUpdate_return r = httpUpdate.update(bin, FW_BIN_URL);
  (void)r;                                           // success restarts the clock; only failures get here
  updStatus = "Install failed (try " + String(tries) + "): " + httpUpdate.getLastErrorString();
  Serial.println("Update: " + updStatus + " (old code keeps running)");
  FastLED.clear(true);
}

void startArduinoOta() {
  ArduinoOTA.setHostname("led-clock");
  ArduinoOTA.setPassword(updPass.c_str());
  ArduinoOTA.onStart([]() {
    Serial.println("Arduino IDE update: receiving");
    renderPaused = true;
    delay(60);
    showStatus(MASK_BLANK, MASK_U, MASK_P, MASK_BLANK);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) { esp_task_wdt_reset(); });
  ArduinoOTA.onEnd([]() { Serial.println("Arduino IDE update: done, restarting"); });
  ArduinoOTA.onError([](ota_error_t e) {
    Serial.printf("Arduino IDE update failed (error %u), old code keeps running\n", (unsigned)e);
    renderPaused = false;
  });
  ArduinoOTA.begin();
  MDNS.addService("http", "tcp", 80);
  Serial.println("Arduino IDE network upload ready: port \"led-clock\" (page: http://led-clock.local)");
}

void loop() {
  if (WIRING_TEST) { runWiringTest(); return; }
  uint32_t started = millis();

  server.handleClient();
  ArduinoOTA.handle();
  updateTick();
  handlePanel();
  handleLamps();
  learnTick();
  registerLamps();
  lampScanTick();
  blinkTick();
  autoFindLamps();
  linkTick();
  handleRemote();
  if (sinricEnabled() && WiFi.status() == WL_CONNECTED) SinricPro.handle();
  reportChanges();
  checkButton();
  networkWatchdog();
  heartbeat();

  uint32_t took = millis() - started;
  if (took > slowestLoopMs) slowestLoopMs = took;
  if (took > slowestLoopEver) slowestLoopEver = took;
  esp_task_wdt_reset();
  delay(5);
}
