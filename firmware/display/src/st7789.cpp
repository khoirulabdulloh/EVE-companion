#include "st7789.h"
#include <Arduino.h>
#include <SPI.h>
#include "pins.h"

// MADCTL: MY=0x80 MX=0x40 MV=0x20 BGR=0x08. All four modes are landscape
// (MV set): 0 normal, 1 turned 180 deg, 2 and 3 mirrored, for a panel that is
// mounted another way round.
static const uint8_t kMadctl[4] = {0x60, 0xA0, 0x20, 0xE0};

void St7789::begin_() {
  SPI.beginTransaction(SPISettings(hz_, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_LCD_CS, LOW);
}
void St7789::end_() {
  digitalWrite(PIN_LCD_CS, HIGH);
  SPI.endTransaction();
}
void St7789::cmd(uint8_t c) {
  digitalWrite(PIN_LCD_DC, LOW);
  SPI.write(c);
  digitalWrite(PIN_LCD_DC, HIGH);
}
void St7789::data(const uint8_t *d, size_t n) {
  if (n) SPI.writeBytes(d, n);
}
void St7789::cmdData(uint8_t c, const uint8_t *d, size_t n) {
  begin_();
  cmd(c);
  data(d, n);
  end_();
}

void St7789::begin(uint32_t spiHz, uint8_t rotation, bool bgr, bool invert) {
  hz_ = spiHz;
  madctlColor_ = bgr ? 0x08 : 0x00;
  pinMode(PIN_LCD_CS, OUTPUT);
  pinMode(PIN_LCD_DC, OUTPUT);
  pinMode(PIN_LCD_RST, OUTPUT);
  digitalWrite(PIN_LCD_CS, HIGH);
  digitalWrite(PIN_LCD_DC, HIGH);
  SPI.begin(PIN_LCD_SCLK, -1, PIN_LCD_MOSI, -1);

  digitalWrite(PIN_LCD_RST, HIGH);
  delay(10);
  digitalWrite(PIN_LCD_RST, LOW);
  delay(20);
  digitalWrite(PIN_LCD_RST, HIGH);
  delay(150);

  cmdData(0x01, nullptr, 0);   // SWRESET
  delay(150);
  cmdData(0x11, nullptr, 0);   // SLPOUT
  delay(120);
  const uint8_t colmod = 0x55; // 16 bit/pixel
  cmdData(0x3A, &colmod, 1);
  // Porch, gate and power settings from the Waveshare 2inch demo.
  const uint8_t porch[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
  cmdData(0xB2, porch, sizeof porch);
  const uint8_t gate = 0x35;  cmdData(0xB7, &gate, 1);
  const uint8_t vcom = 0x1F;  cmdData(0xBB, &vcom, 1);
  const uint8_t lcm = 0x2C;   cmdData(0xC0, &lcm, 1);
  const uint8_t vdv_en = 0x01; cmdData(0xC2, &vdv_en, 1);
  const uint8_t vrh = 0x12;   cmdData(0xC3, &vrh, 1);
  const uint8_t vdv = 0x20;   cmdData(0xC4, &vdv, 1);
  const uint8_t frc = 0x0F;   cmdData(0xC6, &frc, 1);   // 60 Hz
  const uint8_t pwr[] = {0xA4, 0xA1}; cmdData(0xD0, pwr, 2);
  cmdData(invert ? 0x21 : 0x20, nullptr, 0);   // INVON (this panel needs it) / INVOFF
  setRotation(rotation);
  cmdData(0x13, nullptr, 0);   // NORON
  fill(0);
  cmdData(0x29, nullptr, 0);   // DISPON
  delay(20);
}

void St7789::setRotation(uint8_t r) {
  r &= 3;
  uint8_t m = kMadctl[r] | madctlColor_;
  cmdData(0x36, &m, 1);
  w_ = 320;
  h_ = 240;
}

void St7789::window(int x0, int y0, int x1, int y1) {
  uint8_t ca[] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ra[] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
  cmd(0x2A); data(ca, 4);
  cmd(0x2B); data(ra, 4);
  cmd(0x2C);
}

void St7789::fill(uint16_t color) {
  for (int i = 0; i < w_ * 2; i++) { line_[2 * i] = color >> 8; line_[2 * i + 1] = color; }
  begin_();
  window(0, 0, w_ - 1, h_ - 1);
  for (int y = 0; y < h_; y += 2) data(line_, w_ * 4);
  end_();
}

void St7789::colorBars() {
  static const uint16_t bars[8] = {0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000};
  for (int x = 0; x < w_; x++) {
    uint16_t c = bars[x * 8 / w_];
    line_[2 * x] = c >> 8; line_[2 * x + 1] = c;
  }
  begin_();
  window(0, 0, w_ - 1, h_ - 1);
  for (int y = 0; y < h_; y++) data(line_, w_ * 2);
  end_();
}

void St7789::push(const Canvas8 &c, const uint16_t palette[16]) {
  if (c.width() != w_ || c.height() != h_) return;
  uint8_t pal[16][2];
  for (int i = 0; i < 16; i++) { pal[i][0] = palette[i] >> 8; pal[i][1] = palette[i]; }
  begin_();
  window(0, 0, w_ - 1, h_ - 1);
  for (int y = 0; y < h_; y += 2) {
    uint8_t *o = line_;
    for (int k = 0; k < 2; k++) {
      const uint8_t *row = c.row(y + k);
      for (int x = 0; x < w_; x++) {
        const uint8_t *p = pal[row[x] & 15];
        *o++ = p[0];
        *o++ = p[1];
      }
    }
    data(line_, w_ * 4);
  }
  end_();
}
