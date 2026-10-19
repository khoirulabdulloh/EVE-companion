// Face detection, recognition and the enrolled-people store.
// Only face embeddings (feature vectors) and names are stored, never images.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "esp_camera.h"

struct FaceResult {
  bool present = false;
  int count = 0;            // faces in view
  float x = 0, y = 0;       // centre of the largest face, 0..1 of the frame
  bool identified = false;  // name/similarity are fresh from this frame
  std::string name;         // enrolled name, or "unknown"
  float similarity = 0;
  bool enroll_done = false;  // an enrollment request finished on this frame
  bool enroll_ok = false;
  std::string enroll_name;
};

// Mounts the "storage" flash partition at /faces and loads the store.
bool faces_init();

// Runs detection on an RGB565 frame. With identify=true also runs recognition
// on the largest face. Performs a pending enrollment if one was requested.
FaceResult faces_process(const camera_fb_t *fb, bool identify);

bool faces_valid_name(const char *name);

// Queues an enrollment: the next frame with exactly one face is stored as a
// sample for this name. Call several times (small head turns) for accuracy.
bool faces_request_enroll(const char *name);
std::string faces_enroll_message();

// (name, sample count), sorted by name.
std::vector<std::pair<std::string, int>> faces_list();

// Deletes every sample for name. Returns how many were removed.
int faces_forget(const char *name);
void faces_forget_all();
