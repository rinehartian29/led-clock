/*
 * ESP32 7-Segment LED Strip Clock  —  Google Home via Sinric Pro (no hub needed)
 * -----------------------------------------------------------------------------
 * GOOGLE HOME (through Sinric Pro, works over the internet, no Nest hub):
 *   "Clock"              color light: on/off, color, brightness
 *   "Clock Mode"         a second light whose BRIGHTNESS picks the mode:
 *                          off / 0% = Solid
 *                          10% = Snake
 *                          20% = Breathe
 *                          30% = Two-color breathe
 *                          40% = Two-color snake
 *                        Turning it on goes back to the last animated mode.
 *                        Its COLOR sets the second color for the two-color
 *                        modes; set it to white to go back to "Match".
 *   "Clock Two-color Snake"  on/off switch: on = Two-color snake, off = Solid
 *   All three work in Google Home routines and by voice.
 *   3 devices = Sinric Pro free plan.
 *
 * LIGHT PANEL: the clock also answers WiZ-style UDP commands on port 38899,
 *   so the light panel controls it like the WiZ lamps (on/off, brightness,
 *   color, warm white). Enter the clock's IP in the panel's Settings.
 *   Changes from the panel are passed on to Google Home.
 *
 * PHONE CONTROL PAGE: http://<clock IP>  (tap BOOT to scroll the IP)
 *   Live clock preview, color wheel + presets, brightness, modes, second
 *   color (match shade or its own color wheel), speed, MAC/IP, diagnostics
 *   and firmware update links.
 *   on/off, color, brightness, all modes, speed, second color + its shade
 *   (shade slider: darker or lighter than the main color)
 *
 * SNAKE MODES trace each number the way you'd write it (a "2" goes across the
 * top, down, back across the middle, down, and across the bottom), moving
 * through the digits left to right. The direction of the LEDs inside each
 * segment is worked out from SEGMENT_ORDER, assuming the strip runs
 * continuously from one segment into the next.
 *   (works even before Sinric Pro is set up)
 *
 * Time comes from the internet (NTP), daylight saving handled automatically.
 *
 * REQUIREMENTS
 *   - Arduino-ESP32 core 3.x (Boards Manager -> "esp32" by Espressif)
 *   - Libraries (Library Manager): "FastLED", "WiFiManager" by tzapu,
 *     "SinricPro" by Boris Jaeger (click "Install all" for its dependencies)
 *   - Tools > Board > "ESP32 Dev Module"
 *   - Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)"
 *     (needed for Wi-Fi updates; change it once, then upload over USB one last time)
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
 * RELIABILITY (Nov 18 update)
 *   - The LEDs run in their own task, so Wi-Fi trouble can't make the
 *     display choppy.
 *   - If Wi-Fi drops, the clock reconnects by itself. If it can't get back
 *     online (or Google Home stays unreachable) it restarts itself, the same
 *     as unplugging it. A watchdog also restarts it if anything freezes.
 *   - If Wi-Fi is down at power-up, the clock keeps trying instead of
 *     opening the setup hotspot (hold BOOT 2-8 s to open setup yourself).
 *   - Every minute it prints a status line to the Serial Monitor, and
 *     http://<clock IP>/diag shows the same info plus why it last restarted.
 *
 * WI-FI UPDATES (no USB cable needed after the first time)
 *   1. Arduino IDE: Sketch > Export Compiled Binary. The .bin file appears in
 *      a "build" folder inside this sketch's folder (Sketch > Show Sketch Folder).
 *      Use the one named led_clock_sinric.ino.bin (not .bootloader or .partitions).
 *   2. On a laptop/phone on the same Wi-Fi, open http://<clock IP>/update
 *      (log in: user "clock", password = UPDATE_PASSWORD below).
 *   3. Pick the .bin and tap Upload. The clock shows "UP" while it installs,
 *      then restarts with the new code. If anything goes wrong, the old code
 *      keeps running.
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
#include <Update.h>
#include <SinricPro.h>
#include <SinricProLight.h>
#include <SinricProSwitch.h>

// ===================== USER CONFIG =====================

// --- Sinric Pro (copy from sinric.pro: Credentials page and Devices page) ---
// Leave SINRIC_APP_KEY empty to run without Google Home (phone page only).
#define SINRIC_APP_KEY     ""      // "App Key"
#define SINRIC_APP_SECRET  ""      // "App Secret"
#define CLOCK_DEVICE_ID    ""      // device type "Smart Light Bulb", name "Clock"
#define MODE_DEVICE_ID     ""      // device type "Smart Light Bulb", name "Clock Mode"
#define SNAKE2_DEVICE_ID   ""      // device type "Switch", name "Clock Two-color Snake"
// (leave MODE_ / SNAKE2_DEVICE_ID empty if you don't create those devices)

// --- Wi-Fi setup network the clock creates (password must be 8+ chars) ---
const char* PORTAL_NAME = "LED-Clock-Setup";
const char* PORTAL_PASS = "clocksetup";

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
// (the wiring test lights the first digit the data reaches).
enum Seg : uint8_t { A, B, C, D, E, F, G };
const uint8_t SEGMENT_ORDER[7] = { F, A, B, C, D, E, G };

const bool WIRING_TEST = false;

// --- Display behavior ---
const bool USE_24_HOUR        = false;
const bool BLANK_LEADING_ZERO = true;   // "9:05" instead of "09:05"
const bool BLINK_COLON        = true;

// Starting color/brightness (before you change them)
const uint32_t DEFAULT_COLOR      = 0xFF3C00;   // warm orange
const uint8_t  DEFAULT_BRIGHTNESS = 50;         // percent

// Power limit (FastLED overestimates your LEDs, so this is generous).
// 3 A supply -> 6000, 4 A or bigger -> 8000
const uint8_t  SUPPLY_VOLTS     = 5;
const uint32_t SUPPLY_MILLIAMPS = 6000;

// --- Wi-Fi updates: login for http://<clock IP>/update (user name is "clock") ---
const char* UPDATE_PASSWORD = "change-me";   // pick your own before uploading

// --- Reliability ---
const uint32_t WIFI_RETRY_MS        = 30UL * 1000;       // kick Wi-Fi if still down after this
const uint32_t WIFI_RESTART_MS      = 5UL * 60 * 1000;   // restart if Wi-Fi down this long
const uint32_t SINRIC_RESTART_MS    = 10UL * 60 * 1000;  // restart if Google Home unreachable this long
const uint32_t LOW_HEAP_RESTART     = 20000;             // restart if free memory drops below (bytes)
const uint32_t WATCHDOG_SECONDS     = 30;                // restart if the clock freezes this long

// =================== END USER CONFIG ===================

// Order = "Clock Mode" brightness: Solid off, then 10%, 20%, 30%, 40%
enum Mode : uint8_t { MODE_SOLID, MODE_SNAKE, MODE_BREATHE, MODE_BREATHE2,
                      MODE_SNAKE2, MODE_COUNT };

constexpr uint16_t LEDS_PER_DIGIT = 7 * LEDS_PER_SEGMENT;
constexpr uint16_t NUM_LEDS = NUM_DIGITS * LEDS_PER_DIGIT + COLON_LEDS;

CRGB leds[NUM_LEDS];
uint8_t segPos[7];

// ---- digit-shape paths for the snake modes ----
enum Corner : uint8_t { CORNER_TL, CORNER_TR, CORNER_ML, CORNER_MR, CORNER_BL, CORNER_BR };
const uint8_t SEG_ENDS[7][2] = {           // corners each segment connects
  {CORNER_TL, CORNER_TR}, {CORNER_TR, CORNER_MR}, {CORNER_MR, CORNER_BR}, {CORNER_BL, CORNER_BR}, {CORNER_ML, CORNER_BL}, {CORNER_TL, CORNER_ML}, {CORNER_ML, CORNER_MR}
};                                          //  a        b        c        d        e        f        g
uint8_t segEntry[7];                        // corner where the strip enters each segment

struct Stroke { uint8_t seg, from; };       // draw segment 'seg' starting at corner 'from'
const Stroke STROKES[11][7] = {
  {{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR},{D,CORNER_BR},{E,CORNER_BL},{F,CORNER_ML}},          // 0
  {{B,CORNER_TR},{C,CORNER_MR}},                                      // 1
  {{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{E,CORNER_ML},{D,CORNER_BL}},                 // 2
  {{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{C,CORNER_MR},{D,CORNER_BR}},                 // 3
  {{F,CORNER_TL},{G,CORNER_ML},{B,CORNER_TR},{C,CORNER_MR}},                        // 4
  {{A,CORNER_TR},{F,CORNER_TL},{G,CORNER_ML},{C,CORNER_MR},{D,CORNER_BR}},                 // 5
  {{A,CORNER_TR},{F,CORNER_TL},{E,CORNER_ML},{D,CORNER_BL},{C,CORNER_BR},{G,CORNER_MR}},          // 6
  {{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR}},                               // 7
  {{F,CORNER_ML},{A,CORNER_TL},{B,CORNER_TR},{G,CORNER_MR},{E,CORNER_ML},{D,CORNER_BL},{C,CORNER_BR}},   // 8
  {{G,CORNER_MR},{F,CORNER_ML},{A,CORNER_TL},{B,CORNER_TR},{C,CORNER_MR},{D,CORNER_BR}},          // 9
  {{G,CORNER_ML}}                                              // dash
};
const uint8_t STROKE_COUNT[11] = { 6, 2, 5, 5, 4, 5, 6, 3, 7, 6, 1 };
const uint8_t CHAR_DASH = 10, CHAR_BLANK = 255;

uint16_t pathLeds[NUM_LEDS];   // lit LEDs in "writing" order for this frame
uint16_t pathLen = 0;

bool segmentsShareCorner(uint8_t s1, uint8_t s2, uint8_t& corner) {
  for (uint8_t i = 0; i < 2; i++)
    for (uint8_t j = 0; j < 2; j++)
      if (SEG_ENDS[s1][i] == SEG_ENDS[s2][j]) { corner = SEG_ENDS[s1][i]; return true; }
  return false;
}

// Work out which end of each segment the strip enters, from SEGMENT_ORDER
void computeSegmentDirections() {
  for (uint8_t k = 0; k < 7; k++) {
    uint8_t s = SEGMENT_ORDER[k], c;
    uint8_t entry = SEG_ENDS[s][0];
    if (k < 6 && segmentsShareCorner(s, SEGMENT_ORDER[k + 1], c))
      entry = (SEG_ENDS[s][0] == c) ? SEG_ENDS[s][1] : SEG_ENDS[s][0];   // exit = shared corner
    else if (k > 0 && segmentsShareCorner(s, SEGMENT_ORDER[k - 1], c))
      entry = c;                                                         // entry = shared corner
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
uint8_t  lastEffect  = MODE_SNAKE;    // what "Clock Mode" on returns to
uint8_t  effectSpeed = 128;           // 1-255
uint32_t color2      = 0x0040FF;      // custom second color
bool     color2Auto  = true;          // true = lighter shade of the main color
int16_t  shadeAmount = 90;            // -200 = much darker, 0 = same, 230 = almost white

// Changes made on the clock/page that Google Home should hear about
bool     reportLight = false, reportMode = false;
uint32_t lastLocalChange = 0;

// IP scroll (quick tap on BOOT)
char     scrollText[40] = "";
uint32_t scrollStart = 0;
bool     scrolling = false;

// Reliability / diagnostics
volatile bool     renderPaused   = false;   // stops the LED task while setup screens show
volatile uint32_t frameCount     = 0;       // frames drawn (for fps)
volatile uint32_t lastFrameMs    = 0;
volatile uint32_t displayFps     = 0;       // frames in the last second
volatile bool     sinricOnline   = false;
uint32_t sinricOnlineSince = 0, sinricOfflineSince = 0;
uint32_t wifiDisconnects   = 0;
volatile uint8_t  lastDisconnectReason = 0;
uint32_t slowestLoopMs     = 0;             // longest loop pass in the last minute
uint32_t slowestLoopEver   = 0;
const char* bootReason     = "unknown";
String diagText();                          // defined further down
void restartClock(const char* why);

// Light panel link (WiZ-style UDP)
const uint16_t PANEL_PORT = 38899;
WiFiUDP  panelUdp;
bool     panelSaveDue = false;      // save to flash once the panel stops changing things
uint32_t panelLastChange = 0;

// Bit 0 = a ... bit 6 = g
const uint8_t DIGIT_MASK[10] = {
  0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};
const uint8_t MASK_DASH  = 0x40;
const uint8_t MASK_BLANK = 0x00;
const uint8_t MASK_A     = 0x77;
const uint8_t MASK_P     = 0x73;
const uint8_t MASK_U     = 0x3E;
const CRGB    MARK       = CRGB(255, 255, 255);   // "this LED is part of the display"

bool sinricEnabled() { return strlen(SINRIC_APP_KEY) > 0 && strlen(CLOCK_DEVICE_ID) > 0; }

// ---------- settings ----------

void saveSettings() {
  prefs.putBool("on", lightOn);
  prefs.putUInt("rgb", (uint32_t)mainColor.r << 16 | (uint32_t)mainColor.g << 8 | mainColor.b);
  prefs.putUChar("bri", brightnessPct);
  prefs.putUChar("mode", displayMode);
  prefs.putUChar("last", lastEffect);
  prefs.putUChar("speed", effectSpeed);
  prefs.putUInt("c2", color2);
  prefs.putBool("c2auto", color2Auto);
  prefs.putShort("shade2", shadeAmount);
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
}

void setMode(uint8_t m) {
  if (m >= MODE_COUNT) return;
  displayMode = m;
  if (m != MODE_SOLID) lastEffect = m;
}

// "Clock Mode" brightness <-> mode (10% steps)
uint8_t pctToMode(int pct) {
  if (pct < 5) return MODE_SOLID;
  int m = (pct + 5) / 10;
  return m >= MODE_COUNT ? MODE_COUNT - 1 : m;
}
int modeToPct(uint8_t m) { return m * 10; }

// Google may send a dimmed RGB; keep the hue, full strength (brightness is separate)
CRGB normalizeColor(CRGB c) {
  uint8_t mx = max(c.r, max(c.g, c.b));
  if (mx == 0) return CRGB(255, 255, 255);
  return CRGB((uint16_t)c.r * 255 / mx, (uint16_t)c.g * 255 / mx, (uint16_t)c.b * 255 / mx);
}

// ---------- drawing ----------

// d = digit as you read it (0 = leftmost). Returns its first LED on the strip.
uint16_t digitStart(uint8_t d) {
  uint8_t p = STRIP_STARTS_RIGHT ? (NUM_DIGITS - 1 - d) : d;   // position along strip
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

void drawColon(bool on, const CRGB& color) {
  if (COLON_LEDS == 0) return;
  uint16_t start = COLON_AFTER_DIGIT * LEDS_PER_DIGIT;
  for (uint8_t i = 0; i < COLON_LEDS; i++)
    leds[start + i] = on ? color : CRGB::Black;
}

uint16_t digitStart(uint8_t d);

// Draw a digit (0-9, CHAR_DASH or CHAR_BLANK) stroke by stroke, recording the
// LEDs in writing order for the snake modes
void drawDigitPath(uint8_t d, uint8_t ch, const CRGB& color) {
  if (ch == CHAR_BLANK) return;
  uint16_t base = digitStart(d);
  for (uint8_t k = 0; k < STROKE_COUNT[ch]; k++) {
    const Stroke& st = STROKES[ch][k];
    uint16_t start = base + segPos[st.seg] * LEDS_PER_SEGMENT;
    bool forward = (st.from == segEntry[st.seg]);
    for (uint8_t i = 0; i < LEDS_PER_SEGMENT; i++) {
      uint16_t led = start + (forward ? i : LEDS_PER_SEGMENT - 1 - i);
      leds[led] = color;
      pathLeds[pathLen++] = led;
    }
  }
}

// Colon LEDs are always part of the path (so the snake doesn't jump when it
// blinks), but only lit when 'on'
void drawColonPath(bool on, const CRGB& color) {
  uint16_t start = COLON_AFTER_DIGIT * LEDS_PER_DIGIT;
  for (uint8_t i = 0; i < COLON_LEDS; i++) {
    leds[start + i] = on ? color : CRGB::Black;
    pathLeds[pathLen++] = start + i;
  }
}

uint8_t charMask(char c) {
  if (c >= '0' && c <= '9') return DIGIT_MASK[c - '0'];
  if (c == '.' || c == '-') return MASK_DASH;
  return MASK_BLANK;
}

// Second color for the two-color modes
CRGB secondColor() {
  if (!color2Auto) return CRGB(color2);
  CRGB base = mainColor;
  uint8_t mn = min(base.r, min(base.g, base.b));
  if (mn > 150) {                       // main color is already pale/white:
    CHSV h = rgb2hsv_approximate(base); // use a strong version of its hue
    return CHSV(h.h, 255, 255);
  }
  if (shadeAmount >= 0)                  // lighter: mix in white
    return blend(base, CRGB(255, 255, 255), shadeAmount);
  CRGB c = base;                          // darker: scale down
  c.nscale8_video(255 + shadeAmount);     // -200 -> about 1/5 brightness
  return c;
}

// Color for LED i at time 'now' in the current mode
CRGB effectColor(uint16_t i, uint16_t total, uint32_t now, const CRGB& base, const CRGB& second) {
  uint32_t t = (uint64_t)now * effectSpeed / 64;   // speed 128 = 2x real time
  switch (displayMode) {
    case MODE_SNAKE: {                 // bright snake runs through the segments
      const uint16_t len = 30;
      uint16_t head = (t / 15) % total;
      uint16_t dist = (head + total - i) % total;
      CRGB c = base;
      c.nscale8_video(dist < len ? 255 - dist * 200 / len : 45);
      return c;
    }

    case MODE_SNAKE2: {                // main color snake over the second color
      const uint16_t len = 30;
      uint16_t head = (t / 15) % total;
      uint16_t dist = (head + total - i) % total;
      if (dist >= len) return second;
      return blend(second, base, 255 - dist * 255 / len);
    }

    case MODE_BREATHE: {               // gentle pulse
      CRGB c = base;
      c.nscale8_video(70 + scale8(sin8((uint8_t)(t / 12)), 185));
      return c;
    }

    case MODE_BREATHE2: {              // pulse, switching color at each dim point
      uint32_t p = t / 12;               // one pulse = 256 steps
      uint32_t pulse = (p + 64) >> 8;    // increments at the dimmest moment
      CRGB c = (pulse & 1) ? second : base;
      c.nscale8_video(15 + scale8(sin8((uint8_t)p), 240));
      return c;
    }

    default:                           // MODE_SOLID
      return base;
  }
}

// Recolor every lit LED using the current mode. Position = place along the
// "writing" path, so the snake traces the numbers.
void applyEffect() {
  uint32_t now = millis();
  CRGB base = mainColor;
  CRGB second = secondColor();
  if (pathLen == 0) return;
  for (uint16_t k = 0; k < pathLen; k++) {
    uint16_t i = pathLeds[k];
    if (leds[i]) leds[i] = effectColor(k, pathLen, now, base, second);
  }
}

// Wi-Fi MAC address (the one networks see), readable before connecting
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
  snprintf(scrollText, sizeof(scrollText), "    %s    ",
           WiFi.localIP().toString().c_str());
  scrollStart = millis();
  scrolling = true;
  Serial.printf("Control page: http://%s\n", WiFi.localIP().toString().c_str());
}

// returns false when the scroll has finished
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
  Serial.printf("Block %u lit -> whichever segment (a-g) this is goes in SEGMENT_ORDER[%u]\n",
                block, block);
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
  delta = brightnessPct;          // Sinric expects the new absolute value back
  saveSettings();
  return true;
}
bool onClockColor(const String&, byte& r, byte& g, byte& b) {
  mainColor = normalizeColor(CRGB(r, g, b)); saveSettings();
  Serial.printf("Google Home -> color %u,%u,%u\n", r, g, b);
  return true;
}
// approximate white shades for "set the clock to warm white"
CRGB kelvinToColor(int kelvin) {
  if      (kelvin <= 2400) return CRGB(255, 140,  40);
  else if (kelvin <= 3000) return CRGB(255, 170,  90);
  else if (kelvin <= 4200) return CRGB(255, 210, 160);
  else if (kelvin <= 5500) return CRGB(255, 235, 220);
  return CRGB(235, 240, 255);
}

bool onClockColorTemp(const String&, int& kelvin) {
  mainColor = kelvinToColor(kelvin);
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
bool onModeAdjustBrightness(const String&, int& delta) {   // "brighter" = next mode
  int m = (int)displayMode + (delta > 0 ? 1 : -1);
  if (m < 0) m = 0;
  if (m >= MODE_COUNT) m = MODE_COUNT - 1;
  setMode(m);
  reportMode = true;
  delta = modeToPct(displayMode);
  saveSettings();
  return true;
}
// Clock Mode's color = the second color (white = back to automatic "Match")
bool onModeColor(const String&, byte& r, byte& g, byte& b) {
  if (min(r, min(g, b)) > 200) {
    color2Auto = true;
  } else {
    CRGB c = normalizeColor(CRGB(r, g, b));
    color2 = (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
    color2Auto = false;
  }
  saveSettings();
  Serial.printf("Google Home -> second color %s\n", color2Auto ? "Match" : "custom");
  return true;
}
bool onModeColorTemp(const String&, int&) {   // any white = Match
  color2Auto = true;
  saveSettings();
  return true;
}

bool onSnake2Power(const String&, bool& state) {
  if (state) { setMode(MODE_SNAKE2); turnClockOnIfOff(); }
  else if (displayMode == MODE_SNAKE2) setMode(MODE_SOLID);
  reportMode = true;               // keep "Clock Mode" in step
  saveSettings();
  Serial.printf("Google Home -> two-color snake %s\n", state ? "ON" : "OFF");
  return true;
}

void startSinric() {
  if (!sinricEnabled()) {
    Serial.println("Sinric Pro not set up: Google Home off, phone page still works.");
    return;
  }
  SinricProLight& clock = SinricPro[CLOCK_DEVICE_ID];
  clock.onPowerState(onClockPower);
  clock.onBrightness(onClockBrightness);
  clock.onAdjustBrightness(onClockAdjustBrightness);
  clock.onColor(onClockColor);
  clock.onColorTemperature(onClockColorTemp);

  if (strlen(MODE_DEVICE_ID) > 0) {
    SinricProLight& mode = SinricPro[MODE_DEVICE_ID];
    mode.onPowerState(onModePower);
    mode.onBrightness(onModeBrightness);
    mode.onAdjustBrightness(onModeAdjustBrightness);
    mode.onColor(onModeColor);
    mode.onColorTemperature(onModeColorTemp);
  }
  if (strlen(SNAKE2_DEVICE_ID) > 0) {
    SinricProSwitch& snake2 = SinricPro[SNAKE2_DEVICE_ID];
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
  SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
}

// Tell Google Home about changes made on the phone page (or by a mode turning
// the clock on). Waits for 1 s of no changes, and retries if rate-limited.
void reportChanges() {
  if (!sinricEnabled()) { reportLight = reportMode = false; return; }
  if (!(reportLight || reportMode)) return;
  if (!sinricOnline) return;      // keep the changes; send them once Google Home is back
  if (millis() - lastLocalChange < 1000) return;
  lastLocalChange = millis();     // space out retries

  if (reportLight) {
    SinricProLight& clock = SinricPro[CLOCK_DEVICE_ID];
    bool ok = clock.sendPowerStateEvent(lightOn);
    ok = clock.sendBrightnessEvent(brightnessPct) && ok;
    ok = clock.sendColorEvent(mainColor.r, mainColor.g, mainColor.b) && ok;
    if (ok) reportLight = false;
  }
  if (reportMode) {
    bool ok = true;
    if (strlen(MODE_DEVICE_ID) > 0) {
      SinricProLight& mode = SinricPro[MODE_DEVICE_ID];
      ok = mode.sendPowerStateEvent(displayMode != MODE_SOLID) && ok;
      if (displayMode != MODE_SOLID) ok = mode.sendBrightnessEvent(modeToPct(displayMode)) && ok;
      if (color2Auto) ok = mode.sendColorEvent(255, 255, 255) && ok;   // white = Match
      else ok = mode.sendColorEvent((color2 >> 16) & 0xFF, (color2 >> 8) & 0xFF, color2 & 0xFF) && ok;
    }
    if (strlen(SNAKE2_DEVICE_ID) > 0) {
      SinricProSwitch& snake2 = SinricPro[SNAKE2_DEVICE_ID];
      ok = snake2.sendPowerStateEvent(displayMode == MODE_SNAKE2) && ok;
    }
    if (ok) reportMode = false;
  }
}

// ---------- light panel (WiZ-style UDP) ----------
// The panel sends the same JSON a WiZ bulb understands:
//   {"method":"getPilot","params":{}}                       -> we reply with our state
//   {"method":"setPilot","params":{"state":true,"dimming":60,"r":255,"g":0,"b":0}}
//   {"method":"setPilot","params":{"temp":2700}}            -> warm white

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

void panelReply(const char* json) {
  panelUdp.beginPacket(panelUdp.remoteIP(), panelUdp.remotePort());
  panelUdp.print(json);
  panelUdp.endPacket();
}

void panelSendState() {
  char buf[200];
  snprintf(buf, sizeof(buf),
           "{\"method\":\"getPilot\",\"env\":\"pro\",\"result\":{\"mac\":\"%s\",\"state\":%s,"
           "\"dimming\":%u,\"r\":%u,\"g\":%u,\"b\":%u,\"mode\":%u}}",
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
      mainColor = normalizeColor(CRGB(constrain(r, 0, 255), constrain(g, 0, 255), constrain(b, 0, 255)));
      lightOn = true;
    } else if (panelInt(s, "temp", v) && v > 0) {
      mainColor = kelvinToColor(v);
      lightOn = true;
    }
    if (panelInt(s, "dimming", v)) {
      brightnessPct = constrain(v, 1, 100);
      lightOn = true;
    }
  }
  reportLight = true;              // pass the change on to Google Home
  lastLocalChange = millis();
  panelSaveDue = true;             // save once the slider stops moving
  panelLastChange = millis();
  panelReply("{\"method\":\"setPilot\",\"env\":\"pro\",\"result\":{\"success\":true}}");
  Serial.printf("Panel -> %s, %u%%, color %02x%02x%02x\n", lightOn ? "on" : "off",
                brightnessPct, mainColor.r, mainColor.g, mainColor.b);
}

void handlePanel() {
  int n = panelUdp.parsePacket();
  if (n > 0) {
    char buf[512];
    int len = panelUdp.read(buf, sizeof(buf) - 1);
    buf[len > 0 ? len : 0] = 0;
    String s(buf);
    if (s.indexOf("\"getPilot\"") >= 0)      panelSendState();
    else if (s.indexOf("\"setPilot\"") >= 0) panelSetPilot(s);
  }
  if (panelSaveDue && millis() - panelLastChange > 1500) {
    panelSaveDue = false;
    saveSettings();
  }
}

// ---------- phone control page ----------

const char PAGE[] = R"HTML(<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Clock</title>
<style>
body{margin:0;background:#0d0e11;color:#eef0f3;font-family:system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}
a{color:#c9ced6;text-decoration:none}a:hover{color:#fff}
.wrap{max-width:520px;margin:0 auto;box-sizing:border-box;padding:20px 16px 40px;display:flex;flex-direction:column;gap:16px}
.card{background:#15171c;border:1px solid #23262d;border-radius:16px;padding:16px;display:flex;flex-direction:column;gap:12px}
.row{display:flex;justify-content:space-between;align-items:baseline;gap:12px}
.t{font-size:15px;font-weight:600}.mut{font-size:12px;color:#9aa1ac}
h1{margin:0;font-size:22px;font-weight:700}
button{font:inherit;cursor:pointer}
input[type=range]{width:100%;height:28px;margin:0}
input.grad{-webkit-appearance:none;appearance:none;height:16px;border-radius:8px;outline-offset:4px}
input.grad::-webkit-slider-thumb{-webkit-appearance:none;width:28px;height:28px;border-radius:50%;background:#fff;border:3px solid #0d0e11;box-shadow:0 1px 6px rgba(0,0,0,.6);cursor:pointer}
input.grad::-moz-range-thumb{width:22px;height:22px;border-radius:50%;background:#fff;border:3px solid #0d0e11;box-shadow:0 1px 6px rgba(0,0,0,.6);cursor:pointer}
input.grad::-moz-range-track{background:transparent}
#pwr{width:52px;height:52px;border-radius:26px;border:0;display:flex;align-items:center;justify-content:center;flex:none}
#dot{width:8px;height:8px;border-radius:4px;display:inline-block}
.prev{background:#15171c;border:1px solid #23262d;border-radius:20px;padding:22px 16px 16px;display:flex;flex-direction:column;align-items:center;gap:14px}
.digits{display:flex;align-items:center;gap:10px}
.dg{position:relative;width:54px;height:97px}.sg{position:absolute;border-radius:5px}
.colon{display:flex;flex-direction:column;gap:26px;padding:0 2px}.colon div{width:9px;height:9px;border-radius:5px}
.wheelbox{display:flex;flex-direction:column;align-items:center;gap:8px;padding:6px 0 10px}
.wheel{position:relative;border-radius:50%;border:0;padding:0;cursor:crosshair;touch-action:none;
 background:conic-gradient(#ff0000,#ffff00,#00ff00,#00ffff,#0000ff,#ff00ff,#ff0000)}
.wheel .wash{position:absolute;inset:0;border-radius:50%;background:radial-gradient(circle closest-side,#fff,rgba(255,255,255,0) 100%);pointer-events:none}
.wheel .mk{position:absolute;width:30px;height:30px;box-sizing:border-box;border-radius:50%;border:3px solid #fff;box-shadow:0 2px 8px rgba(0,0,0,.55);pointer-events:none}
.sw{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:10px}
.sw button{aspect-ratio:1;min-height:44px;width:100%;border-radius:50%;border:3px solid #15171c}
.sw button.on{border-color:#0d0e11;box-shadow:0 0 0 2px #eef0f3}
.modes{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.mode{display:flex;align-items:center;gap:10px;min-height:60px;padding:10px 12px;border-radius:14px;text-align:left;color:#eef0f3;background:#1c1f25;border:2px solid transparent}
.mode .ic{width:34px;height:34px;flex:none;border-radius:10px;display:flex;align-items:center;justify-content:center;background:#262a31;color:#c9ced6}
.mode span.n{font-size:14px;font-weight:600;display:block}.mode span.p{font-size:12px;color:#9aa1ac;display:block}
.seg{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:6px;background:#0d0e11;border-radius:12px;padding:4px}
.seg button{min-height:44px;border-radius:10px;font-size:14px;font-weight:600;border:0;background:transparent;color:#9aa1ac}
.seg button.on{background:#2a2e36;color:#eef0f3}
#c2sq{width:44px;height:44px;border-radius:12px;flex:none;border:1px solid #2a2e36}
.dev{padding:4px 16px;gap:0}
.dev>*{display:flex;justify-content:space-between;align-items:center;padding:13px 0;font-size:14px;border-bottom:1px solid #23262d}
.dev>*:last-child{border-bottom:0}
.dev .k{color:#9aa1ac}.num{font-variant-numeric:tabular-nums}
</style></head><body><div class="wrap">

<div class="row" style="align-items:center">
 <div style="display:flex;flex-direction:column;gap:4px">
  <h1>LED Clock</h1>
  <div style="display:flex;align-items:center;gap:6px;font-size:13px;color:#9aa1ac"><span id="dot"></span><span id="status">Connecting…</span></div>
 </div>
 <button id="pwr" aria-label="Turn clock off"><svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" aria-hidden="true"><path d="M12 3v9"/><path d="M6.3 6.8a8 8 0 1 0 11.4 0"/></svg></button>
</div>

<div class="prev">
 <div class="digits" id="digits" role="img" aria-label="Clock preview"></div>
 <div style="font-size:13px;color:#9aa1ac"><span id="pmode"></span> · <span id="pbri"></span>%</div>
</div>

<div class="card">
 <div class="row"><label for="bri" class="t">Brightness</label><span id="briv" class="num" style="font-size:15px;color:#c9ced6"></span></div>
 <input id="bri" type="range" min="1" max="100">
</div>

<div class="card">
 <div class="row"><div class="t">Color</div><div class="mut">Tap or drag the wheel</div></div>
 <div class="wheelbox"><button class="wheel" id="w1" aria-label="Color wheel. Drag to pick a color; arrow keys change hue and strength."><span class="wash"></span><span class="mk" id="w1m"></span></button></div>
 <div style="font-size:13px;color:#9aa1ac">Presets</div>
 <div class="sw" id="sw"></div>
</div>

<div class="card">
 <div class="row"><div class="t">Mode</div><div class="mut">Google Home: "Clock Mode" %</div></div>
 <div class="modes" id="modes"></div>
</div>

<div class="card" id="c2card">
 <div class="row" style="align-items:center">
  <div style="display:flex;flex-direction:column;gap:2px"><div class="t">Second color</div><div class="mut" id="c2hint"></div></div>
  <div id="c2sq" aria-hidden="true"></div>
 </div>
 <div class="seg"><button id="m1">Match main color</button><button id="m0">Custom</button></div>
 <div id="shadebox" style="display:flex;flex-direction:column;gap:8px">
  <label for="shade" style="display:flex;justify-content:space-between;font-size:13px;color:#9aa1ac"><span>Darker</span><span>Shade</span><span>Lighter</span></label>
  <input id="shade" class="grad" type="range" min="-200" max="230">
 </div>
 <div id="w2box" class="wheelbox" style="display:none">
  <button class="wheel" id="w2" aria-label="Second color wheel. Drag to pick a color; arrow keys change hue and strength."><span class="wash"></span><span class="mk" id="w2m"></span></button>
  <div class="mut">Tap or drag to pick the second color</div>
 </div>
</div>

<div class="card">
 <div class="row"><label for="speed" class="t">Animation speed</label><span id="spl" class="mut" style="font-size:13px"></span></div>
 <input id="speed" type="range" min="1" max="255">
 <div class="row mut"><span>Calm</span><span>Fast</span></div>
</div>

<div class="card dev">
 <div><span class="k">MAC address</span><span class="num" id="mac"></span></div>
 <div><span class="k">IP address</span><span class="num" id="ip"></span></div>
 <a href="/diag"><span>Diagnostics</span><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></a>
 <a href="/update"><span>Update firmware</span><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M9 6l6 6-6 6"/></svg></a>
</div>

</div>
<script>
const $=id=>document.getElementById(id);
let S={on:1,color:'ff3c00',bri:50,mode:0,speed:128,c2:'0040ff',c2auto:1,shade:90,mac:'',ip:'',google:''};
let lastTouch=0, online=true;

// ---- color helpers (same rules as the clock) ----
const hex2rgb=h=>[0,2,4].map(i=>parseInt(h.slice(i,i+2),16)||0);
const rgb2hex=c=>c.map(v=>Math.max(0,Math.min(255,Math.round(v))).toString(16).padStart(2,'0')).join('');
const norm=c=>{const m=Math.max(...c);return m?c.map(v=>v*255/m):[255,255,255];};
const css=c=>'rgb('+c.map(Math.round).join(',')+')';
const rgba=(c,a)=>'rgba('+c.map(Math.round).join(',')+','+a+')';
function hsv2hex(h,s){const f=n=>{const k=(n+h/60)%6;return 1-s*Math.max(0,Math.min(k,4-k,1));};return rgb2hex([f(5)*255,f(3)*255,f(1)*255]);}
function rgb2hs(c){const[r,g,b]=c.map(v=>v/255),mx=Math.max(r,g,b),mn=Math.min(r,g,b),d=mx-mn;let h=0;
 if(d>0){if(mx===r)h=((g-b)/d)%6;else if(mx===g)h=(b-r)/d+2;else h=(r-g)/d+4;}return[(h*60+360)%360,mx?d/mx:0];}
function second(main){
 if(!S.c2auto)return hex2rgb(S.c2);
 if(S.shade>=0)return main.map(v=>v+(255-v)*S.shade/255);
 return main.map(v=>v*(255+S.shade)/255);
}

// ---- talking to the clock ----
let pending={},timer=null;
function send(params,now){
 Object.assign(pending,params); lastTouch=Date.now();
 if(timer)return;
 timer=setTimeout(flush,now?0:250);
}
function flush(){
 timer=null; const q=new URLSearchParams(pending).toString(); pending={};
 fetch('/set?'+q).then(r=>r.json()).then(st=>{online=true;if(Date.now()-lastTouch>900)apply(st);else Object.assign(S,{mac:st.mac,ip:st.ip,google:st.google});status();})
  .catch(()=>{online=false;status();});
}
function poll(){
 if(Date.now()-lastTouch<2000||timer)return;
 fetch('/state').then(r=>r.json()).then(st=>{online=true;apply(st);}).catch(()=>{online=false;status();});
}
function apply(st){Object.assign(S,st);draw();}

// ---- UI building ----
const MODES=[['Solid','Clock Mode off','solid'],['Snake','Clock Mode 10%','snake'],['Breathe','Clock Mode 20%','breathe'],['Two-color breathe','Clock Mode 30%','breathe'],['Two-color snake','Clock Mode 40%','snake']];
const ICON={solid:'<rect x="5" y="5" width="14" height="14" rx="3"/>',snake:'<path d="M4 7h11a3 3 0 0 1 0 6H9a3 3 0 0 0 0 6h11"/>',breathe:'<circle cx="12" cy="12" r="3"/><circle cx="12" cy="12" r="8" stroke-opacity=".45"/>'};
MODES.forEach((m,i)=>{const b=document.createElement('button');b.className='mode';b.id='mo'+i;
 b.innerHTML='<span class="ic"><svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'+ICON[m[2]]+'</svg></span><span><span class="n">'+m[0]+'</span><span class="p">'+m[1]+'</span></span>';
 b.onclick=()=>{S.mode=i;send({mode:i},1);draw();};$('modes').appendChild(b);});
const SW=[['Warm orange','ff3c00'],['Amber','ffa000'],['Red','ff1a1a'],['Pink','ff2e88'],['Purple','8a2bff'],['Blue','1e5bff'],['Cyan','00c8ff'],['Green','00e05a'],['Warm white','ffb46a'],['Cool white','e8eeff']];
SW.forEach(([n,h])=>{const b=document.createElement('button');b.style.background='#'+h;b.title=n;b.setAttribute('aria-label',n);b.dataset.c=rgb2hex(norm(hex2rgb(h)));
 b.onclick=()=>{S.color=h;S.on=1;send({color:h,on:1},1);draw();};$('sw').appendChild(b);});

// preview digits: a b c d e f g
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
function paint(el,lit){
 if(!lit){el.style.background='rgba(255,255,255,0.05)';el.style.boxShadow='none';return;}
 el.style.background=rgba(lit.col,lit.level.toFixed(3));el.style.boxShadow='0 0 14px '+rgba(lit.col,(0.55*lit.level).toFixed(3));
}
function preview(){
 const main=norm(hex2rgb(S.color)),sec=second(main),now=new Date();
 let h=now.getHours()%12;if(!h)h=12;const mm=String(now.getMinutes()).padStart(2,'0');
 const ch=[h>=10?'1':' ',String(h%10),mm[0],mm[1]];
 const path=[];ch.forEach((c,d)=>{for(const k of STROKES[c])path.push(d+k);});
 const L=Math.max(path.length,1),t=Date.now()/1000*S.speed/128,head=(t*9)%L;
 const phase=t/2.6,pulse=Math.floor(phase+.25),wave=.5+.5*Math.sin(phase*Math.PI*2),briF=.35+.65*S.bri/100;
 ch.forEach((c,d)=>{for(const k in GEO){
  const idx=path.indexOf(d+k);let lit=null;
  if(S.on&&idx>=0){let col=main,lv=1;
   if(S.mode==1){const ds=(head-idx+L)%L;lv=ds<3?1-ds/3*.75:.18;}
   else if(S.mode==2){lv=.3+.7*wave;}
   else if(S.mode==3){col=pulse%2?sec:main;lv=.06+.94*wave;}
   else if(S.mode==4){const ds=(head-idx+L)%L;col=ds<3?sec.map((v,j)=>v+(main[j]-v)*(1-ds/3)):sec;}
   lit={col,level:lv*briF};}
  paint(segEls[d][k],lit);}});
 const colon=S.on&&now.getSeconds()%2===0?{col:S.mode==4?sec:main,level:(S.mode==2||S.mode==3?.3+.7*wave:1)*briF}:null;
 colonEls.forEach(e=>paint(e,colon));
 $('digits').setAttribute('aria-label',S.on?'Clock preview showing '+h+':'+mm:'Clock is off');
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
 $(id).style.boxShadow='0 0 0 6px #15171c,0 0 0 7px #2a2e36,0 0 36px '+rgba(rgb,.35);
}
wheelSetup('w1',260,()=>S.color,h=>{S.color=h;S.on=1;send({color:h,on:1});draw();});
wheelSetup('w2',220,()=>S.c2,h=>{S.c2=h;S.c2auto=0;send({c2:h});draw();});

// ---- other controls ----
$('pwr').onclick=()=>{S.on=S.on?0:1;send({on:S.on},1);draw();};
$('bri').oninput=e=>{S.bri=+e.target.value;S.on=1;send({bri:S.bri,on:1});draw();};
$('speed').oninput=e=>{S.speed=+e.target.value;send({speed:S.speed});draw();};
$('shade').oninput=e=>{S.shade=+e.target.value;send({shade:S.shade});draw();};
$('m1').onclick=()=>{S.c2auto=1;send({c2auto:1},1);draw();};
$('m0').onclick=()=>{S.c2auto=0;send({c2auto:0},1);draw();};

function status(){
 const g=S.google=='connected'?'Google Home connected':S.google=='offline'?'Google Home offline':'Google Home not set up';
 $('status').textContent=online?'Online · '+g:'Can\'t reach the clock';
 $('dot').style.background=online?(S.google=='offline'?'#f5b942':'#3ddc84'):'#ff5c5c';
}
function draw(){
 const main=norm(hex2rgb(S.color)),mc=css(main),sec=second(main);
 const lum=(.299*main[0]+.587*main[1]+.114*main[2])/255,txt=lum>.6?'#121318':'#ffffff';
 const p=$('pwr');p.setAttribute('aria-label',S.on?'Turn clock off':'Turn clock on');
 p.style.cssText+=S.on?';background:'+mc+';color:'+txt+';box-shadow:0 0 22px '+rgba(main,.45):';background:#23262d;color:#9aa1ac;box-shadow:none';
 $('pmode').textContent=S.on?MODES[S.mode][0]:'Off';$('pbri').textContent=S.bri;$('briv').textContent=S.bri+'%';
 if(document.activeElement!==$('bri'))$('bri').value=S.bri;
 if(document.activeElement!==$('speed'))$('speed').value=S.speed;
 if(document.activeElement!==$('shade'))$('shade').value=S.shade;
 ['bri','speed'].forEach(i=>$(i).style.accentColor=mc);
 $('spl').textContent=S.speed<70?'Calm':S.speed<170?'Normal':'Fast';
 const cur=rgb2hex(main);document.querySelectorAll('#sw button').forEach(b=>b.classList.toggle('on',b.dataset.c===cur));
 MODES.forEach((m,i)=>{const b=$('mo'+i),sel=S.mode==i,ic=b.firstChild;
  b.style.background=sel?rgba(main,.14):'#1c1f25';b.style.borderColor=sel?mc:'transparent';
  ic.style.background=sel?mc:'#262a31';ic.style.color=sel?txt:'#c9ced6';});
 const two=S.mode==3||S.mode==4;
 $('c2card').style.opacity=two?1:.6;$('c2hint').textContent=two?'Used by '+MODES[S.mode][0]:'Used by the two-color modes';
 $('c2sq').style.background='linear-gradient(135deg,'+mc+' 0 50%,'+css(sec)+' 50% 100%)';
 $('m1').classList.toggle('on',!!S.c2auto);$('m0').classList.toggle('on',!S.c2auto);
 $('shadebox').style.display=S.c2auto?'flex':'none';$('w2box').style.display=S.c2auto?'none':'flex';
 $('shade').style.background='linear-gradient(90deg,'+css(main.map(v=>v*55/255))+','+mc+' 46%,'+css(main.map(v=>v+(255-v)*230/255))+')';
 wheelDraw('w1',260,main);wheelDraw('w2',220,norm(hex2rgb(S.c2)));
 $('mac').textContent=S.mac;$('ip').textContent=S.ip;
 status();preview();
}
draw();
fetch('/state').then(r=>r.json()).then(apply).catch(()=>{online=false;status();});
setInterval(preview,60);
setInterval(poll,4000);
</script></body></html>
)HTML";

void sendState() {
  char buf[320];
  const char* google = !sinricEnabled() ? "none" : (sinricOnline ? "connected" : "offline");
  snprintf(buf, sizeof(buf),
           "{\"on\":%d,\"color\":\"%02x%02x%02x\",\"bri\":%u,\"mode\":%u,\"speed\":%u,"
           "\"c2\":\"%06lx\",\"c2auto\":%d,\"shade\":%d,\"mac\":\"%s\",\"ip\":\"%s\",\"google\":\"%s\"}",
           lightOn ? 1 : 0, mainColor.r, mainColor.g, mainColor.b, brightnessPct,
           displayMode, effectSpeed, (unsigned long)(color2 & 0xFFFFFF), color2Auto ? 1 : 0,
           (int)shadeAmount, macAddress(), WiFi.localIP().toString().c_str(), google);
  server.send(200, "application/json", buf);
}

void handleSet() {
  if (server.hasArg("on"))    { lightOn = server.arg("on").toInt() != 0; reportLight = true; }
  if (server.hasArg("color")) {
    mainColor = normalizeColor(CRGB((uint32_t)strtoul(server.arg("color").c_str(), nullptr, 16)));
    reportLight = true;
  }
  if (server.hasArg("bri"))   {
    brightnessPct = constrain((int)server.arg("bri").toInt(), 1, 100); reportLight = true;
  }
  if (server.hasArg("mode")) {
    int m = server.arg("mode").toInt();
    if (m >= 0 && m < MODE_COUNT) { setMode(m); reportMode = true; }
  }
  if (server.hasArg("speed")) {
    int s = server.arg("speed").toInt();
    effectSpeed = s < 1 ? 1 : (s > 255 ? 255 : s);
  }
  if (server.hasArg("c2")) {    // picking a color switches to Custom
    color2 = strtoul(server.arg("c2").c_str(), nullptr, 16) & 0xFFFFFF;
    color2Auto = false;
    reportMode = true;
  }
  if (server.hasArg("c2auto")) { color2Auto = server.arg("c2auto").toInt() != 0; reportMode = true; }
  if (server.hasArg("shade"))  shadeAmount = constrain((int)server.arg("shade").toInt(), -200, 230);
  panelSaveDue = true;            // saved ~1.5 s after the last change (see handlePanel)
  panelLastChange = millis();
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

bool updateAllowed = false;     // logged in for this upload
bool updateOk = false;
String updateError;

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    updateAllowed = server.authenticate("clock", UPDATE_PASSWORD);
    updateOk = false;
    updateError = "";
    if (!updateAllowed) return;
    Serial.printf("Wi-Fi update: receiving %s\n", up.filename.c_str());
    renderPaused = true;                       // show "UP" while installing
    delay(60);
    showStatus(MASK_BLANK, MASK_U, MASK_P, MASK_BLANK);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    esp_task_wdt_reset();                      // large upload: keep the watchdog happy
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
    renderPaused = false;                      // back to the clock
  }
}

void startWebServer() {
  server.on("/", []() { server.send(200, "text/html", PAGE); });
  server.on("/state", sendState);
  server.on("/set", handleSet);
  server.on("/diag", []() { server.send(200, "text/plain", diagText()); });
  server.on("/update", HTTP_GET, []() {
    if (!server.authenticate("clock", UPDATE_PASSWORD)) return server.requestAuthentication();
    server.send(200, "text/html", UPDATE_PAGE);
  });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.begin();
  Serial.printf("Control page: http://%s\n", WiFi.localIP().toString().c_str());
}

// ---------- Wi-Fi ----------

// Connects to the saved network. If that fails (or forcePortal is true),
// opens the phone setup network and shows "AP" on the clock.
void startWiFi(bool forcePortal) {
  // MAC address shown on the phone setup page (for registering on school Wi-Fi)
  static char macHtml[200];
  snprintf(macHtml, sizeof(macHtml),
           "<p style='font-size:1.1em'>Clock MAC address:<br><b>%s</b></p>"
           "<p>Register this first if your network requires it.</p>", macAddress());
  WiFiManagerParameter macInfo(macHtml);

  WiFiManager wm;
  wm.addParameter(&macInfo);
  wm.setConnectTimeout(30);        // seconds to try the saved network
  wm.setConfigPortalTimeout(300);  // close setup after 5 min, reboot, try again
  wm.setAPCallback([](WiFiManager*) {
    Serial.printf("Wi-Fi setup open: join \"%s\" (password \"%s\") on your phone\n",
                  PORTAL_NAME, PORTAL_PASS);
    Serial.printf("Clock MAC address: %s\n", macAddress());
    showStatus(MASK_BLANK, MASK_A, MASK_P, MASK_BLANK);   // " AP "
  });

  showStatus(MASK_DASH, MASK_DASH, MASK_DASH, MASK_DASH); // "----" while connecting

  // A network is already saved: just connect, and keep trying in the
  // background if it's down. (The hotspot only opens on first setup or
  // when you hold BOOT.)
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
    ESP.restart();   // timed out, or new network saved: restart cleanly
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
      server.stop();          // the setup page needs port 80
      renderPaused = true;    // let the setup screens show
      delay(60);
      esp_task_wdt_delete(NULL);   // setup can take minutes; it restarts afterwards anyway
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

// Keeps Wi-Fi and Google Home alive without anyone unplugging the clock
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
    if (now - lastKick > WIFI_RETRY_MS) {          // auto-reconnect isn't working: stop and start
      lastKick = now;
      Serial.println("Wi-Fi still down - restarting the Wi-Fi connection");
      WiFi.disconnect();
      WiFi.begin();
    }
    if (now - wifiDownSince > WIFI_RESTART_MS) restartClock("Wi-Fi down too long");
  }
  wasConnected = connected;

  // Wi-Fi says "connected" but Google Home can't be reached: the connection
  // is probably stuck (this is the state that used to need unplugging)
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
  uint32_t fps = (millis() - lastFrameMs < 2000) ? displayFps : 0;   // 0 = display stopped
  char b[420];
  snprintf(b, sizeof(b),
           "up %s | memory %lu KB free (lowest %lu KB) | Wi-Fi %s %d dBm, %lu drops (last reason %u) | "
           "Google Home %s | display %lu fps | slowest loop %lu ms (ever %lu ms) | last restart: %s",
           uptimeText().c_str(),
           (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(ESP.getMinFreeHeap() / 1024),
           WiFi.status() == WL_CONNECTED ? "connected" : "DOWN", (int)WiFi.RSSI(),
           (unsigned long)wifiDisconnects, lastDisconnectReason,
           !sinricEnabled() ? "not set up" : (sinricOnline ? "connected" : "OFFLINE"),
           (unsigned long)fps, (unsigned long)slowestLoopMs, (unsigned long)slowestLoopEver, bootReason);
  return String(b);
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

  FastLED.clear();

  // IP scroll shows even if the clock is off
  if (scrolling) {
    FastLED.setBrightness(60);
    scrolling = drawIpScroll();
    FastLED.show();
    return;
  }

  if (!lightOn || brightnessPct == 0) {
    FastLED.show();
    return;
  }

  FastLED.setBrightness(map(brightnessPct, 0, 100, 0, 255));

  pathLen = 0;
  {
    struct tm t;
    if (!getLocalTime(&t, 0)) {
      for (uint8_t d = 0; d < NUM_DIGITS; d++) {
        drawDigitPath(d, CHAR_DASH, MARK);
        if (d == 1) drawColonPath(false, MARK);
      }
    } else {
      int hour = t.tm_hour;
      if (!USE_24_HOUR) { hour %= 12; if (hour == 0) hour = 12; }

      uint8_t h1 = hour / 10, h2 = hour % 10;
      uint8_t m1 = t.tm_min / 10, m2 = t.tm_min % 10;

      bool blankH1 = (h1 == 0) && BLANK_LEADING_ZERO && !USE_24_HOUR;
      drawDigitPath(0, blankH1 ? CHAR_BLANK : h1, MARK);
      drawDigitPath(1, h2, MARK);
      drawColonPath(!BLINK_COLON || (t.tm_sec % 2 == 0), MARK);
      drawDigitPath(2, m1, MARK);
      drawDigitPath(3, m2, MARK);
    }
  }

  applyEffect();
  FastLED.show();
  frameCount++;
  lastFrameMs = millis();
  static uint32_t winStart = 0, winFrames = 0;
  winFrames++;
  if (millis() - winStart >= 1000) { displayFps = winFrames; winFrames = 0; winStart = millis(); }
}

// The LEDs get their own task (higher priority than the network code), so
// a slow or stuck network call can't make the animation stutter.
void renderTask(void*) {
  esp_task_wdt_add(NULL);                 // freeze here -> watchdog restarts the clock
  for (;;) {
    renderFrame();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(20));        // ~50 frames per second
  }
}

void startWatchdog() {
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WATCHDOG_SECONDS * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;               // restart instead of staying frozen
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
  esp_task_wdt_add(NULL);                 // watch loop() too
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  delay(200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  for (uint8_t i = 0; i < 7; i++) segPos[SEGMENT_ORDER[i]] = i;
  computeSegmentDirections();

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

  // Why did it last start? (shown on /diag and in the status line)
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
  configTzTime(TZ_INFO, NTP_SERVER);
  startWebServer();
  panelUdp.begin(PANEL_PORT);
  Serial.printf("Light panel: enter %s as the Clock's IP in the panel's Settings\n",
                WiFi.localIP().toString().c_str());
  startSinric();

  // Watchdog first, then the LED task (core 1, higher priority than loop())
  startWatchdog();
  xTaskCreatePinnedToCore(renderTask, "leds", 6144, nullptr, 2, nullptr, 1);
}

// ---------- main loop: network, buttons, Google Home ----------

void loop() {
  if (WIRING_TEST) { runWiringTest(); return; }
  uint32_t started = millis();

  server.handleClient();
  handlePanel();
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
