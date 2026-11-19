#include "canvas.h"
#include "font6x12.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

Canvas8::Canvas8(int w, int h) : w_(w), h_(h) {
  buf_ = (uint8_t *)malloc((size_t)w * h);
}

Canvas8::~Canvas8() { free(buf_); }

void Canvas8::clear(uint8_t c) { memset(buf_, c, (size_t)w_ * h_); }

void Canvas8::pixel(int x, int y, uint8_t c) {
  if (x >= 0 && y >= 0 && x < w_ && y < h_) buf_[y * w_ + x] = c;
}

void Canvas8::hline(int x0, int x1, int y, uint8_t c) {
  if (y < 0 || y >= h_) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < 0) x0 = 0;
  if (x1 >= w_) x1 = w_ - 1;
  if (x0 > x1) return;
  memset(buf_ + y * w_ + x0, c, x1 - x0 + 1);
}

void Canvas8::fillRect(int x, int y, int w, int h, uint8_t c) {
  for (int j = y; j < y + h; j++) hline(x, x + w - 1, j, c);
}

void Canvas8::fillEllipse(float cx, float cy, float rx, float ry, uint8_t c) {
  if (rx <= 0 || ry <= 0) return;
  int y0 = (int)floorf(cy - ry), y1 = (int)ceilf(cy + ry);
  for (int y = y0; y <= y1; y++) {
    float dy = (y + 0.5f - cy) / ry;
    if (dy < -1 || dy > 1) continue;
    float dx = rx * sqrtf(1 - dy * dy);
    int xa = (int)lroundf(cx - dx), xb = (int)lroundf(cx + dx) - 1;
    if (xb >= xa) hline(xa, xb, y, c);
  }
}

void Canvas8::fillCircle(float cx, float cy, float r, uint8_t c) {
  fillEllipse(cx, cy, r, r, c);
}

void Canvas8::fillRoundRect(float x, float y, float w, float h, float r, uint8_t c) {
  if (w <= 0 || h <= 0) return;
  if (r > w / 2) r = w / 2;
  if (r > h / 2) r = h / 2;
  int ya = (int)lroundf(y), yb = (int)lroundf(y + h) - 1;
  for (int j = ya; j <= yb; j++) {
    float py = j + 0.5f, inset = 0;
    if (py < y + r) {
      float d = (y + r - py) / r;
      inset = r - r * sqrtf(fmaxf(0, 1 - d * d));
    } else if (py > y + h - r) {
      float d = (py - (y + h - r)) / r;
      inset = r - r * sqrtf(fmaxf(0, 1 - d * d));
    }
    hline((int)lroundf(x + inset), (int)lroundf(x + w - inset) - 1, j, c);
  }
}

void Canvas8::fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2,
                           uint8_t c) {
  int ya = (int)floorf(fminf(y0, fminf(y1, y2)));
  int yb = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
  float xs[3][2] = {{x0, y0}, {x1, y1}, {x2, y2}};
  for (int y = ya; y <= yb; y++) {
    float py = y + 0.5f, lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 3; i++) {
      float ax = xs[i][0], ay = xs[i][1], bx = xs[(i + 1) % 3][0], by = xs[(i + 1) % 3][1];
      if ((py < ay) == (py < by)) continue;   // edge does not cross this row
      float x = ax + (py - ay) * (bx - ax) / (by - ay);
      lo = fminf(lo, x);
      hi = fmaxf(hi, x);
    }
    if (hi >= lo) hline((int)lroundf(lo), (int)lroundf(hi) - 1, y, c);
  }
}

void Canvas8::line(float x0, float y0, float x1, float y1, float th, uint8_t c) {
  float len = hypotf(x1 - x0, y1 - y0);
  int steps = (int)(len / fmaxf(1.0f, th * 0.35f)) + 1;
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / steps;
    fillCircle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, th / 2, c);
  }
}

void Canvas8::arc(float cx, float cy, float rx, float ry, float a0, float a1, float th,
                  uint8_t c) {
  const float k = 3.14159265f / 180.0f;
  float span = fabsf(a1 - a0);
  int steps = (int)(span * k * fmaxf(rx, ry) / fmaxf(1.0f, th * 0.35f)) + 1;
  for (int i = 0; i <= steps; i++) {
    float a = (a0 + (a1 - a0) * i / steps) * k;
    fillCircle(cx + rx * cosf(a), cy + ry * sinf(a), th / 2, c);
  }
}

int Canvas8::textWidth(const char *s, int scale) {
  return (int)strlen(s) * kCharW * scale;
}

int Canvas8::text(int x, int y, const char *s, int scale, uint8_t c) {
  int x0 = x;
  for (; *s; s++, x += kCharW * scale) {
    unsigned char ch = (unsigned char)*s;
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = kFont6x12[ch - 32];
    for (int r = 0; r < kCharH; r++)
      for (int col = 0; col < kCharW; col++)
        if (g[r] & (1 << (kCharW - 1 - col)))
          fillRect(x + col * scale, y + r * scale, scale, scale, c);
  }
  return x - x0;
}
