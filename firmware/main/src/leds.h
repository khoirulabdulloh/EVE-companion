// WS2812B LED rings on PIN_LED_DATA, driven by the RMT peripheral. Phase 2 bench step: a color test
// only; state indication (listening, thinking, speaking) comes later.
#pragma once

#include <stdint.h>

namespace leds {
constexpr int kCount = 24;  // two rings of up to 12; extra pixels beyond the chain are ignored

void fill(uint8_t r, uint8_t g, uint8_t b);  // every pixel the same color
// Lights the rings in one color at brightness 0..100 %, or turns them off. 100 % is capped at half
// of full scale (24 white pixels then draw about 0.7 A from the 5 V rail).
void set(bool on, uint8_t r, uint8_t g, uint8_t b, float brightnessPct);
void test();  // red, green, blue, white, then a chase; ends with all off (blocks about 6 s)
}  // namespace leds
