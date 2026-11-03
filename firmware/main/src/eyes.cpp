#include "eyes.h"

#include <SPI.h>
#include <Wire.h>

#include "pins.h"

namespace {
#if defined(EVE_DISPLAY_OLED)
// 1.3" SH1106 OLED, 128x64, both eyes on one screen, on software I2C.
constexpr uint8_t kOledAddr = 0x3C;
constexpr int kScreenW = 128;
constexpr int kScreenH = 64;
constexpr int kEyeW = 36;
constexpr int kEyeH = 44;
constexpr int kEyeRadius = 10;
constexpr int kLookRangeX = 10;  // max pixel shift
constexpr int kLookRangeY = 6;
constexpr int kEyeGap = 60;      // distance between the eye centers
constexpr int kMinHeight = 3;
#else
// 2" ST7789V LCD, landscape 320x240.
constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kEyeW = 90;
constexpr int kEyeH = 110;
constexpr int kEyeRadius = 24;
constexpr int kLookRangeX = 16;  // max pixel shift
constexpr int kLookRangeY = 12;
constexpr int kEyeGap = 150;
constexpr int kMinHeight = 6;
// Each eye is drawn in a canvas just big enough for the eye plus its look range.
constexpr int kCanvasW = kEyeW + 2 * kLookRangeX + 2;
constexpr int kCanvasH = kEyeH + 2 * kLookRangeY + 2;
constexpr uint16_t kBg = 0x0000;
constexpr uint16_t kEyeColor = 0x07FF;  // cyan
constexpr uint32_t kSpiHz = 40000000;
#endif
constexpr int kEyeCenterY = kScreenH / 2;
constexpr int kEyeCenterX[2] = {kScreenW / 2 - kEyeGap / 2, kScreenW / 2 + kEyeGap / 2};
constexpr uint32_t kCloseMs = 70;
constexpr uint32_t kOpenMs = 110;
}  // namespace

#if defined(EVE_DISPLAY_OLED)

Eyes::Eyes() : screen_(PIN_OLED_SDA, PIN_OLED_SCL, kOledAddr, &Wire) {}

bool Eyes::begin() {
  // The OLED may sit on the sensor bus (SDA 10, SCL 26) or on its own software I2C pins; begin() looks on
  // the hardware bus first. 400 kHz suits every device on the bus; sensors::begin() later finds it started.
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  found_ = screen_.begin();
  return found_;
}

void Eyes::drawEye(int eyeIndex, int offsetX, int offsetY, int height) {
  const int cx = kEyeCenterX[eyeIndex] + offsetX;
  const int cy = kEyeCenterY + offsetY;
  const int r = min(kEyeRadius, height / 2);
  screen_.fillRoundRect(cx - kEyeW / 2, cy - height / 2, kEyeW, height, r, OLED_WHITE);
}

#else  // ST7789 LCD

Eyes::Eyes() : screen_(&SPI, PIN_TFT_CS, PIN_TFT_DC, -1) {}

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
  screen_.init(240, 320, SPI_MODE0);
  screen_.setSPISpeed(kSpiHz);
  screen_.setRotation(1);  // landscape; use 3 if the image is upside down
  screen_.fillScreen(kBg);
  canvas_ = new GFXcanvas16(kCanvasW, kCanvasH);
  found_ = canvas_ != nullptr && canvas_->getBuffer() != nullptr;  // SPI has no way to detect the panel
  return found_;
}

void Eyes::drawEye(int eyeIndex, int offsetX, int offsetY, int height) {
  canvas_->fillScreen(kBg);
  const int cx = kCanvasW / 2 + offsetX;
  const int cy = kCanvasH / 2 + offsetY;
  const int r = min(kEyeRadius, height / 2);
  canvas_->fillRoundRect(cx - kEyeW / 2, cy - height / 2, kEyeW, height, r, kEyeColor);
  screen_.drawRGBBitmap(kEyeCenterX[eyeIndex] - kCanvasW / 2, kEyeCenterY - kCanvasH / 2,
                        canvas_->getBuffer(), kCanvasW, kCanvasH);
}

#endif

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

void Eyes::update(uint32_t nowMs) {
  if (!found_) return;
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
#if defined(EVE_DISPLAY_OLED)
  screen_.clearDisplay();  // frame buffer in RAM; one display() call sends both eyes (~30 ms)
  drawEye(0, ox, oy, height);
  drawEye(1, ox, oy, height);
  screen_.display();
#else
  drawEye(0, ox, oy, height);
  drawEye(1, ox, oy, height);
#endif
  lastFrameMs_ = (micros() - t0) / 1000.0f;
  drawnOffsetX_ = ox;
  drawnOffsetY_ = oy;
  drawnHeight_ = height;
}
