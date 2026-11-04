// OLED build: the expressions are drawn by code for the 128x64 monochrome screen (the 320x240 color
// images of the LCD build turn to mush when shrunk). Each expression is a short loop of kFrames frames
// that loop() plays every kFrameMs while the expression is held. The first eight names match the folders
// in assets/expressions. "curious" (shown while EVE listens) is also offered to set_expression;
// "talking" (shown while her reply plays, mouth driven by setMouth) is internal, not in that list.
#if defined(EVE_DISPLAY_OLED)

#include <math.h>
#include <string.h>

#include "expressions.h"

namespace {

constexpr int kW = 128;
constexpr int kH = 64;
constexpr int kEyeW = 36;  // same size and place as the idle eyes (eyes.cpp)
constexpr int kEyeH = 44;
constexpr int kEyeR = 10;
constexpr int kCx[2] = {34, 94};
constexpr int kCy = 32;
constexpr uint16_t W = OLED_WHITE;
constexpr uint16_t B = OLED_BLACK;
constexpr float kTau = 6.2831853f;

const char* const kNames[] = {"confused", "cool",  "crying",  "happy",  "neutral",
                              "sad",      "sleepy", "tasty", "curious", "talking"};
constexpr int kCount = sizeof(kNames) / sizeof(kNames[0]);
constexpr int kCurious = 8;
constexpr int kTalking = 9;     // last: left out of count(), so set_expression cannot pick it
constexpr int kPublic = kTalking;
float mouthLevel = 0;  // 0..1, set by setMouth()

int wave(float phase, float amplitude) { return lroundf(sinf(phase * kTau) * amplitude); }

void eye(Screen& g, int cx, int cy, int w, int h, int r) {
  if (h < 2) h = 2;
  g.fillRoundRect(cx - w / 2, cy - h / 2, w, h, min(r, h / 2), W);
}

// Paints black above the line (x0,y0)-(x1,y1): an eyelid.
void lidAbove(Screen& g, int x0, int y0, int x1, int y1) {
  g.fillTriangle(x0, y0, x1, y1, x1, -1, B);
  g.fillTriangle(x0, y0, x0, -1, x1, -1, B);
}

// A small black sparkle in the eye: makes a plain shape look glossy and alive.
void shine(Screen& g, int x, int y, int r) {
  g.fillCircle(x, y, r, B);
}

void thickLine(Screen& g, int x0, int y0, int x1, int y1, int t) {
  for (int i = -t / 2; i <= t / 2; i++) {
    g.drawLine(x0, y0 + i, x1, y1 + i, W);
    g.drawLine(x0 + i, y0, x1 + i, y1, W);
  }
}

// "^" shaped smiling eye: a thick crescent, open at the bottom.
void smileEye(Screen& g, int cx, int cy) {
  g.fillCircle(cx, cy + 6, 18, W);
  g.fillCircle(cx, cy + 16, 19, B);
}

void blush(Screen& g, int cx, int y) {
  for (int i = 0; i < 3; i++) g.drawLine(cx - 6 + i * 5, y + 3, cx - 3 + i * 5, y - 1, W);
}

void tear(Screen& g, int x, int y, int r) {
  g.fillCircle(x, y, r, W);
  g.fillTriangle(x - r, y, x + r, y, x, y - r * 2 - 1, W);
}

void sparkle(Screen& g, int x, int y, int s) {
  g.drawLine(x - s, y, x + s, y, W);
  g.drawLine(x, y - s, x, y + s, W);
  if (s > 2) {
    g.drawPixel(x - 1, y - 1, W);
    g.drawPixel(x + 1, y - 1, W);
    g.drawPixel(x - 1, y + 1, W);
    g.drawPixel(x + 1, y + 1, W);
  }
}

// --- the expressions; p = loop phase 0..1, f = frame number ---

void drawNeutral(Screen& g, float p, int f) {
  const int ox = wave(p, 6);
  int h = kEyeH;
  if (f == 11 || f == 13) h = 14;  // a blink in the middle of the loop
  if (f == 12) h = 3;
  for (int i = 0; i < 2; i++) {
    eye(g, kCx[i] + ox, kCy, kEyeW, h, kEyeR);
    if (h > 20) shine(g, kCx[i] + ox + 8, kCy - 10, 4);
  }
}

void drawHappy(Screen& g, float p, int) {
  const int dy = -abs(wave(p * 2, 3));  // two little hops per loop
  for (int i = 0; i < 2; i++) {
    smileEye(g, kCx[i], kCy - 2 + dy);
    blush(g, kCx[i] + (i == 0 ? -8 : 8), 54);
  }
}

void sadEyes(Screen& g, float p) {
  const int dy = 4 + wave(p, 1);
  for (int i = 0; i < 2; i++) {
    const int cx = kCx[i];
    const int top = kCy + dy - 20;
    eye(g, cx, kCy + dy, kEyeW, 40, kEyeR);
    // Lid slopes down toward the outside: the inner corner stays high, like a puppy.
    const int inner = i == 0 ? cx + kEyeW / 2 + 1 : cx - kEyeW / 2 - 1;
    const int outer = i == 0 ? cx - kEyeW / 2 - 1 : cx + kEyeW / 2 + 1;
    lidAbove(g, outer, top + 17, inner, top + 3);
    shine(g, cx + (i == 0 ? 6 : -6), kCy + dy + 4, 4);
  }
}

void drawSad(Screen& g, float p, int) { sadEyes(g, p); }

void drawCrying(Screen& g, float p, int f) {
  // Squeezed shut "> <" with tears running down.
  const int shake = (f & 1) ? 1 : 0;
  thickLine(g, kCx[0] - 12 + shake, kCy - 12, kCx[0] + 10 + shake, kCy - 2, 4);
  thickLine(g, kCx[0] + 10 + shake, kCy - 2, kCx[0] - 12 + shake, kCy + 8, 4);
  thickLine(g, kCx[1] + 12 - shake, kCy - 12, kCx[1] - 10 - shake, kCy - 2, 4);
  thickLine(g, kCx[1] - 10 - shake, kCy - 2, kCx[1] + 12 - shake, kCy + 8, 4);
  for (int i = 0; i < 2; i++) {
    const int x = kCx[i] + (i == 0 ? -4 : 4);
    for (int k = 0; k < 2; k++) {
      const float q = fmodf(p + k * 0.5f, 1.0f);
      tear(g, x + (k ? 6 : -6) * (i == 0 ? 1 : -1), kCy + 18 + lroundf(q * 22), 4);
    }
  }
}

void drawSleepy(Screen& g, float p, int) {
  // Heavy lids that breathe slowly, and Zs floating up.
  const int h = 9 + wave(p, 3);
  for (int i = 0; i < 2; i++) {
    const int cx = kCx[i];
    g.fillRoundRect(cx - kEyeW / 2, kCy + 6, kEyeW, h, 4, W);
    g.drawFastHLine(cx - kEyeW / 2 - 2, kCy + 5, kEyeW + 4, W);
  }
  g.setTextColor(W);
  g.setTextWrap(false);
  for (int k = 0; k < 3; k++) {
    const float q = fmodf(p + k / 3.0f, 1.0f);
    const int size = q < 0.4f ? 1 : 2;
    g.setTextSize(size);
    g.setCursor(96 + lroundf(q * 22), 26 - lroundf(q * 26));
    g.print('z');
  }
}

void drawConfused(Screen& g, float p, int) {
  const int ox = wave(p, 5);
  eye(g, kCx[0] + ox, kCy + 2, kEyeW, 40, kEyeR);
  shine(g, kCx[0] + ox + 8, kCy - 8, 4);
  // Right eye smaller and squinting, lid tilted.
  eye(g, kCx[1] + ox, kCy + 6, 30, 24, 8);
  lidAbove(g, kCx[1] + ox - 16, kCy + 4, kCx[1] + ox + 16, kCy - 4);
  shine(g, kCx[1] + ox + 6, kCy + 6, 3);
  // Question mark bobbing above the right eye.
  g.setTextColor(W);
  g.setTextSize(2);
  g.setCursor(112, 2 + wave(p * 2, 2));
  g.print('?');
}

void drawCool(Screen& g, float p, int) {
  // Sunglasses with a shine sweeping across, and a little smirk.
  const int dy = wave(p, 1);
  g.fillRect(8, 16 + dy, 112, 4, W);  // frame bar
  for (int i = 0; i < 2; i++) {
    const int x = kCx[i] - 23;
    g.fillRoundRect(x, 16 + dy, 46, 24, 9, W);
    g.fillRect(x, 16 + dy, 46, 10, W);
  }
  const int sweep = lroundf(p * 170) - 30;  // the glint crosses the lenses once per loop
  for (int t = 0; t < 3; t++) g.drawLine(sweep + t, 40 + dy, sweep + 14 + t, 16 + dy, B);
  g.drawLine(sweep + 6, 40 + dy, sweep + 20, 16 + dy, B);
  g.fillRect(56, 16 + dy, 16, 4, W);  // bridge stays solid
  // Smirk: a short tilted smile under the right lens.
  thickLine(g, 54, 54, 70, 52, 2);
  thickLine(g, 70, 52, 76, 47, 2);
}

void drawTasty(Screen& g, float p, int f) {
  // Happy closed eyes, a smile and a tongue licking the lips, sparkles around.
  for (int i = 0; i < 2; i++) smileEye(g, kCx[i], kCy - 8);
  // Mouth: small smile crescent.
  g.fillCircle(64, 42, 11, W);
  g.fillCircle(64, 38, 12, B);
  // Tongue pokes out at the corner of the smile and wiggles.
  const int tx = 70 + wave(p, 3);
  g.fillRoundRect(tx - 5, 48, 11, 12, 5, W);
  g.drawFastVLine(tx, 51, 5, B);
  if ((f / 4) & 1) {
    sparkle(g, 8, 8, 3);
    sparkle(g, 120, 50, 2);
  } else {
    sparkle(g, 120, 10, 3);
    sparkle(g, 8, 48, 2);
  }
}

void drawCurious(Screen& g, float p, int f) {
  // Listening: wide eyes, the right one a little bigger and higher like a raised brow, glancing slowly,
  // and three dots under them that light up in turn.
  const int ox = wave(p, 5);
  const int oy = -abs(wave(p, 2));
  const bool blink = f == 9;
  eye(g, kCx[0] + ox, 28 + oy + 2, 34, blink ? 4 : 38, kEyeR);
  eye(g, kCx[1] + ox, 28 + oy - 2, 40, blink ? 4 : 44, kEyeR + 2);
  if (!blink) {
    shine(g, kCx[0] + ox + 7, 28 + oy - 7, 4);
    shine(g, kCx[1] + ox + 8, 28 + oy - 11, 5);
  }
  for (int k = 0; k < 3; k++) {
    const int x = 56 + k * 8;
    if (k == (f / 4) % 4) {
      g.fillCircle(x, 59, 2, W);
    } else {
      g.drawPixel(x, 59, W);
    }
  }
}

void drawTalking(Screen& g, float p, int f) {
  // Speaking: calm, confident eyes (flat lids a little lowered, a slow glance) and a mouth that opens
  // with the loudness of the reply audio.
  const int ox = wave(p, 4);
  const bool blink = f == 13;
  for (int i = 0; i < 2; i++) {
    const int cx = kCx[i] + ox;
    eye(g, cx, 22, 34, blink ? 4 : 30, kEyeR);
    if (!blink) {
      g.fillRect(cx - 18, 6, 36, 6, B);  // lowered lids: a level, sure look
      shine(g, cx + 7, 18, 3);
    }
  }
  const int open = lroundf(mouthLevel * 12);
  if (open < 2) {
    // Closed between words: a small smile.
    g.fillCircle(64, 45, 10, W);
    g.fillCircle(64, 41, 11, B);
  } else {
    const int h = 3 + open;
    g.fillRoundRect(52, 54 - h / 2, 24, h, min(6, h / 2), W);
  }
}

}  // namespace

int Expressions::begin() { return kPublic; }

int Expressions::count() const { return kPublic; }

int Expressions::curious() const { return kCurious; }

int Expressions::talking() const { return kTalking; }

void Expressions::setMouth(float level) { mouthLevel = constrain(level, 0.0f, 1.0f); }

int Expressions::find(const char* name) const {
  for (int i = 0; i < kPublic; i++) {
    if (strcmp(kNames[i], name) == 0) return i;
  }
  return -1;
}

const char* Expressions::name(int expression) const {
  return expression >= 0 && expression < kCount ? kNames[expression] : "";
}

int Expressions::frameCount(int expression) const {
  return expression >= 0 && expression < kCount ? kFrames : 0;
}

bool Expressions::drawFrame(Screen& g, int expression, int frame) {
  if (frame < 0 || frame >= frameCount(expression)) return false;
  const float p = static_cast<float>(frame) / kFrames;
  g.clearDisplay();
  switch (expression) {
    case 0: drawConfused(g, p, frame); break;
    case 1: drawCool(g, p, frame); break;
    case 2: drawCrying(g, p, frame); break;
    case 3: drawHappy(g, p, frame); break;
    case 4: drawNeutral(g, p, frame); break;
    case 5: drawSad(g, p, frame); break;
    case 6: drawSleepy(g, p, frame); break;
    case 7: drawTasty(g, p, frame); break;
    case kCurious: drawCurious(g, p, frame); break;
    case kTalking: drawTalking(g, p, frame); break;
  }
  g.display();
  return true;
}

#endif  // EVE_DISPLAY_OLED
