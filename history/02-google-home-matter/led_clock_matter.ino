/*
 * ESP32 7-Segment LED Strip Clock  —  Google Home (Matter) edition
 * ----------------------------------------------------------------
 * GOOGLE HOME: the clock shows up as a color light
 *   - on/off, color and brightness from the Google Home app or by voice
 *   - use it in routines (e.g. dim at night)
 *
 * PHONE CONTROL PAGE: display modes
 *   - Solid, Rainbow, Snake, Color cycle, Breathe, Sparkle + speed
 *   - show the time, or light every segment (lamp / decoration mode)
 *   Open http://<clock IP> in your phone's browser (same Wi-Fi).
 *   Don't know the IP? Tap BOOT quickly and the clock scrolls it.
 *
 * Time comes from the internet (NTP), daylight saving handled automatically.
 *
 * REQUIREMENTS
 *   - Arduino-ESP32 core 3.x (Boards Manager -> "esp32" by Espressif)
 *   - Libraries (Library Manager): "FastLED", and "WiFiManager" by tzapu
 *   - Tools > Board > "ESP32 Dev Module"
 *   - Tools > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)"
 *   - A Google Matter hub on your network (Nest Mini, Nest Audio, Nest Hub, etc.)
 *
 * LAYOUT: one continuous strip, 5 LEDs per segment, 1 LED per colon dot:
 *   [Digit 1][Digit 2][Colon (2 LEDs)][Digit 3][Digit 4]  = 142 LEDs
 *        _a_
 *      f|   |b
 *        -g-
 *      e|   |c
 *        -d-
 *
 * WIFI SETUP FROM YOUR PHONE
 *   If the clock can't join a saved network it shows "AP" in blue and makes
 *   its own Wi-Fi:  name LED-Clock-Setup   password clocksetup
 *   Join it, a setup page opens (or browse to 192.168.4.1), pick your Wi-Fi,
 *   Save. The clock restarts and connects.
 *
 * BUTTON (BOOT, GPIO 0)
 *   quick tap            -> scroll the clock's IP address across the display
 *   hold 2-8 s, release  -> open Wi-Fi setup
 *   hold 10 s            -> remove the clock from Google Home (re-pair)
 */

#include <Matter.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <FastLED.h>
#include <time.h>

// ===================== USER CONFIG =====================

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
constexpr uint8_t COLON_AFTER_DIGIT = 2;

// Order the strip runs through the segments inside ONE digit.
enum Seg : uint8_t { A, B, C, D, E, F, G };
const uint8_t SEGMENT_ORDER[7] = { F, A, B, C, D, E, G };

const bool WIRING_TEST = false;

// --- Display behavior ---
const bool USE_24_HOUR        = false;
const bool BLANK_LEADING_ZERO = true;   // "9:05" instead of "09:05"
const bool BLINK_COLON        = true;

// Color used before Google Home sets one.
// Matter HSV: hue 0-254 (= 0-360 deg), sat 0-254, brightness 0-254
const uint8_t DEFAULT_HUE = 11;    // warm orange
const uint8_t DEFAULT_SAT = 254;
const uint8_t DEFAULT_VAL = 120;

// Power limit (FastLED overestimates your LEDs, so this is generous).
// 3 A supply -> 6000, 4 A or bigger -> 8000
const uint8_t  SUPPLY_VOLTS     = 5;
const uint32_t SUPPLY_MILLIAMPS = 6000;

// =================== END USER CONFIG ===================

constexpr uint16_t LEDS_PER_DIGIT = 7 * LEDS_PER_SEGMENT;
constexpr uint16_t NUM_LEDS = NUM_DIGITS * LEDS_PER_DIGIT + COLON_LEDS;

CRGB leds[NUM_LEDS];
uint8_t segPos[7];

MatterColorLight ClockLight;
Preferences prefs;
WebServer server(80);

// Shared between the Matter callback and loop()
volatile bool    lightOn = true;
volatile uint8_t curHue = DEFAULT_HUE, curSat = DEFAULT_SAT, curVal = DEFAULT_VAL;

// Display modes (set from the phone page)
enum Mode : uint8_t { MODE_SOLID, MODE_RAINBOW, MODE_SNAKE, MODE_COLOR_CYCLE,
                      MODE_BREATHE, MODE_SPARKLE, MODE_COUNT };
uint8_t displayMode = MODE_SOLID;
uint8_t effectSpeed = 128;       // 1-255
bool    showAll     = false;     // true = light every segment instead of the time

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

// ---------- drawing ----------

uint16_t digitStart(uint8_t d) {
  return d * LEDS_PER_DIGIT + (d >= COLON_AFTER_DIGIT ? COLON_LEDS : 0);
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

CRGB baseColor() {
  uint8_t h = (uint16_t)curHue * 255 / 254;
  uint8_t s = (uint16_t)curSat * 255 / 254;
  CRGB rgb;
  hsv2rgb_spectrum(CHSV(h, s, 255), rgb);
  return rgb;
}

// Color for LED i at time 'now' in the current mode
CRGB effectColor(uint16_t i, uint32_t now, const CRGB& base) {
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

    default:                           // MODE_SOLID
      return base;
  }
}

// Recolor every lit (marked) LED using the current mode
void applyEffect() {
  uint32_t now = millis();
  CRGB base = baseColor();
  for (uint16_t i = 0; i < NUM_LEDS; i++)
    if (leds[i]) leds[i] = effectColor(i, now, base);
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

// ---------- phone control page ----------

const char PAGE[] = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>LED Clock</title><style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:20px;max-width:480px}
h1{font-size:22px;margin:0 0 16px}h2{font-size:15px;color:#aaa;margin:22px 0 8px;font-weight:500}
.g{display:grid;grid-template-columns:1fr 1fr;gap:10px}
button{padding:14px;border:0;border-radius:10px;background:#2a2a2a;color:#eee;font-size:16px}
button.on{background:#e8640c;color:#fff}input{width:100%}
p{color:#888;font-size:13px}</style></head><body>
<h1>LED Clock</h1>
<h2>Mode</h2><div class="g" id="modes"></div>
<h2>Speed</h2><input type="range" id="speed" min="1" max="255" oninput="send('speed',this.value)">
<h2>Display</h2><div class="g">
<button id="d0" onclick="send('all',0)">Show time</button>
<button id="d1" onclick="send('all',1)">All segments</button></div>
<p>Color, brightness and on/off are in the Google Home app.</p>
<script>
const N=["Solid","Rainbow","Snake","Color cycle","Breathe","Sparkle"];
const m=document.getElementById('modes');
N.forEach((n,i)=>{const b=document.createElement('button');b.textContent=n;b.id='m'+i;
 b.onclick=()=>send('mode',i);m.appendChild(b);});
function show(s){N.forEach((n,i)=>document.getElementById('m'+i).className=(i==s.mode?'on':''));
 document.getElementById('speed').value=s.speed;
 document.getElementById('d0').className=s.all?'':'on';document.getElementById('d1').className=s.all?'on':'';}
function send(k,v){fetch('/set?'+k+'='+v).then(r=>r.json()).then(show);}
fetch('/state').then(r=>r.json()).then(show);
</script></body></html>)HTML";

void sendState() {
  char buf[80];
  snprintf(buf, sizeof(buf), "{\"mode\":%u,\"speed\":%u,\"all\":%d}",
           displayMode, effectSpeed, showAll ? 1 : 0);
  server.send(200, "application/json", buf);
}

void handleSet() {
  if (server.hasArg("mode")) {
    int m = server.arg("mode").toInt();
    if (m >= 0 && m < MODE_COUNT) displayMode = m;
  }
  if (server.hasArg("speed")) {
    int s = server.arg("speed").toInt();
    effectSpeed = s < 1 ? 1 : (s > 255 ? 255 : s);
  }
  if (server.hasArg("all")) showAll = server.arg("all").toInt() != 0;
  prefs.putUChar("mode", displayMode);
  prefs.putUChar("speed", effectSpeed);
  prefs.putBool("all", showAll);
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
  WiFiManager wm;
  wm.setConnectTimeout(30);        // seconds to try the saved network
  wm.setConfigPortalTimeout(300);  // close setup after 5 min, reboot, try again
  wm.setAPCallback([](WiFiManager*) {
    Serial.printf("Wi-Fi setup open: join \"%s\" (password \"%s\") on your phone\n",
                  PORTAL_NAME, PORTAL_PASS);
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

// ---------- Matter ----------

bool onLightChange(bool state, espHsvColor_t hsv) {
  lightOn = state;
  curHue = hsv.h;
  curSat = hsv.s;
  curVal = hsv.v;
  prefs.putBool("on", state);
  prefs.putUInt("hsv", (uint32_t)hsv.h << 16 | (uint32_t)hsv.s << 8 | hsv.v);
  Serial.printf("Google Home -> %s  H:%u S:%u V:%u\n",
                state ? "ON" : "OFF", hsv.h, hsv.s, hsv.v);
  return true;
}

// ---------- button ----------

void checkButton() {
  static uint32_t pressedAt = 0;
  static bool handled = false;
  bool down = digitalRead(BUTTON_PIN) == LOW;

  if (down) {
    if (pressedAt == 0) { pressedAt = millis(); handled = false; }
    if (!handled && millis() - pressedAt >= 10000) {
      handled = true;
      Serial.println("Removing Matter pairing (decommission)...");
      Matter.decommission();
    }
  } else if (pressedAt != 0) {
    uint32_t held = millis() - pressedAt;
    pressedAt = 0;
    if (handled) return;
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

  if (WIRING_TEST) {
    FastLED.setBrightness(80);
    return;
  }

  // Restore last settings so a power blip doesn't reset them
  prefs.begin("clock", false);
  lightOn = prefs.getBool("on", true);
  uint32_t packed = prefs.getUInt("hsv",
      (uint32_t)DEFAULT_HUE << 16 | (uint32_t)DEFAULT_SAT << 8 | DEFAULT_VAL);
  curHue = packed >> 16; curSat = packed >> 8; curVal = packed;
  displayMode = prefs.getUChar("mode", MODE_SOLID);
  if (displayMode >= MODE_COUNT) displayMode = MODE_SOLID;
  effectSpeed = prefs.getUChar("speed", 128);
  if (effectSpeed == 0) effectSpeed = 128;
  showAll = prefs.getBool("all", false);

  startWiFi(false);
  configTzTime(TZ_INFO, NTP_SERVER);
  startWebServer();

  espHsvColor_t startHsv = { curHue, curSat, curVal };
  ClockLight.begin(lightOn, startHsv);
  ClockLight.onChange(onLightChange);
  Matter.begin();

  if (Matter.isDeviceCommissioned()) {
    Serial.println("Already paired with Google Home.");
    ClockLight.updateAccessory();
  }
}

void loop() {
  if (WIRING_TEST) { runWiringTest(); return; }

  server.handleClient();
  checkButton();

  static uint32_t lastPairMsg = 0;
  if (!Matter.isDeviceCommissioned() && millis() - lastPairMsg > 10000) {
    lastPairMsg = millis();
    Serial.println("\n=== Not paired yet. In Google Home: + > Set up device > New device > Matter ===");
    Serial.printf("Manual pairing code: %s\n", Matter.getManualPairingCode().c_str());
    Serial.printf("QR code (open in browser): %s\n", Matter.getOnboardingQRCodeUrl().c_str());
  }

  FastLED.clear();

  // IP scroll shows even if the light is off in Google Home
  if (scrolling) {
    FastLED.setBrightness(60);
    scrolling = drawIpScroll();
    FastLED.show();
    delay(20);
    return;
  }

  if (!lightOn) {
    FastLED.show();
    delay(50);
    return;
  }

  uint8_t bright = curVal;
  FastLED.setBrightness(bright ? bright : 1);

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
