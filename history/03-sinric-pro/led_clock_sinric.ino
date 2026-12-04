/*
 * ESP32 7-Segment LED Strip Clock  —  Google Home via Sinric Pro (no hub needed)
 * -----------------------------------------------------------------------------
 * GOOGLE HOME (through Sinric Pro, works over the internet, no Nest hub):
 *   "Clock"              color light: on/off, color, brightness
 *   "Clock Mode"         a second light whose BRIGHTNESS picks the mode:
 *                          off / 0% = Solid        50% = Sparkle
 *                          10% = Rainbow           60% = Two-color snake
 *                          20% = Snake             70% = Two-color wave
 *                          30% = Color cycle       80% = Two-color breathe
 *                          40% = Breathe           90% = Rainbow breathe
 *                        Turning it on goes back to the last animated mode.
 *   "Clock All Segments" on/off switch: light every segment (lamp mode)
 *   All three work in Google Home routines and by voice.
 *   3 devices = Sinric Pro free plan.
 *
 * PHONE CONTROL PAGE: http://<clock IP>  (tap BOOT to scroll the IP)
 *   on/off, color, brightness, all modes, speed, second color, time/all segments
 *   (works even before Sinric Pro is set up)
 *
 * Time comes from the internet (NTP), daylight saving handled automatically.
 *
 * REQUIREMENTS
 *   - Arduino-ESP32 core 3.x (Boards Manager -> "esp32" by Espressif)
 *   - Libraries (Library Manager): "FastLED", "WiFiManager" by tzapu,
 *     "SinricPro" by Boris Jaeger (click "Install all" for its dependencies)
 *   - Tools > Board > "ESP32 Dev Module"
 *   - Tools > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)"
 *
 * LAYOUT: one continuous strip, 5 LEDs per segment, 1 LED per colon dot,
 *   142 LEDs total. Data enters on the RIGHT (STRIP_STARTS_RIGHT = true):
 *     [Hr tens][Hr ones][:][Min tens][Min ones] <- ESP32 data in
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
 * BUTTON (BOOT, GPIO 0)
 *   quick tap            -> scroll the clock's IP address across the display
 *   hold 2-8 s, release  -> open Wi-Fi setup
 */

#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <FastLED.h>
#include <time.h>
#include <esp_mac.h>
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
#define ALLSEG_DEVICE_ID   ""      // device type "Switch", name "Clock All Segments"
// (leave MODE_ / ALLSEG_DEVICE_ID empty if you don't create those devices)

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
const bool STRIP_STARTS_RIGHT = true;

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

// =================== END USER CONFIG ===================

enum Mode : uint8_t { MODE_SOLID, MODE_RAINBOW, MODE_SNAKE, MODE_COLOR_CYCLE,
                      MODE_BREATHE, MODE_SPARKLE, MODE_SNAKE2, MODE_WAVE2,
                      MODE_BREATHE2, MODE_BREATHE_RAINBOW, MODE_COUNT };

constexpr uint16_t LEDS_PER_DIGIT = 7 * LEDS_PER_SEGMENT;
constexpr uint16_t NUM_LEDS = NUM_DIGITS * LEDS_PER_DIGIT + COLON_LEDS;

CRGB leds[NUM_LEDS];
uint8_t segPos[7];

Preferences prefs;
WebServer server(80);

// Light settings (Google Home or phone page)
bool     lightOn       = true;
CRGB     mainColor     = CRGB(DEFAULT_COLOR);
uint8_t  brightnessPct = DEFAULT_BRIGHTNESS;   // 0-100

// Display settings
uint8_t  displayMode = MODE_SOLID;
uint8_t  lastEffect  = MODE_RAINBOW;  // what "Clock Mode" on returns to
uint8_t  effectSpeed = 128;           // 1-255
bool     showAll     = false;         // true = light every segment instead of the time
uint32_t color2      = 0x0040FF;      // custom second color
bool     color2Auto  = true;          // true = lighter shade of the main color

// Changes made on the clock/page that Google Home should hear about
bool     reportLight = false, reportMode = false, reportAll = false;
uint32_t lastLocalChange = 0;

// IP scroll (quick tap on BOOT)
char     scrollText[40] = "";
uint32_t scrollStart = 0;
bool     scrolling = false;

// Bit 0 = a ... bit 6 = g
const uint8_t DIGIT_MASK[10] = {
  0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};
const uint8_t MASK_DASH  = 0x40;
const uint8_t MASK_BLANK = 0x00;
const uint8_t MASK_A     = 0x77;
const uint8_t MASK_P     = 0x73;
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
  prefs.putBool("all", showAll);
  prefs.putUInt("c2", color2);
  prefs.putBool("c2auto", color2Auto);
}

void loadSettings() {
  lightOn       = prefs.getBool("on", true);
  mainColor     = CRGB(prefs.getUInt("rgb", DEFAULT_COLOR));
  brightnessPct = prefs.getUChar("bri", DEFAULT_BRIGHTNESS);
  if (brightnessPct > 100) brightnessPct = DEFAULT_BRIGHTNESS;
  displayMode   = prefs.getUChar("mode", MODE_SOLID);
  if (displayMode >= MODE_COUNT) displayMode = MODE_SOLID;
  lastEffect    = prefs.getUChar("last", MODE_RAINBOW);
  if (lastEffect == MODE_SOLID || lastEffect >= MODE_COUNT) lastEffect = MODE_RAINBOW;
  effectSpeed   = prefs.getUChar("speed", 128);
  if (effectSpeed == 0) effectSpeed = 128;
  showAll       = prefs.getBool("all", false);
  color2        = prefs.getUInt("c2", 0x0040FF);
  color2Auto    = prefs.getBool("c2auto", true);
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
  return blend(base, CRGB(255, 255, 255), 155);   // lighter shade of the same color
}

// Color for LED i at time 'now' in the current mode
CRGB effectColor(uint16_t i, uint32_t now, const CRGB& base, const CRGB& second) {
  uint32_t t = (uint64_t)now * effectSpeed / 64;   // speed 128 = 2x real time
  switch (displayMode) {
    case MODE_RAINBOW:                 // rainbow flowing along the strip
      return CHSV((uint8_t)(i * 3 + t / 12), 255, 255);

    case MODE_SNAKE: {                 // bright snake runs through the segments
      const uint16_t len = 30;
      uint16_t head = (t / 15) % NUM_LEDS;
      uint16_t dist = (head + NUM_LEDS - i) % NUM_LEDS;
      CRGB c = base;
      c.nscale8_video(dist < len ? 255 - dist * 200 / len : 45);
      return c;
    }

    case MODE_COLOR_CYCLE:             // whole display slowly changes color
      return CHSV((uint8_t)(t / 40), 255, 255);

    case MODE_BREATHE: {               // gentle pulse
      CRGB c = base;
      c.nscale8_video(70 + scale8(sin8((uint8_t)(t / 12)), 185));
      return c;
    }

    case MODE_SPARKLE:                 // random white twinkles
      return (random8() < 4) ? CRGB(255, 255, 255) : base;

    case MODE_SNAKE2: {                // main color snake over the second color
      const uint16_t len = 30;
      uint16_t head = (t / 15) % NUM_LEDS;
      uint16_t dist = (head + NUM_LEDS - i) % NUM_LEDS;
      if (dist >= len) return second;
      return blend(second, base, 255 - dist * 255 / len);
    }

    case MODE_BREATHE2:                // pulse, switching color at each dim point
    case MODE_BREATHE_RAINBOW: {
      uint32_t p = t / 12;               // one pulse = 256 steps
      uint32_t pulse = (p + 64) >> 8;    // increments at the dimmest moment
      CRGB c;
      if (displayMode == MODE_BREATHE2) c = (pulse & 1) ? second : base;
      else                              c = CHSV((uint8_t)(pulse * 40), 255, 255);
      c.nscale8_video(15 + scale8(sin8((uint8_t)p), 240));
      return c;
    }

    case MODE_WAVE2: {                 // both colors flow along the display
      uint8_t phase = (uint8_t)(i * 4 + t / 10);
      return blend(base, second, sin8(phase));
    }

    default:                           // MODE_SOLID
      return base;
  }
}

// Recolor every lit (marked) LED using the current mode
void applyEffect() {
  uint32_t now = millis();
  CRGB base = mainColor;
  CRGB second = secondColor();
  for (uint16_t i = 0; i < NUM_LEDS; i++)
    if (leds[i]) {
      // effects use left-to-right position so animations move left to right
      uint16_t pos = STRIP_STARTS_RIGHT ? (NUM_LEDS - 1 - i) : i;
      leds[i] = effectColor(pos, now, base, second);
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
bool onClockColorTemp(const String&, int& kelvin) {
  // approximate white shades for "set the clock to warm white"
  if      (kelvin <= 2400) mainColor = CRGB(255, 140,  40);
  else if (kelvin <= 3000) mainColor = CRGB(255, 170,  90);
  else if (kelvin <= 4200) mainColor = CRGB(255, 210, 160);
  else if (kelvin <= 5500) mainColor = CRGB(255, 235, 220);
  else                     mainColor = CRGB(235, 240, 255);
  saveSettings();
  return true;
}

void turnClockOnIfOff() {
  if (!lightOn) { lightOn = true; reportLight = true; }
}

bool onModePower(const String&, bool& state) {
  setMode(state ? lastEffect : MODE_SOLID);
  if (state) turnClockOnIfOff();
  saveSettings();
  Serial.printf("Google Home -> mode %u\n", displayMode);
  return true;
}
bool onModeBrightness(const String&, int& pct) {
  setMode(pctToMode(pct));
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
  delta = modeToPct(displayMode);
  saveSettings();
  return true;
}
bool onAllSegPower(const String&, bool& state) {
  showAll = state;
  if (state) turnClockOnIfOff();
  saveSettings();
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
  }
  if (strlen(ALLSEG_DEVICE_ID) > 0) {
    SinricProSwitch& all = SinricPro[ALLSEG_DEVICE_ID];
    all.onPowerState(onAllSegPower);
  }
  SinricPro.onConnected([]() { Serial.println("Connected to Sinric Pro (Google Home ready)"); });
  SinricPro.onDisconnected([]() { Serial.println("Disconnected from Sinric Pro"); });
  SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
}

// Tell Google Home about changes made on the phone page (or by a mode turning
// the clock on). Waits for 1 s of no changes, and retries if rate-limited.
void reportChanges() {
  if (!sinricEnabled()) { reportLight = reportMode = reportAll = false; return; }
  if (!(reportLight || reportMode || reportAll)) return;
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
    if (strlen(MODE_DEVICE_ID) > 0) {
      SinricProLight& mode = SinricPro[MODE_DEVICE_ID];
      bool ok = mode.sendPowerStateEvent(displayMode != MODE_SOLID);
      if (displayMode != MODE_SOLID) ok = mode.sendBrightnessEvent(modeToPct(displayMode)) && ok;
      if (ok) reportMode = false;
    } else reportMode = false;
  }
  if (reportAll) {
    if (strlen(ALLSEG_DEVICE_ID) > 0) {
      SinricProSwitch& all = SinricPro[ALLSEG_DEVICE_ID];
      if (all.sendPowerStateEvent(showAll)) reportAll = false;
    } else reportAll = false;
  }
}

// ---------- phone control page ----------

const char PAGE[] = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Clock</title><style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:20px;max-width:480px}
h1{font-size:22px;margin:0 0 16px}h2{font-size:15px;color:#aaa;margin:22px 0 8px;font-weight:500}
.g{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{padding:14px;border:0;border-radius:10px;background:#2a2a2a;color:#eee;font-size:16px}
button.on{background:#e8640c;color:#fff}input{width:100%}
input[type=color]{height:44px;border:0;background:none;margin-top:10px}
p{color:#888;font-size:13px}</style></head><body>
<h1>LED Clock</h1>
<div class="g"><button id="p1" onclick="send('on',1)">On</button>
<button id="p0" onclick="send('on',0)">Off</button></div>
<h2>Color</h2><input type="color" id="col" onchange="send('color',this.value.slice(1))">
<h2>Brightness</h2><input type="range" id="bri" min="1" max="100" onchange="send('bri',this.value)">
<h2>Mode</h2><div class="g" id="modes"></div>
<h2>Second color <span style="color:#666">(two-color modes)</span></h2>
<div class="g"><button id="a1" onclick="send('c2auto',1)">Match (lighter shade)</button>
<button id="a0" onclick="send('c2auto',0)">Custom</button></div>
<input type="color" id="c2" onchange="send('c2',this.value.slice(1))">
<h2>Speed</h2><input type="range" id="speed" min="1" max="255" onchange="send('speed',this.value)">
<h2>Display</h2><div class="g">
<button id="d0" onclick="send('all',0)">Show time</button>
<button id="d1" onclick="send('all',1)">All segments</button></div>
<p>In Google Home, set "Clock Mode" brightness to pick a mode: the % is shown on each button.</p>
<p>MAC address: <span id="mac"></span></p>
<script>
const N=["Solid","Rainbow","Snake","Color cycle","Breathe","Sparkle","Two-color snake","Two-color wave","Two-color breathe","Rainbow breathe"];
const $=id=>document.getElementById(id);const m=$('modes');
N.forEach((n,i)=>{const b=document.createElement('button');b.innerHTML=n+'<br><small style="opacity:.6">'+(i?i*10+'%':'off')+'</small>';
 b.id='m'+i;b.onclick=()=>send('mode',i);m.appendChild(b);});
function show(s){N.forEach((n,i)=>$('m'+i).className=(i==s.mode?'on':''));
 $('p1').className=s.on?'on':'';$('p0').className=s.on?'':'on';$('col').value='#'+s.color;$('bri').value=s.bri;
 $('speed').value=s.speed;$('c2').value='#'+s.c2;
 $('a1').className=s.c2auto?'on':'';$('a0').className=s.c2auto?'':'on';$('c2').style.opacity=s.c2auto?0.35:1;
 $('mac').textContent=s.mac;$('d0').className=s.all?'':'on';$('d1').className=s.all?'on':'';}
function send(k,v){fetch('/set?'+k+'='+v).then(r=>r.json()).then(show);}
fetch('/state').then(r=>r.json()).then(show);
</script></body></html>)HTML";

void sendState() {
  char buf[220];
  snprintf(buf, sizeof(buf),
           "{\"on\":%d,\"color\":\"%02x%02x%02x\",\"bri\":%u,\"mode\":%u,\"speed\":%u,"
           "\"all\":%d,\"c2\":\"%06lx\",\"c2auto\":%d,\"mac\":\"%s\"}",
           lightOn ? 1 : 0, mainColor.r, mainColor.g, mainColor.b, brightnessPct,
           displayMode, effectSpeed, showAll ? 1 : 0,
           (unsigned long)(color2 & 0xFFFFFF), color2Auto ? 1 : 0, macAddress());
  server.send(200, "application/json", buf);
}

void handleSet() {
  if (server.hasArg("on"))    { lightOn = server.arg("on").toInt() != 0; reportLight = true; }
  if (server.hasArg("color")) {
    mainColor = normalizeColor(CRGB(strtoul(server.arg("color").c_str(), nullptr, 16)));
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
  if (server.hasArg("all")) { showAll = server.arg("all").toInt() != 0; reportAll = true; }
  if (server.hasArg("c2")) {    // picking a color switches to Custom
    color2 = strtoul(server.arg("c2").c_str(), nullptr, 16) & 0xFFFFFF;
    color2Auto = false;
  }
  if (server.hasArg("c2auto")) color2Auto = server.arg("c2auto").toInt() != 0;
  saveSettings();
  lastLocalChange = millis();
  sendState();
}

void startWebServer() {
  server.on("/", []() { server.send(200, "text/html", PAGE); });
  server.on("/state", sendState);
  server.on("/set", handleSet);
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
      startWiFi(true);
    }
  }
}

// ---------- setup / loop ----------

void setup() {
  Serial.begin(115200);
  delay(200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  for (uint8_t i = 0; i < 7; i++) segPos[SEGMENT_ORDER[i]] = i;

  FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(SUPPLY_VOLTS, SUPPLY_MILLIAMPS);
  FastLED.clear(true);
  Serial.printf("Total LEDs: %u\n", NUM_LEDS);
  Serial.printf("Wi-Fi MAC address: %s\n", macAddress());

  if (WIRING_TEST) {
    FastLED.setBrightness(80);
    return;
  }

  prefs.begin("clock", false);
  loadSettings();

  startWiFi(false);
  configTzTime(TZ_INFO, NTP_SERVER);
  startWebServer();
  startSinric();
}

void loop() {
  if (WIRING_TEST) { runWiringTest(); return; }

  server.handleClient();
  if (sinricEnabled()) SinricPro.handle();
  reportChanges();
  checkButton();

  FastLED.clear();

  // IP scroll shows even if the clock is off
  if (scrolling) {
    FastLED.setBrightness(60);
    scrolling = drawIpScroll();
    FastLED.show();
    delay(20);
    return;
  }

  if (!lightOn || brightnessPct == 0) {
    FastLED.show();
    delay(50);
    return;
  }

  FastLED.setBrightness(map(brightnessPct, 0, 100, 0, 255));

  if (showAll) {
    fill_solid(leds, NUM_LEDS, MARK);          // every segment + colon
  } else {
    struct tm t;
    if (!getLocalTime(&t, 0)) {
      for (uint8_t d = 0; d < NUM_DIGITS; d++) drawMask(d, MASK_DASH, MARK);
    } else {
      int hour = t.tm_hour;
      if (!USE_24_HOUR) { hour %= 12; if (hour == 0) hour = 12; }

      uint8_t h1 = hour / 10, h2 = hour % 10;
      uint8_t m1 = t.tm_min / 10, m2 = t.tm_min % 10;

      bool blankH1 = (h1 == 0) && BLANK_LEADING_ZERO && !USE_24_HOUR;
      drawMask(0, blankH1 ? MASK_BLANK : DIGIT_MASK[h1], MARK);
      drawMask(1, DIGIT_MASK[h2], MARK);
      drawMask(2, DIGIT_MASK[m1], MARK);
      drawMask(3, DIGIT_MASK[m2], MARK);
      drawColon(!BLINK_COLON || (t.tm_sec % 2 == 0), MARK);
    }
  }

  applyEffect();
  FastLED.show();
  delay(20);   // ~50 frames per second for smooth effects
}
