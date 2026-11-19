// Minimal ST7789V driver for the Waveshare 2inch LCD (240x320), using the
// Arduino SPI library. Only what the face renderer needs: init, rotation,
// and pushing an 8-bit indexed canvas through a palette.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "canvas.h"

class St7789 {
 public:
  // Always landscape 320x240. rotation 0..3: normal, 180 deg, mirrored x2.
  // bgr swaps red and blue; invert = INVON (the Waveshare panel needs it).
  void begin(uint32_t spiHz, uint8_t rotation, bool bgr, bool invert);
  void setRotation(uint8_t rotation);
  void setSpeed(uint32_t hz) { hz_ = hz; }
  uint32_t speed() const { return hz_; }
  int width() const { return w_; }
  int height() const { return h_; }
  void fill(uint16_t color);
  void colorBars();   // bench test: 8 vertical bars
  // Pushes the whole canvas (must match width x height).
  void push(const Canvas8 &c, const uint16_t palette[16]);

 private:
  void cmd(uint8_t c);
  void data(const uint8_t *d, size_t n);
  void cmdData(uint8_t c, const uint8_t *d, size_t n);
  void window(int x0, int y0, int x1, int y1);
  void begin_();
  void end_();
  uint32_t hz_ = 40000000;
  uint8_t madctlColor_ = 0;
  int w_ = 320, h_ = 240;
  uint8_t line_[320 * 2 * 2];   // two rows of RGB565, big-endian
};
