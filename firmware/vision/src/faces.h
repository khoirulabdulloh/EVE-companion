// Face detection, recognition and the enrolled-people store.
// Only face embeddings (feature vectors) and names are stored, never images.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "cJSON.h"
#include "esp_camera.h"

struct FaceResult {
  bool present = false;
  int count = 0;            // faces in view
  float x = 0, y = 0;       // centre of the largest face, 0..1 of the frame
  bool identified = false;  // name/similarity are fresh from this frame (false: no try, or poor face)
  std::string name;         // enrolled name, or "unknown"
  float similarity = 0;     // score of the best person
  bool enroll_done = false;  // an enrollment run finished on this frame
  bool enroll_ok = false;
  int enroll_count = 0;      // samples stored by that run
  std::string enroll_name;
};

// Where the enrolled faces are kept and how much room is left.
struct FaceStore {
  const char *where = "flash";  // "sd" (SD card, /sd/eve/faces.bin) or "flash" (storage partition)
  int samples = 0;
  int record_bytes = 0;      // bytes per sample in the store (and in PSRAM)
  uint32_t total_kb = 0, free_kb = 0;
  uint32_t room_samples = 0;  // about how many more samples fit (store space and PSRAM)
  std::string sd_error;       // "ok", or why the card is not used
};

// Mounts the SD card at /sd and the "storage" flash partition at /faces, then loads the store: from the
// card when one is in (moving faces found in flash onto it once), else from flash. Samples sit in PSRAM.
bool faces_init();
FaceStore faces_store();

// Tries the SD card again at runtime (card put in after boot): mounts it and loads or moves the store
// like at boot. Must run on a task with an internal-RAM stack (it may write flash). Returns a message.
std::string faces_sd_rescan();

// Runs detection on an RGB565 frame. With identify=true also runs recognition on the largest face, if
// it passes the quality gates. Advances a running enrollment.
FaceResult faces_process(const camera_fb_t *fb, bool identify);

bool faces_valid_name(const char *name);

// Starts a guided enrollment: over the next frames, n good samples (quality gates, no near-duplicates,
// not matching another person) are collected for this name and then stored. n <= 0 means the default.
bool faces_request_enroll(const char *name, int n = 0);
std::string faces_enroll_message();
std::string faces_last_quality();  // measurements of the last face checked, for tuning

// Match threshold and margin (defaults in config.h, kept in NVS). Set from a task with an internal stack.
bool faces_set_tuning(float threshold, float margin);
void faces_tuning(float *threshold, float *margin);

// Accuracy test: while on, every identification is scored against the true label (an enrolled name,
// or "other" for a person who is not enrolled). Results add up until reset.
bool faces_test_set(bool on, const char *label, bool reset);
bool faces_test_active();
cJSON *faces_test_report();  // caller deletes

// (name, sample count), sorted by name.
std::vector<std::pair<std::string, int>> faces_list();

// Deletes every sample for name. Returns how many were removed.
int faces_forget(const char *name);
void faces_forget_all();
