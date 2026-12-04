/*
 * ESP32 7-Segment LED Strip Clock
 * --------------------------------
 * - Addressable LEDs (WS2812B / SK6812 etc.) arranged as 7-segment digits
 * - Time from NTP over WiFi (auto DST, resyncs hourly) - no RTC needed
 * - 12/24 hour, blinking colon, night dimming, wiring test mode
 *
 * Library needed: FastLED (Arduino Library Manager -> "FastLED")
 * Board: any ESP32 (Arduino-ESP32 core)
 *
 * WIRING ASSUMPTION (change in config if yours differs):
 *   One continuous strip, data flows left -> right:
 *   [Digit 1][Digit 2][Colon][Digit 3][Digit 4]
 *   Inside each digit the strip runs through the 7 segments in the order
 *   given by SEGMENT_ORDER below. Each segment has LEDS_PER_SEGMENT LEDs.
 *
 *   Segment letters (standard):
 *        _a_
 *      f|   |b
 *        -g-
 *      e|   |c
 *        -d-
 */

#include <WiFi.h>
#include <FastLED.h>
#include <time.h>

// ===================== USER CONFIG =====================

// --- WiFi / time ---
const char* WIFI_SSID  = "YOUR_WIFI_NAME";
const char* WIFI_PASS  = "YOUR_WIFI_PASSWORD";
const char* NTP_SERVER = "pool.ntp.org";
// POSIX timezone string. US Eastern with DST:
const char* TZ_INFO    = "EST5EDT,M3.2.0,M11.1.0";
// Other examples: Central "CST6CDT,M3.2.0,M11.1.0"
//                 Pacific "PST8PDT,M3.2.0,M11.1.0"

// --- LED hardware ---
#define DATA_PIN     5          // GPIO connected to strip DIN
#define LED_TYPE     WS2812B
#define COLOR_ORDER  GRB        // try RGB if colors look wrong

// --- Layout ---
constexpr uint8_t LEDS_PER_SEGMENT  = 3;  // LEDs in each segment
constexpr uint8_t NUM_DIGITS        = 4;
constexpr uint8_t COLON_LEDS        = 2;  // set 0 if no colon
constexpr uint8_t COLON_AFTER_DIGIT = 2;  // colon sits after this many digits

// Order the strip passes through the segments inside ONE digit.
// Use WIRING_TEST mode below to figure this out for your build.
enum Seg : uint8_t { A, B, C, D, E, F, G };
const uint8_t SEGMENT_ORDER[7] = { A, B, C, D, E, F, G };

// --- Display behavior ---
const bool USE_24_HOUR        = false;
const bool BLANK_LEADING_ZERO = true;   // "9:05" instead of "09:05" (12h only)
const bool BLINK_COLON        = true;

CRGB DIGIT_COLOR = CRGB(255, 60, 0);    // warm orange
CRGB COLON_COLOR = CRGB(255, 60, 0);

const uint8_t DAY_BRIGHTNESS   = 120;   // 0-255
const uint8_t NIGHT_BRIGHTNESS = 15;
const uint8_t NIGHT_START_HOUR = 22;    // 10 PM
const uint8_t NIGHT_END_HOUR   = 7;     // 7 AM

// Power limit for the strip's power supply (protects PSU & USB)
const uint8_t  SUPPLY_VOLTS    = 5;
const uint32_t SUPPLY_MILLIAMPS = 2000;

// Set true to step through the first digit's segments one at a time,
// printing which strip block is lit. Use it to fill in SEGMENT_ORDER.
const bool WIRING_TEST = false;

// =================== END USER CONFIG ===================

constexpr uint16_t LEDS_PER_DIGIT = 7 * LEDS_PER_SEGMENT;
constexpr uint16_t NUM_LEDS = NUM_DIGITS * LEDS_PER_DIGIT + COLON_LEDS;

CRGB leds[NUM_LEDS];
uint8_t segPos[7];  // segment letter -> position within digit

// Bit 0 = a ... bit 6 = g
const uint8_t DIGIT_MASK[10] = {
  0x3F, // 0
  0x06, // 1
  0x5B, // 2
  0x4F, // 3
  0x66, // 4
  0x6D, // 5
  0x7D, // 6
  0x07, // 7
  0x7F, // 8
  0x6F  // 9
};
const uint8_t MASK_DASH  = 0x40;  // just segment g
const uint8_t MASK_BLANK = 0x00;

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

void drawColon(bool on) {
  if (COLON_LEDS == 0) return;
  uint16_t start = COLON_AFTER_DIGIT * LEDS_PER_DIGIT;
  for (uint8_t i = 0; i < COLON_LEDS; i++)
    leds[start + i] = on ? COLON_COLOR : CRGB::Black;
}

void connectWiFi() {
  Serial.printf("Connecting to %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  uint32_t startMs = millis();
  uint8_t spin = 0;
  while (WiFi.status() != WL_CONNECTED && millis() - startMs < 20000) {
    // Little "loading" animation: one dash walks across the digits
    FastLED.clear();
    drawMask(spin % NUM_DIGITS, MASK_DASH, CRGB::Blue);
    FastLED.show();
    spin++;
    Serial.print(".");
    delay(300);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nConnected, IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nWiFi failed - will keep retrying in background.");
  }
}

void runWiringTest() {
  // Lights each LEDS_PER_SEGMENT block of digit 1 in strip order.
  // Watch which physical segment lights for each block number,
  // then write those letters into SEGMENT_ORDER in that order.
  static uint8_t block = 0;
  FastLED.clear();
  uint16_t start = block * LEDS_PER_SEGMENT;
  for (uint8_t i = 0; i < LEDS_PER_SEGMENT; i++) leds[start + i] = CRGB::White;
  FastLED.show();
  Serial.printf("Strip block %u lit -> this is SEGMENT_ORDER[%u]\n", block, block);
  block = (block + 1) % 7;
  delay(1500);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  for (uint8_t i = 0; i < 7; i++) segPos[SEGMENT_ORDER[i]] = i;

  FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setMaxPowerInVoltsAndMilliamps(SUPPLY_VOLTS, SUPPLY_MILLIAMPS);
  FastLED.setBrightness(DAY_BRIGHTNESS);
  FastLED.clear(true);

  Serial.printf("Total LEDs: %u\n", NUM_LEDS);

  if (WIRING_TEST) return;

  connectWiFi();
  configTzTime(TZ_INFO, NTP_SERVER);  // ESP32 resyncs automatically (~hourly)
}

void loop() {
  if (WIRING_TEST) { runWiringTest(); return; }

  struct tm t;
  FastLED.clear();

  if (!getLocalTime(&t, 0)) {
    // No time yet: show "-- --"
    for (uint8_t d = 0; d < NUM_DIGITS; d++) drawMask(d, MASK_DASH, DIGIT_COLOR);
    FastLED.show();
    delay(200);
    return;
  }

  // Night dimming
  bool night = (NIGHT_START_HOUR > NIGHT_END_HOUR)
                 ? (t.tm_hour >= NIGHT_START_HOUR || t.tm_hour < NIGHT_END_HOUR)
                 : (t.tm_hour >= NIGHT_START_HOUR && t.tm_hour < NIGHT_END_HOUR);
  FastLED.setBrightness(night ? NIGHT_BRIGHTNESS : DAY_BRIGHTNESS);

  int hour = t.tm_hour;
  if (!USE_24_HOUR) {
    hour %= 12;
    if (hour == 0) hour = 12;
  }

  uint8_t h1 = hour / 10, h2 = hour % 10;
  uint8_t m1 = t.tm_min / 10, m2 = t.tm_min % 10;

  bool blankH1 = (h1 == 0) && BLANK_LEADING_ZERO && !USE_24_HOUR;
  drawMask(0, blankH1 ? MASK_BLANK : DIGIT_MASK[h1], DIGIT_COLOR);
  drawMask(1, DIGIT_MASK[h2], DIGIT_COLOR);
  drawMask(2, DIGIT_MASK[m1], DIGIT_COLOR);
  drawMask(3, DIGIT_MASK[m2], DIGIT_COLOR);

  drawColon(!BLINK_COLON || (t.tm_sec % 2 == 0));

  FastLED.show();

  static int lastMin = -1;
  if (t.tm_min != lastMin) {
    lastMin = t.tm_min;
    Serial.printf("%02d:%02d:%02d\n", t.tm_hour, t.tm_min, t.tm_sec);
  }

  delay(100);
}
