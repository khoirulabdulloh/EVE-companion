// The camera loop: capture, detect, recognize, report to Main, feed the preview.
#pragma once

#include <string>

struct VisionStatus {
  bool present = false;
  int count = 0;
  std::string name;  // last identity of the tracked face, "unknown" if no match
  float similarity = 0;
  float x = 0, y = 0;
  float fps = 0;
};

void vision_start();
VisionStatus vision_status();
