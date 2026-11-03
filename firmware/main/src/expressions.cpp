#include "expressions.h"

#if !defined(EVE_DISPLAY_OLED)  // the OLED build draws its expressions in oled_faces.cpp

#include <Arduino.h>
#include <string.h>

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
  // drawRGBBitmap with a const pointer takes Adafruit GFX's per-pixel PROGMEM path (about 1.3 s per
  // frame on the C5). writePixels streams the whole frame; on ESP32 it byte-swaps while sending and
  // never writes to the buffer, so the read-only flash mapping is safe.
  screen.startWrite();
  screen.setAddrWindow(0, 0, 320, 240);
  screen.writePixels(const_cast<uint16_t*>(static_cast<const uint16_t*>(ptr)), 320 * 240);
  screen.endWrite();
  esp_partition_munmap(handle);
  return true;
}

#endif  // !EVE_DISPLAY_OLED
