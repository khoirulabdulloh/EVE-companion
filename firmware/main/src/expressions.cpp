#include "expressions.h"

#include <Arduino.h>
#include <string.h>

namespace {
// OLED only: a pixel is lit when its brightness (0..255, weighted 0.3 R, 0.6 G, 0.1 B) is above this.
constexpr int kLitThreshold = 60;
}  // namespace

int Expressions::begin() {
  header_ = Header{};
  part_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40), "expr");
  if (part_ == nullptr) return 0;
  if (esp_partition_read(part_, 0, &header_, sizeof(header_)) != ESP_OK) {
    header_ = Header{};
    return 0;
  }
  if (memcmp(header_.magic, "NXPR", 4) != 0 || header_.version != 1 || header_.count > kMaxExpressions) {
    header_ = Header{};
  }
  return header_.count;
}

int Expressions::find(const char* name) const {
  for (int i = 0; i < header_.count; i++) {
    if (strncmp(header_.entries[i].name, name, sizeof(header_.entries[i].name)) == 0) return i;
  }
  return -1;
}

int Expressions::frameCount(int expression) const {
  if (expression < 0 || expression >= header_.count) return 0;
  return min<int>(header_.entries[expression].frames, kMaxFrames);
}

bool Expressions::drawFrame(Screen& screen, int expression, int frame) {
  if (frame < 0 || frame >= frameCount(expression)) return false;
  const uint32_t offset = kHeaderBytes + (expression * kMaxFrames + frame) * kSlotBytes;
  const void* ptr = nullptr;
  esp_partition_mmap_handle_t handle;
  if (esp_partition_mmap(part_, offset, kFrameBytes, ESP_PARTITION_MMAP_DATA, &ptr, &handle) != ESP_OK) {
    return false;
  }
#if defined(EVE_DISPLAY_OLED)
  // Nearest-pixel scale from 320x240 to the screen size, then a brightness threshold. The frame is
  // stored as native RGB565 (the LCD path byte-swaps while sending).
  const uint16_t* px = static_cast<const uint16_t*>(ptr);
  const int w = screen.width();
  const int h = screen.height();
  screen.clearDisplay();
  for (int y = 0; y < h; y++) {
    const int sy = (y * 240 + 120) / h;
    const uint16_t* row = px + sy * 320;
    for (int x = 0; x < w; x++) {
      const uint16_t c = row[(x * 320 + 160) / w];
      const int r = (c >> 11) << 3, g = ((c >> 5) & 0x3F) << 2, b = (c & 0x1F) << 3;
      // The outer 1-pixel frame stays dark: image borders turn into lines at the screen edge otherwise.
      const bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1;
      if (!edge && r * 3 + g * 6 + b > kLitThreshold * 10) screen.drawPixel(x, y, OLED_WHITE);
    }
  }
  screen.display();
#else
  // drawRGBBitmap with a const pointer takes Adafruit GFX's per-pixel PROGMEM path (about 1.3 s per
  // frame on the C5). writePixels streams the whole frame; on ESP32 it byte-swaps while sending and
  // never writes to the buffer, so the read-only flash mapping is safe.
  screen.startWrite();
  screen.setAddrWindow(0, 0, 320, 240);
  screen.writePixels(const_cast<uint16_t*>(static_cast<const uint16_t*>(ptr)), 320 * 240);
  screen.endWrite();
#endif
  esp_partition_munmap(handle);
  return true;
}
