// Eye renderer. Two displays are supported, chosen at build time:
//   EVE_DISPLAY_OLED: one 1.3" SH1106 OLED, 128x64 monochrome, on its own software I2C (the old LCD
//                     DIN and CLK wires, see pins.h), address 0x3C. Both eyes are drawn on the one screen.
//   otherwise:        2" ST7789V LCD (240x320, mounted landscape => 320x240) on SPI.
// Phase 1 scope: neutral eyes, blink, look-at. Emotions come later (see PLAN.md).
#pragma once

#include <Adafruit_GFX.h>

#if defined(EVE_DISPLAY_OLED)
#include "oled.h"
using Screen = SoftOled;
#else
#include <Adafruit_ST7789.h>
using Screen = Adafruit_ST7789;
#endif

class Eyes {
 public:
  Eyes();
  bool begin();                      // returns false if the display or its frame buffer is missing
  void setLookAt(float x, float y);  // -1..1 each; (0,0) is straight ahead
  void blink();                      // start a blink now
  void update(uint32_t nowMs);       // call every loop; redraws only when something changed
  float lastFrameMs() const { return lastFrameMs_; }
  Screen& screen() { return screen_; }
#if !defined(EVE_DISPLAY_OLED)
  Adafruit_ST7789& tft() { return screen_; }
#endif
  bool found() const { return found_; }
  void invalidate() { drawnHeight_ = -1; }  // force a redraw (e.g. after drawing an image)

 private:
  void drawEye(int eyeIndex, int offsetX, int offsetY, int height);

  Screen screen_;
#if !defined(EVE_DISPLAY_OLED)
  GFXcanvas16* canvas_ = nullptr;
#endif
  bool found_ = false;

  float lookX_ = 0, lookY_ = 0;      // smoothed
  float targetX_ = 0, targetY_ = 0;
  uint32_t lastUpdateMs_ = 0;
  uint32_t blinkStartMs_ = 0;
  bool blinking_ = false;
  int drawnOffsetX_ = 9999, drawnOffsetY_ = 9999, drawnHeight_ = -1;
  float lastFrameMs_ = 0;
};
