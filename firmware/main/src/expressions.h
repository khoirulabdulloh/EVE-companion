// Full-screen expression images stored raw in the `expr` flash partition (ESP32-S3 build).
// Format is written by tools/make_expr_bin.py; keep the two in sync.
#pragma once

#include <esp_partition.h>

#include "eyes.h"  // Screen: the display type of this build

class Expressions {
 public:
  static constexpr int kMaxExpressions = 10;
  static constexpr int kMaxFrames = 5;

  // Returns the number of expressions found (0 if the partition is missing or empty).
  int begin();
  int count() const { return header_.count; }
  int find(const char* name) const;  // -1 if unknown
  const char* name(int expression) const { return header_.entries[expression].name; }
  int frameCount(int expression) const;
  // Draws one frame full-screen. Returns false on error. On the 128x64 OLED the 320x240 color frame
  // is scaled down and turned into black and white (bright pixels lit).
  bool drawFrame(Screen& screen, int expression, int frame);

 private:
  struct Entry {
    char name[16];
    uint8_t frames;
    uint8_t pad[3];
  };
  struct Header {
    char magic[4];
    uint8_t version;
    uint8_t count;
    uint16_t reserved;
    Entry entries[kMaxExpressions];
  };

  static constexpr uint32_t kHeaderBytes = 0x10000;
  static constexpr uint32_t kSlotBytes = 0x30000;
  static constexpr uint32_t kFrameBytes = 320 * 240 * 2;

  const esp_partition_t* part_ = nullptr;
  Header header_{};
};
