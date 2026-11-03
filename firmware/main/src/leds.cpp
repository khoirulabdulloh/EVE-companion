#include "leds.h"

#include <Arduino.h>

#include "console.h"
#include "pins.h"

namespace leds {
namespace {
constexpr uint8_t kTestLevel = 40;  // of 255; keeps a 24-pixel white test near 0.4 A on the 5 V rail
constexpr uint8_t kMaxLevel = 128;  // set() at 100 %: about 0.7 A for 24 white pixels
rmt_data_t symbols[kCount * 24];
uint8_t pixels[kCount][3];  // r, g, b
bool ready = false;

void encode(int index, uint8_t value) {
  // 10 MHz RMT tick: 0 bit = 0.4 us high + 0.85 us low, 1 bit = 0.8 us high + 0.45 us low.
  for (int bit = 7; bit >= 0; bit--, index++) {
    const bool one = value & (1 << bit);
    symbols[index].level0 = 1;
    symbols[index].duration0 = one ? 8 : 4;
    symbols[index].level1 = 0;
    symbols[index].duration1 = one ? 4 : 8;
  }
}

void show() {
  if (!ready) {
    ready = rmtInit(PIN_LED_DATA, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
    if (!ready) {
      Console.printf("leds: RMT init failed on GPIO %d\n", PIN_LED_DATA);
      return;
    }
  }
  for (int p = 0; p < kCount; p++) {  // WS2812B order is G, R, B
    encode(p * 24, pixels[p][1]);
    encode(p * 24 + 8, pixels[p][0]);
    encode(p * 24 + 16, pixels[p][2]);
  }
  rmtWrite(PIN_LED_DATA, symbols, RMT_SYMBOLS_OF(symbols), RMT_WAIT_FOR_EVER);
  delayMicroseconds(300);  // reset gap (> 280 us low)
}
}  // namespace

void fill(uint8_t r, uint8_t g, uint8_t b) {
  for (auto& p : pixels) {
    p[0] = r;
    p[1] = g;
    p[2] = b;
  }
  show();
}

void set(bool on, uint8_t r, uint8_t g, uint8_t b, float brightnessPct) {
  if (!on) {
    fill(0, 0, 0);
    return;
  }
  const float scale = constrain(brightnessPct, 0.0f, 100.0f) / 100.0f * kMaxLevel / 255.0f;
  fill(lroundf(r * scale), lroundf(g * scale), lroundf(b * scale));
}

void test() {
  const uint8_t L = kTestLevel;
  const uint8_t colors[][3] = {{L, 0, 0}, {0, L, 0}, {0, 0, L}, {L, L, L}};
  const char* names[] = {"red", "green", "blue", "white"};
  for (int i = 0; i < 4; i++) {
    Console.printf("leds: %s\n", names[i]);
    fill(colors[i][0], colors[i][1], colors[i][2]);
    delay(1000);
  }
  Console.printf("leds: chase over %d pixels\n", kCount);
  for (int i = 0; i < kCount; i++) {
    fill(0, 0, 0);
    pixels[i][2] = L;
    show();
    delay(80);
  }
  fill(0, 0, 0);
  Console.println("leds: done (off)");
}
}  // namespace leds
