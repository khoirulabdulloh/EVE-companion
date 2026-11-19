#include "faces.h"
#include <math.h>
#include <string.h>

using proto::Face;

static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static const float kPi = 3.14159265f;

// Small deterministic hash so idle motion looks random but needs no RNG.
static uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
  return x;
}
static float rnd(uint32_t seed) { return (hash32(seed) & 0xFFFF) / 65535.0f; }  // 0..1

// Face geometry (landscape 320x240).
static const float kEyeY = 98, kEyeDX = 62, kEyeW = 72, kEyeH = 92, kEyeR = 30;
static const float kCx = 160, kMouthY = 172;

// 1 = open, 0 = closed. Blinks every 3-6 s and once when the face changes.
static float blinkOpen(const FaceState &s, uint32_t now) {
  float open = 1;
  uint32_t since = now - s.faceSinceMs;
  if (since < 260) open = fabsf((float)since - 130) / 130.0f;
  uint32_t slot = now / 4500, inSlot = now % 4500;
  uint32_t at = 500 + (uint32_t)(rnd(slot * 7 + 1) * 3000);
  if (inSlot >= at && inSlot < at + 160) {
    float b = fabsf((float)(inSlot - at) - 80) / 80.0f;
    if (b < open) open = b;
  }
  return open < 0.08f ? 0.08f : open;
}

// Idle wander: hold a random gaze target for 1.5-3.5 s, ease towards it.
static void gaze(const FaceState &s, uint32_t now, float *gx, float *gy) {
  if (s.lookActive) { *gx = s.lookX; *gy = s.lookY; return; }
  uint32_t slot = now / 2600;
  float tx = (rnd(slot * 3 + 11) - 0.5f) * 1.2f, ty = (rnd(slot * 5 + 17) - 0.5f) * 0.8f;
  if (rnd(slot * 13) < 0.4f) { tx = 0; ty = 0; }
  float px = (rnd((slot - 1) * 3 + 11) - 0.5f) * 1.2f, py = (rnd((slot - 1) * 5 + 17) - 0.5f) * 0.8f;
  if (rnd((slot - 1) * 13) < 0.4f) { px = 0; py = 0; }
  float k = fminf(1.0f, (now % 2600) / 250.0f);
  k = k * k * (3 - 2 * k);
  *gx = px + (tx - px) * k;
  *gy = py + (ty - py) * k;
}

static void roundEye(Canvas8 &c, float cx, float cy, float w, float h, float open) {
  float hh = h * open;
  c.fillRoundRect(cx - w / 2, cy - hh / 2, w, hh, fminf(kEyeR, hh / 2), kEye);
  if (open > 0.5f) c.fillCircle(cx - w * 0.2f, cy - hh * 0.24f, 8, kEyeHi);
}

// Upper arch "^" eye (happy, tasty).
static void archEye(Canvas8 &c, float cx, float cy, float w, float h) {
  c.fillEllipse(cx, cy, w / 2, h / 2, kEye);
  c.fillEllipse(cx, cy + h * 0.30f, w / 2 + 6, h / 2, kBg);
}

// Sad eye: outer top corner cut by a slanted lid. side = -1 left, +1 right.
static void sadEye(Canvas8 &c, float cx, float cy, float w, float h, float open, int side) {
  roundEye(c, cx, cy, w, h, open);
  float top = cy - h * open / 2 - 4;
  float outer = cx + side * (w / 2 + 6), inner = cx - side * (w / 2 + 6);
  c.fillTriangle(outer, top, inner, top, outer, top + h * 0.55f, kBg);
}

static void smile(Canvas8 &c, float cx, float cy, float rx, float ry, float th) {
  c.arc(cx, cy, rx, ry, 25, 155, th, kMouth);
}
static void frown(Canvas8 &c, float cx, float cy, float rx, float ry, float th) {
  c.arc(cx, cy + ry, rx, ry, 205, 335, th, kMouth);
}

static void talkingMouth(Canvas8 &c, float cx, float cy, uint32_t now) {
  float t = now / 1000.0f;
  float open = fabsf(sinf(t * 11.0f)) * 0.7f + fabsf(sinf(t * 4.3f)) * 0.3f;
  float ry = 4 + 14 * open;
  c.fillEllipse(cx, cy, 24, ry + 3, kMouth);
  c.fillEllipse(cx, cy, 19, ry, kMouthIn);
}

static void zzz(Canvas8 &c, float x, float y, uint32_t now) {
  for (int i = 0; i < 3; i++) {
    float p = fmodf(now / 2400.0f + i / 3.0f, 1.0f);
    float scale = 1 + p * 2.2f;
    int s = (int)scale;
    float a = p < 0.15f ? p / 0.15f : (p > 0.8f ? (1 - p) / 0.2f : 1);
    if (a < 0.3f) continue;
    c.text((int)(x + p * 40 + sinf(p * 6) * 6), (int)(y - p * 70), "z", s, kZ);
  }
}

static void tear(Canvas8 &c, float x, float y) {
  c.fillCircle(x, y, 6, kTear);
  c.fillTriangle(x - 6, y - 1, x + 6, y - 1, x, y - 14, kTear);
}

static void setPalette(const FaceState &s, uint16_t *p) {
  for (int i = 0; i < 16; i++) p[i] = 0;
  p[kBg] = rgb(0, 0, 0);
  p[kEye] = rgb(40, 220, 255);
  p[kEyeHi] = rgb(225, 250, 255);
  p[kCheek] = rgb(255, 110, 150);
  p[kTear] = rgb(110, 170, 255);
  p[kTongue] = rgb(255, 90, 120);
  p[kGlass] = rgb(28, 30, 40);
  p[kGlassHi] = rgb(120, 130, 160);
  p[kRed] = rgb(255, 40, 40);
  p[kText] = rgb(240, 240, 240);
  p[kCaptionBg] = rgb(20, 26, 40);
  p[kZ] = rgb(120, 140, 200);
  p[kMouthIn] = rgb(120, 20, 40);
  switch (s.face) {
    case Face::Happy: case Face::Tasty: p[kEye] = rgb(70, 240, 210); break;
    case Face::Sad: case Face::Crying: p[kEye] = rgb(70, 140, 255); break;
    case Face::Sleepy: p[kEye] = rgb(40, 150, 200); break;
    case Face::Confused: p[kEye] = rgb(150, 200, 255); break;
    case Face::Curious: p[kEye] = rgb(0, 230, 255); break;
    default: break;
  }
  if (s.asleep) p[kEye] = rgb(30, 90, 130);
  p[kMouth] = p[kEye];
}

// Splits txt into at most 2 lines of up to perLine chars, breaking at a space when possible.
// Returns the number of lines (0 if it does not fit).
static int wrap2(const char *txt, int perLine, char out[2][64]) {
  int n = (int)strlen(txt);
  if (n <= perLine) { memcpy(out[0], txt, n); out[0][n] = 0; return 1; }
  int cut = perLine;
  for (int i = perLine; i > perLine / 2; i--)
    if (txt[i] == ' ') { cut = i; break; }
  const char *rest = txt + cut + (txt[cut] == ' ' ? 1 : 0);
  int m = (int)strlen(rest);
  if (m > perLine) return 0;
  memcpy(out[0], txt, cut); out[0][cut] = 0;
  memcpy(out[1], rest, m); out[1][m] = 0;
  return 2;
}

static void caption(Canvas8 &c, const char *txt) {
  if (!txt[0]) return;
  char lines[2][64];
  int scale = 2;
  int n = wrap2(txt, c.width() / (Canvas8::kCharW * 2) - 1, lines);   // 25 per line
  if (n == 0) { scale = 1; n = wrap2(txt, c.width() / Canvas8::kCharW - 2, lines); }
  if (n == 0) return;
  int lineH = Canvas8::kCharH * scale + 2;
  int top = c.height() - n * lineH - 8;
  c.fillRect(0, top - 4, c.width(), c.height() - top + 4, kCaptionBg);
  for (int i = 0; i < n; i++)
    c.text((c.width() - Canvas8::textWidth(lines[i], scale)) / 2, top + i * lineH, lines[i], scale, kText);
}

void drawFace(Canvas8 &c, const FaceState &s, uint32_t now, uint16_t *palette) {
  setPalette(s, palette);
  c.clear(kBg);
  const float t = now / 1000.0f;
  float gx, gy;
  gaze(s, now, &gx, &gy);
  float ox = gx * 22, oy = gy * 14;
  float lx = kCx - kEyeDX + ox, rx = kCx + kEyeDX + ox, ey = kEyeY + oy;
  float open = blinkOpen(s, now);

  if (s.asleep) {
    float breathe = sinf(t * 1.6f) * 2;
    c.arc(lx, ey + breathe, 28, 14, 15, 165, 7, kEye);
    c.arc(rx, ey + breathe, 28, 14, 15, 165, 7, kEye);
    c.fillEllipse(kCx, kMouthY + breathe, 8, 5, kMouth);
    zzz(c, rx + 40, ey - 20, now);
  } else {
    bool mouthDone = false;
    switch (s.face) {
      case Face::Neutral:
        roundEye(c, lx, ey, kEyeW, kEyeH, open);
        roundEye(c, rx, ey, kEyeW, kEyeH, open);
        if (!s.talking) smile(c, kCx + ox * 0.3f, kMouthY - 16, 22, 10, 6);
        break;

      case Face::Happy: {
        float bob = sinf(t * 5) * 3;
        archEye(c, lx, ey + bob, kEyeW + 6, kEyeH * 0.8f);
        archEye(c, rx, ey + bob, kEyeW + 6, kEyeH * 0.8f);
        c.fillEllipse(lx - 10, ey + 44 + bob, 18, 9, kCheek);
        c.fillEllipse(rx + 10, ey + 44 + bob, 18, 9, kCheek);
        if (!s.talking) {   // open grin: lower half ellipse
          c.fillEllipse(kCx, kMouthY - 14 + bob, 34, 24, kMouth);
          c.fillEllipse(kCx, kMouthY - 14 + bob, 29, 19, kMouthIn);
          c.fillRect((int)kCx - 40, (int)(kMouthY - 40 + bob), 80, 26, kBg);
          c.fillRect((int)kCx - 34, (int)(kMouthY - 16 + bob), 68, 4, kMouth);
        }
        break;
      }

      case Face::Sad:
      case Face::Crying: {
        bool cry = s.face == Face::Crying;
        float droop = cry ? 6 : 10;
        sadEye(c, lx, ey + droop, kEyeW, kEyeH * 0.82f, open, -1);
        sadEye(c, rx, ey + droop, kEyeW, kEyeH * 0.82f, open, +1);
        if (cry) {
          for (int i = 0; i < 2; i++) {
            float ex = i ? rx + 18 : lx - 18;
            float p = fmodf(t / 1.3f + i * 0.45f, 1.0f);
            tear(c, ex, ey + 46 + p * 70);
            float p2 = fmodf(p + 0.5f, 1.0f);
            tear(c, ex + (i ? 8 : -8), ey + 46 + p2 * 70);
          }
        }
        if (!s.talking) {
          float wob = cry ? sinf(t * 18) * 2 : 0;
          frown(c, kCx, kMouthY - 6 + wob, 24, 12, 6);
        }
        break;
      }

      case Face::Sleepy: {
        float lid = 0.55f + 0.12f * sinf(t * 1.3f);   // part of the eye covered
        float h = kEyeH * 0.9f;
        roundEye(c, lx, ey + 8, kEyeW, h, open);
        roundEye(c, rx, ey + 8, kEyeW, h, open);
        float top = ey + 8 - h / 2 - 2;
        c.fillRect((int)(lx - kEyeW / 2 - 4), (int)top, (int)kEyeW + 8, (int)(h * lid), kBg);
        c.fillRect((int)(rx - kEyeW / 2 - 4), (int)top, (int)kEyeW + 8, (int)(h * lid), kBg);
        c.line(lx - kEyeW / 2, top + h * lid, lx + kEyeW / 2, top + h * lid, 5, kEye);
        c.line(rx - kEyeW / 2, top + h * lid, rx + kEyeW / 2, top + h * lid, 5, kEye);
        if (!s.talking) {
          float yawn = fmodf(t, 7.0f);
          float o = yawn > 5 && yawn < 6.5f ? sinf((yawn - 5) / 1.5f * kPi) : 0;
          c.fillEllipse(kCx, kMouthY - 6, 9 + o * 6, 4 + o * 12, kMouth);
          if (o > 0.2f) c.fillEllipse(kCx, kMouthY - 6, 5 + o * 5, o * 9, kMouthIn);
        }
        zzz(c, rx + 30, ey - 10, now);
        break;
      }

      case Face::Confused: {
        float tilt = sinf(t * 1.5f) * 4;
        roundEye(c, lx, ey + 4, kEyeW, kEyeH, open);
        roundEye(c, rx, ey - 6, kEyeW * 0.8f, kEyeH * 0.5f, open);
        c.line(rx - 34, ey - 52 + tilt, rx + 30, ey - 38 - tilt, 7, kEye);   // raised brow
        float q = sinf(t * 3) * 5;
        c.text((int)(rx + 52), (int)(ey - 80 + q), "?", 5, kEye);
        if (!s.talking) {
          for (int i = 0; i < 6; i++) {
            float x0 = kCx - 30 + i * 10, x1 = x0 + 10;
            float y0 = kMouthY - 8 + ((i & 1) ? 5 : -5), y1 = kMouthY - 8 + ((i & 1) ? -5 : 5);
            c.line(x0, y0, x1, y1, 5, kMouth);
          }
        }
        break;
      }

      case Face::Cool: {
        float lens = 84, lh = 52, gyy = ey - 6;
        c.fillRoundRect(lx - lens / 2, gyy - lh / 2, lens, lh, 18, kGlass);
        c.fillRoundRect(rx - lens / 2, gyy - lh / 2, lens, lh, 18, kGlass);
        c.line(lx + lens / 2 - 4, gyy - 12, rx - lens / 2 + 4, gyy - 12, 6, kGlass);
        c.line(lx - lens / 2 + 2, gyy - 14, lx - lens / 2 - 24, gyy - 18, 6, kGlass);
        c.line(rx + lens / 2 - 2, gyy - 14, rx + lens / 2 + 24, gyy - 18, 6, kGlass);
        // Shine sweeping across both lenses every 3 s.
        float p = fmodf(t / 3.0f, 1.0f) * 1.6f - 0.3f;
        for (int i = 0; i < 2; i++) {
          float cx = i ? rx : lx, sx = cx - lens / 2 + p * lens;
          if (sx > cx - lens / 2 + 14 && sx < cx + lens / 2 - 14)
            c.line(sx - 8, gyy + lh / 2 - 12, sx + 8, gyy - lh / 2 + 12, 5, kGlassHi);
        }
        if (!s.talking) {   // smirk
          c.line(kCx - 26, kMouthY - 10, kCx + 12, kMouthY - 10, 6, kMouth);
          c.arc(kCx + 12, kMouthY - 20, 14, 10, 0, 90, 6, kMouth);
        }
        break;
      }

      case Face::Tasty: {
        float bob = sinf(t * 4) * 2;
        archEye(c, lx, ey + bob, kEyeW + 6, kEyeH * 0.8f);
        archEye(c, rx, ey + bob, kEyeW + 6, kEyeH * 0.8f);
        c.fillEllipse(lx - 10, ey + 44 + bob, 18, 9, kCheek);
        c.fillEllipse(rx + 10, ey + 44 + bob, 18, 9, kCheek);
        if (!s.talking) {
          float wig = sinf(t * 7) * 6;
          c.fillEllipse(kCx + 10 + wig, kMouthY - 2, 12, 13, kTongue);
          c.line(kCx + 10 + wig, kMouthY - 8, kCx + 10 + wig, kMouthY + 4, 2, kMouthIn);
          smile(c, kCx, kMouthY - 26, 32, 12, 6);
        }
        mouthDone = true;
        break;
      }
      case Face::Curious: {
        // Listening: big round eyes, looking a little up, small "o" mouth.
        float pulse = 1 + sinf(t * 2.5f) * 0.03f;
        roundEye(c, lx, ey - 4, kEyeW * 1.08f * pulse, kEyeH * 1.08f * pulse, open);
        roundEye(c, rx, ey - 4, kEyeW * 1.08f * pulse, kEyeH * 1.08f * pulse, open);
        if (!s.talking) {
          c.fillEllipse(kCx + ox * 0.3f, kMouthY - 8, 11, 10, kMouth);
          c.fillEllipse(kCx + ox * 0.3f, kMouthY - 8, 6, 5, kMouthIn);
        }
        break;
      }
      default: break;
    }
    (void)mouthDone;
    if (s.talking) talkingMouth(c, kCx + ox * 0.3f, kMouthY - 8, now);
  }

  if (s.caption && s.caption[0]) caption(c, s.caption);
  if (s.linkLost && (now / 500) % 2 == 0) c.fillCircle(306, 14, 6, kRed);
}
