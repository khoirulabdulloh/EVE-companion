#include "oled.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_rom_sys.h>
#include <string.h>

namespace {
constexpr int kW = 128;
constexpr int kH = 64;
// About 3 us per half bit = roughly 150 kHz: slow enough for the module's weak pull-ups on the long
// old LCD wires, still about 70 ms per frame.
constexpr uint32_t kHalfBitUs = 3;
}  // namespace

SoftOled::SoftOled(int sdaPin, int sclPin, uint8_t addr, TwoWire* wire)
    : Adafruit_GFX(kW, kH), wire_(wire), sda_(sdaPin), scl_(sclPin), addr_(addr) {}

// Open drain: low = drive low, high = let go (the module's pull-ups pull the line to its 3.3 V).
void SoftOled::sda(bool high) { gpio_set_level(static_cast<gpio_num_t>(sda_), high); }
void SoftOled::scl(bool high) { gpio_set_level(static_cast<gpio_num_t>(scl_), high); }

void SoftOled::start() {
  sda(true);
  scl(true);
  esp_rom_delay_us(kHalfBitUs);
  sda(false);
  esp_rom_delay_us(kHalfBitUs);
  scl(false);
}

void SoftOled::stop() {
  sda(false);
  esp_rom_delay_us(kHalfBitUs);
  scl(true);
  esp_rom_delay_us(kHalfBitUs);
  sda(true);
  esp_rom_delay_us(kHalfBitUs);
}

bool SoftOled::writeByte(uint8_t b) {
  for (int i = 0; i < 8; i++) {
    sda(b & 0x80);
    b <<= 1;
    esp_rom_delay_us(kHalfBitUs);
    scl(true);
    esp_rom_delay_us(kHalfBitUs);
    scl(false);
  }
  sda(true);  // release for the ACK bit
  esp_rom_delay_us(kHalfBitUs);
  scl(true);
  esp_rom_delay_us(kHalfBitUs);
  const bool ack = gpio_get_level(static_cast<gpio_num_t>(sda_)) == 0;
  scl(false);
  return ack;
}

bool SoftOled::commands(const uint8_t* cmds, int len) {
  if (useWire_) {
    wire_->beginTransmission(addr_);
    wire_->write(0x00);  // control byte: command stream
    wire_->write(cmds, len);
    return wire_->endTransmission() == 0;
  }
  start();
  bool ok = writeByte(addr_ << 1);
  ok = ok && writeByte(0x00);  // control byte: command stream
  for (int i = 0; ok && i < len; i++) ok = writeByte(cmds[i]);
  stop();
  return ok;
}

void SoftOled::usePins(int sdaPin, int sclPin) {
  sda_ = sdaPin;
  scl_ = sclPin;
  for (const int pin : {sda_, scl_}) {
    const gpio_num_t g = static_cast<gpio_num_t>(pin);
    gpio_reset_pin(g);
    gpio_set_direction(g, GPIO_MODE_INPUT_OUTPUT_OD);
    gpio_set_pull_mode(g, GPIO_PULLUP_ONLY);  // weak help; the module has its own pull-ups
    gpio_set_level(g, 1);
  }
  esp_rom_delay_us(100);
}

bool SoftOled::probe(uint8_t addr) {
  if (useWire_) {
    wire_->beginTransmission(addr);
    return wire_->endTransmission() == 0;
  }
  // A line held low makes every address look like it answered, so a stuck bus never counts.
  if (gpio_get_level(static_cast<gpio_num_t>(sda_)) == 0 || gpio_get_level(static_cast<gpio_num_t>(scl_)) == 0) {
    return false;
  }
  start();
  const bool ack = writeByte(addr << 1);
  stop();
  return ack;
}

int SoftOled::scan(int sdaPin, int sclPin, bool& sdaHigh, bool& sclHigh, uint8_t* found, int maxFound) {
  useWire_ = false;
  usePins(sdaPin, sclPin);
  sdaHigh = gpio_get_level(static_cast<gpio_num_t>(sdaPin)) == 1;
  sclHigh = gpio_get_level(static_cast<gpio_num_t>(sclPin)) == 1;
  int n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (probe(a)) {
      if (n < maxFound) found[n] = a;
      n++;
    }
  }
  return n;
}

bool SoftOled::begin() {
  delay(50);  // the panel needs a moment after power-up
  if (wire_ != nullptr) {
    useWire_ = true;
    for (const uint8_t a : {addr_, static_cast<uint8_t>(addr_ ^ 0x01)}) {  // 0x3C and 0x3D
      if (probe(a)) {
        addr_ = a;
        return initPanel(false);
      }
    }
    useWire_ = false;
  }
  const int first = sda_, second = scl_;
  const int orders[2][2] = {{first, second}, {second, first}};
  bool answered = false;
  for (const auto& o : orders) {
    usePins(o[0], o[1]);
    for (const uint8_t a : {addr_, static_cast<uint8_t>(addr_ ^ 0x01)}) {  // 0x3C and 0x3D
      if (probe(a)) {
        addr_ = a;
        answered = true;
        break;
      }
    }
    if (answered) break;
  }
  if (!answered) {
    usePins(first, second);
    return false;
  }
  return initPanel(false);
}

bool SoftOled::initPanel(bool ssd1306) {
  ssd1306_ = ssd1306;
  // SH1106 RAM is 132 columns wide and the 1.3" panels show columns 2..129; the SSD1306 has 128.
  columnOffset_ = ssd1306 ? 0 : 2;
  // Same init as Adafruit's SH1106G driver.
  static const uint8_t sh1106[] = {
      0xAE,        // display off
      0xD5, 0x80,  // clock divide
      0xA8, 0x3F,  // multiplex 64
      0xD3, 0x00,  // display offset
      0x40,        // start line 0
      0xAD, 0x8B,  // DC-DC on
      0xA1,        // segment remap
      0xC8,        // COM scan descending
      0xDA, 0x12,  // COM pins
      0x81, 0x7F,  // contrast
      0xD9, 0x1F,  // precharge
      0xDB, 0x40,  // VCOM detect
      0x33,        // pump voltage
      0xA6,        // normal (not inverted)
      0xA4,        // show RAM content
  };
  // Adafruit's SSD1306 128x64 init, in page addressing mode (what display() uses).
  static const uint8_t ssd[] = {
      0xAE,        // display off
      0xD5, 0x80,  // clock divide
      0xA8, 0x3F,  // multiplex 64
      0xD3, 0x00,  // display offset
      0x40,        // start line 0
      0x8D, 0x14,  // charge pump on (without it an SSD1306 stays dark)
      0x20, 0x02,  // page addressing mode
      0xA1,        // segment remap
      0xC8,        // COM scan descending
      0xDA, 0x12,  // COM pins
      0x81, 0xCF,  // contrast
      0xD9, 0xF1,  // precharge
      0xDB, 0x40,  // VCOM detect
      0x2E,        // scrolling off
      0xA4,        // show RAM content
      0xA6,        // normal (not inverted)
  };
  const bool ok = ssd1306 ? commands(ssd, sizeof(ssd)) : commands(sh1106, sizeof(sh1106));
  if (!ok) return false;
  clearRam();
  clearDisplay();
  display();
  delay(100);
  static const uint8_t on[] = {0xAF};
  return commands(on, 1);
}

bool SoftOled::sendFrame() {
  bool ok = true;
  for (int page = 0; page < kH / 8; page++) {
    const uint8_t pos[] = {static_cast<uint8_t>(0xB0 + page), static_cast<uint8_t>(columnOffset_ & 0x0F),
                           static_cast<uint8_t>(0x10 | (columnOffset_ >> 4))};
    ok = commands(pos, sizeof(pos)) && ok;
    const uint8_t* row = buffer_ + page * kW;
    if (useWire_) {
      // The Arduino Wire buffer holds 128 bytes, so each page goes in chunks with their own control byte.
      for (int x = 0; x < kW; x += 32) {
        wire_->beginTransmission(addr_);
        wire_->write(0x40);
        wire_->write(row + x, 32);
        ok = wire_->endTransmission() == 0 && ok;
      }
      continue;
    }
    start();
    ok = writeByte(addr_ << 1) && ok;
    writeByte(0x40);  // control byte: data stream
    for (int x = 0; x < kW; x++) writeByte(row[x]);
    stop();
  }
  return ok;  // false if the panel stopped answering
}

// Zeroes all 132 RAM columns of every page. The SH1106 shows 128 of them; the 2 to 4 that display()
// never writes would otherwise keep power-up noise and show as a line at the screen edge.
void SoftOled::clearRam() {
  static const uint8_t zeros[33] = {0x40};  // control byte (data) + 32 zero bytes
  for (int page = 0; page < kH / 8; page++) {
    const uint8_t pos[] = {static_cast<uint8_t>(0xB0 + page), 0x00, 0x10};
    commands(pos, sizeof(pos));
    for (int sent = 0; sent < 132; sent += 32) {
      const int n = min(32, 132 - sent);
      if (useWire_) {
        wire_->beginTransmission(addr_);
        wire_->write(zeros, n + 1);
        wire_->endTransmission();
      } else {
        start();
        writeByte(addr_ << 1);
        for (int i = 0; i <= n; i++) writeByte(zeros[i]);
        stop();
      }
    }
  }
}

void SoftOled::clearDisplay() { memset(buffer_, 0, sizeof(buffer_)); }

void SoftOled::fillScreen(uint16_t color) { memset(buffer_, color ? 0xFF : 0x00, sizeof(buffer_)); }

void SoftOled::setContrast(uint8_t level) {
  const uint8_t cmd[] = {0x81, level};
  commands(cmd, sizeof(cmd));
}

void SoftOled::drawPixel(int16_t x, int16_t y, uint16_t color) {
  if (x < 0 || y < 0 || x >= width() || y >= height()) return;
  // Rotation is not used; width() and height() stay 128 and 64.
  uint8_t& b = buffer_[x + (y / 8) * kW];
  const uint8_t bit = 1 << (y & 7);
  if (color) {
    b |= bit;
  } else {
    b &= ~bit;
  }
}
