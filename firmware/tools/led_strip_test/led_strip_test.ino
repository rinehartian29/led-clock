// LED strip test: lights every LED white at low brightness.
// Used to check the strip, wiring and power before running the clock code.
#include <FastLED.h>

#define DATA_PIN     5        // GPIO connected to the strip's DIN
#define NUM_LEDS     142       // total LEDs (4 digits x 7 segments x 5 LEDs + 2 colon = 142)
#define LED_TYPE     WS2812B
#define COLOR_ORDER  GRB
#define BRIGHTNESS   50       // 0-255, keep low for testing

CRGB leds[NUM_LEDS];

void setup() {
  FastLED.addLeds<LED_TYPE, DATA_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setBrightness(BRIGHTNESS);
  fill_solid(leds, NUM_LEDS, CRGB::White);
  FastLED.show();
}

void loop() {
}
