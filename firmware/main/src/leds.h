// WS2812B LED rings on PIN_LED_DATA, driven by the RMT peripheral. Phase 2 bench step: a color test
// only; state indication (listening, thinking, speaking) comes later.
#pragma once

#include <stdint.h>

namespace leds {
constexpr int kCount = 24;  // two rings of up to 12; extra pixels beyond the chain are ignored

void fill(uint8_t r, uint8_t g, uint8_t b);  // every pixel the same color
void test();  // red, green, blue, white, then a chase; ends with all off (blocks about 6 s)
}  // namespace leds
