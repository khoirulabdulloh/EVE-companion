// Code-drawn animated faces for the 320x240 (landscape) LCD.
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "protocol.h"

struct FaceState {
  proto::Face face = proto::Face::Neutral;
  uint32_t faceSinceMs = 0;   // when the face last changed (for the change blink)
  bool talking = false;
  bool asleep = false;
  bool linkLost = false;
  float lookX = 0, lookY = 0; // -1..1
  bool lookActive = false;    // false = idle eye wander
  const char *caption = "";   // empty = none
};

// Palette indices used by the drawing code.
enum Pal : uint8_t {
  kBg, kEye, kEyeHi, kMouth, kCheek, kTear, kTongue, kGlass, kGlassHi,
  kRed, kText, kCaptionBg, kZ, kMouthIn, kPalCount
};

// Draws one frame at time nowMs and fills the 16-entry RGB565 palette.
void drawFace(Canvas8 &c, const FaceState &s, uint32_t nowMs, uint16_t palette[16]);
