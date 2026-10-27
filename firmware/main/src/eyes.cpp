#include "eyes.h"

#include <SPI.h>

#include "pins.h"

namespace {
constexpr int kScreenW = 320;  // after rotation
constexpr int kScreenH = 240;
constexpr int kEyeW = 90;
constexpr int kEyeH = 110;
constexpr int kEyeRadius = 24;
constexpr int kLookRangeX = 16;  // max pixel shift
constexpr int kLookRangeY = 12;
constexpr int kEyeCenterY = kScreenH / 2;
constexpr int kEyeCenterX[2] = {kScreenW / 2 - 75, kScreenW / 2 + 75};
// Each eye is drawn in a canvas just big enough for the eye plus its look range.
constexpr int kCanvasW = kEyeW + 2 * kLookRangeX + 2;
constexpr int kCanvasH = kEyeH + 2 * kLookRangeY + 2;
constexpr uint16_t kBg = 0x0000;
constexpr uint16_t kEyeColor = 0x07FF;  // cyan
constexpr uint32_t kCloseMs = 70;
constexpr uint32_t kOpenMs = 110;
constexpr int kMinHeight = 6;
constexpr uint32_t kSpiHz = 40000000;
}  // namespace

Eyes::Eyes() : tft_(&SPI, PIN_TFT_CS, PIN_TFT_DC, -1) {}

bool Eyes::begin() {
  if (PIN_TFT_BL >= 0) {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);
  }
  // Hardware reset, then hold RST high. A released line on the weak internal pull-up picks up
  // crosstalk from the SPI wires and resets the panel (seen on the C5 breadboard, 2026-10-27).
  if (PIN_TFT_RST >= 0) {
    pinMode(PIN_TFT_RST, OUTPUT);
    digitalWrite(PIN_TFT_RST, LOW);
    delay(20);
    digitalWrite(PIN_TFT_RST, HIGH);
    delay(150);
  }
  SPI.begin(PIN_TFT_SCLK, -1, PIN_TFT_MOSI, PIN_TFT_CS);
  tft_.init(240, 320, SPI_MODE0);
  tft_.setSPISpeed(kSpiHz);
  tft_.setRotation(1);  // landscape; use 3 if the image is upside down
  tft_.fillScreen(kBg);
  canvas_ = new GFXcanvas16(kCanvasW, kCanvasH);
  return canvas_ != nullptr && canvas_->getBuffer() != nullptr;
}

void Eyes::setLookAt(float x, float y) {
  targetX_ = constrain(x, -1.0f, 1.0f);
  targetY_ = constrain(y, -1.0f, 1.0f);
}

void Eyes::blink() {
  if (!blinking_) {
    blinking_ = true;
    blinkStartMs_ = millis();
  }
}

void Eyes::drawEye(int eyeIndex, int offsetX, int offsetY, int height) {
  canvas_->fillScreen(kBg);
  const int cx = kCanvasW / 2 + offsetX;
  const int cy = kCanvasH / 2 + offsetY;
  const int r = min(kEyeRadius, height / 2);
  canvas_->fillRoundRect(cx - kEyeW / 2, cy - height / 2, kEyeW, height, r, kEyeColor);
  tft_.drawRGBBitmap(kEyeCenterX[eyeIndex] - kCanvasW / 2, kEyeCenterY - kCanvasH / 2,
                     canvas_->getBuffer(), kCanvasW, kCanvasH);
}

void Eyes::update(uint32_t nowMs) {
  if (canvas_ == nullptr) return;
  const float dt = lastUpdateMs_ == 0 ? 0 : static_cast<float>(nowMs - lastUpdateMs_);
  lastUpdateMs_ = nowMs;

  // Exponential smoothing toward the target (time constant ~60 ms).
  const float alpha = 1.0f - expf(-dt / 60.0f);
  lookX_ += (targetX_ - lookX_) * alpha;
  lookY_ += (targetY_ - lookY_) * alpha;

  int height = kEyeH;
  if (blinking_) {
    const uint32_t t = nowMs - blinkStartMs_;
    if (t < kCloseMs) {
      height = kEyeH - (kEyeH - kMinHeight) * t / kCloseMs;
    } else if (t < kCloseMs + kOpenMs) {
      height = kMinHeight + (kEyeH - kMinHeight) * (t - kCloseMs) / kOpenMs;
    } else {
      blinking_ = false;
    }
  }

  const int ox = lroundf(lookX_ * kLookRangeX);
  const int oy = lroundf(lookY_ * kLookRangeY);
  if (ox == drawnOffsetX_ && oy == drawnOffsetY_ && height == drawnHeight_) return;

  const uint32_t t0 = micros();
  drawEye(0, ox, oy, height);
  drawEye(1, ox, oy, height);
  lastFrameMs_ = (micros() - t0) / 1000.0f;
  drawnOffsetX_ = ox;
  drawnOffsetY_ = oy;
  drawnHeight_ = height;
}
