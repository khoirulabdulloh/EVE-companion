// Expressions. LCD build: full-screen images stored raw in the `expr` flash partition; the format is
// written by tools/make_expr_bin.py, keep the two in sync. OLED build: drawn by code, see below.
#pragma once

#include "eyes.h"  // Screen: the display type of this build

#if defined(EVE_DISPLAY_OLED)
// OLED build: the expressions are drawn by code (oled_faces.cpp), with the same names as the image
// folders, so set_expression and the backend do not change. Each one is a loop of kFrames frames.
class Expressions {
 public:
  static constexpr int kFrames = 16;
  static constexpr uint32_t kFrameMs = 100;  // one loop = 1.6 s

  int begin();  // returns the number of expressions
  int count() const;  // the ones set_expression may pick; talking() is not among them
  int curious() const;  // shown while EVE listens
  int talking() const;  // shown while EVE speaks
  void setMouth(float level);  // 0..1: how far the talking face's mouth opens on its next frame
  int find(const char* name) const;  // -1 if unknown
  const char* name(int expression) const;
  int frameCount(int expression) const;
  bool drawFrame(Screen& screen, int expression, int frame);  // clears, draws and sends one frame
};
#else
#include <esp_partition.h>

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
  // Draws one frame full-screen. Returns false on error.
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
#endif  // EVE_DISPLAY_OLED
