// 8-bit indexed frame buffer (one byte per pixel = palette index).
// 320x240 needs 76.8 KB, which fits in the classic ESP32's heap, while a
// 16-bit buffer (153.6 KB) would not. Converted to RGB565 row by row when
// pushed to the LCD.
#pragma once
#include <stdint.h>

class Canvas8 {
 public:
  Canvas8(int w, int h);
  ~Canvas8();
  bool ok() const { return buf_ != nullptr; }
  int width() const { return w_; }
  int height() const { return h_; }
  const uint8_t *row(int y) const { return buf_ + y * w_; }

  void clear(uint8_t c);
  void pixel(int x, int y, uint8_t c);
  void hline(int x0, int x1, int y, uint8_t c);
  void fillRect(int x, int y, int w, int h, uint8_t c);
  void fillCircle(float cx, float cy, float r, uint8_t c);
  void fillEllipse(float cx, float cy, float rx, float ry, uint8_t c);
  void fillRoundRect(float x, float y, float w, float h, float r, uint8_t c);
  void fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t c);
  // Round-capped line of thickness th.
  void line(float x0, float y0, float x1, float y1, float th, uint8_t c);
  // Elliptic arc from angle a0 to a1 (degrees, 0 = right, 90 = down).
  void arc(float cx, float cy, float rx, float ry, float a0, float a1, float th, uint8_t c);

  // 6x12 font, scaled by s. Returns the width drawn.
  int text(int x, int y, const char *s, int scale, uint8_t c);
  static int textWidth(const char *s, int scale);
  static constexpr int kCharW = 6, kCharH = 12;

 private:
  int w_, h_;
  uint8_t *buf_;
};
