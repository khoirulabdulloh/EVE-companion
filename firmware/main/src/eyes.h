// Eye renderer for the 2" ST7789V display (240x320, mounted landscape => 320x240).
// Phase 1 scope: neutral eyes, blink, look-at. Emotions come later (see PLAN.md).
#pragma once

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

class Eyes {
 public:
  Eyes();
  bool begin();                      // returns false if the frame buffer cannot be allocated
  void setLookAt(float x, float y);  // -1..1 each; (0,0) is straight ahead
  void blink();                      // start a blink now
  void update(uint32_t nowMs);       // call every loop; redraws only when something changed
  float lastFrameMs() const { return lastFrameMs_; }
  Adafruit_ST7789& tft() { return tft_; }
  void invalidate() { drawnHeight_ = -1; }  // force a redraw (e.g. after drawing an image)

 private:
  void drawEye(int eyeIndex, int offsetX, int offsetY, int height);

  Adafruit_ST7789 tft_;
  GFXcanvas16* canvas_ = nullptr;

  float lookX_ = 0, lookY_ = 0;      // smoothed
  float targetX_ = 0, targetY_ = 0;
  uint32_t lastUpdateMs_ = 0;
  uint32_t blinkStartMs_ = 0;
  bool blinking_ = false;
  int drawnOffsetX_ = 9999, drawnOffsetY_ = 9999, drawnHeight_ = -1;
  float lastFrameMs_ = 0;
};
