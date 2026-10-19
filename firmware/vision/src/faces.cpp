#include "faces.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "config.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "human_face_detect.hpp"
#include "human_face_recognition.hpp"

static const char *TAG = "faces";
static const char *MOUNT = "/faces";
static const char *DB_PATH = "/faces/faces.bin";
static const uint32_t DB_MAGIC = 0x41564F4E;  // "NOVA"
static const int NAME_LEN = 32;

// Own store instead of esp-dl's DataBase: its delete only flags a record and
// leaves the embedding in flash, and its query returns positions, not ids.
// File: magic, feat_len, count, then count x (char name[32], float feat[feat_len]).
struct Sample {
  std::string name;
  std::vector<float> feat;
};

static SemaphoreHandle_t s_lock;
static HumanFaceDetect *s_detect;
static HumanFaceFeat *s_feat;
static int s_feat_len;
static std::vector<Sample> s_samples;
static std::string s_enroll_pending;
static std::string s_enroll_msg = "Ready";

static bool save_locked() {
  // Overwrite the old contents first so deleted embeddings do not linger in
  // the file's sectors. Best effort: flash wear levelling may keep old copies.
  FILE *f = fopen(DB_PATH, "r+b");
  if (f) {
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    static const uint8_t zeros[256] = {};
    for (long done = 0; done < size; done += sizeof(zeros)) {
      fwrite(zeros, 1, std::min<long>(sizeof(zeros), size - done), f);
    }
    fclose(f);
  }
  f = fopen(DB_PATH, "wb");
  if (!f) {
    ESP_LOGE(TAG, "cannot write %s", DB_PATH);
    return false;
  }
  uint32_t head[3] = {DB_MAGIC, (uint32_t)s_feat_len, (uint32_t)s_samples.size()};
  bool ok = fwrite(head, sizeof(head), 1, f) == 1;
  for (const Sample &s : s_samples) {
    char name[NAME_LEN] = {};
    strncpy(name, s.name.c_str(), NAME_LEN - 1);
    ok = ok && fwrite(name, NAME_LEN, 1, f) == 1;
    ok = ok && fwrite(s.feat.data(), sizeof(float), s_feat_len, f) == (size_t)s_feat_len;
  }
  fclose(f);
  if (!ok) ESP_LOGE(TAG, "write error");
  return ok;
}

static void load() {
  FILE *f = fopen(DB_PATH, "rb");
  if (!f) {
    ESP_LOGI(TAG, "no store yet");
    return;
  }
  uint32_t head[3];
  if (fread(head, sizeof(head), 1, f) != 1 || head[0] != DB_MAGIC || head[1] != (uint32_t)s_feat_len) {
    ESP_LOGW(TAG, "store empty or from another model, ignoring it");
    fclose(f);
    return;
  }
  for (uint32_t i = 0; i < head[2]; i++) {
    char name[NAME_LEN];
    Sample s;
    s.feat.resize(s_feat_len);
    if (fread(name, NAME_LEN, 1, f) != 1 ||
        fread(s.feat.data(), sizeof(float), s_feat_len, f) != (size_t)s_feat_len) {
      ESP_LOGW(TAG, "store truncated at sample %u", (unsigned)i);
      break;
    }
    name[NAME_LEN - 1] = 0;
    s.name = name;
    s_samples.push_back(std::move(s));
  }
  fclose(f);
}

bool faces_init() {
  s_lock = xSemaphoreCreateMutex();

  esp_vfs_fat_mount_config_t mc = {};
  mc.format_if_mount_failed = true;
  mc.max_files = 4;
  mc.allocation_unit_size = CONFIG_WL_SECTOR_SIZE;
  wl_handle_t wl;
  esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT, "storage", &mc, &wl);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "mount failed: %s", esp_err_to_name(err));
    return false;
  }

  s_detect = new HumanFaceDetect();
  s_feat = new HumanFaceFeat();
  s_feat_len = s_feat->get_feat_len();
  load();
  ESP_LOGI(TAG, "feature length %d, %u samples loaded", s_feat_len, (unsigned)s_samples.size());
  return true;
}

static std::vector<float> embed(const dl::image::img_t &img, const dl::detect::result_t &face) {
  dl::TensorBase *t = s_feat->run(img, face.keypoint);
  const float *p = (const float *)t->data;
  std::vector<float> v(p, p + s_feat_len);
  float norm = 0;
  for (float x : v) norm += x * x;
  norm = std::sqrt(norm);
  if (norm > 0) {
    for (float &x : v) x /= norm;
  }
  return v;
}

FaceResult faces_process(const camera_fb_t *fb, bool identify) {
  FaceResult r;
  // esp32-camera delivers RGB565 high byte first.
  dl::image::img_t img = {fb->buf, (uint16_t)fb->width, (uint16_t)fb->height,
                          dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
  std::list<dl::detect::result_t> &dets = s_detect->run(img);

  xSemaphoreTake(s_lock, portMAX_DELAY);
  std::string pending = s_enroll_pending;
  xSemaphoreGive(s_lock);

  if (dets.empty()) return r;  // a pending enrollment waits for a face

  auto best = std::max_element(dets.begin(), dets.end(), [](const auto &a, const auto &b) {
    return a.box_area() < b.box_area();
  });
  r.present = true;
  r.count = dets.size();
  r.x = (best->box[0] + best->box[2]) / 2.0f / fb->width;
  r.y = (best->box[1] + best->box[3]) / 2.0f / fb->height;

  if (!pending.empty()) {
    r.enroll_done = true;
    r.enroll_name = pending;
    char msg[96];
    if (dets.size() != 1) {
      snprintf(msg, sizeof(msg), "Enroll failed: %d faces in view, need exactly one", (int)dets.size());
    } else {
      Sample s{pending, embed(img, *best)};
      xSemaphoreTake(s_lock, portMAX_DELAY);
      s_samples.push_back(std::move(s));
      r.enroll_ok = save_locked();
      int n = std::count_if(s_samples.begin(), s_samples.end(),
                            [&](const Sample &x) { return x.name == pending; });
      xSemaphoreGive(s_lock);
      if (r.enroll_ok) {
        snprintf(msg, sizeof(msg), "Stored sample %d for %s", n, pending.c_str());
      } else {
        snprintf(msg, sizeof(msg), "Enroll failed: could not write flash");
      }
    }
    ESP_LOGI(TAG, "%s", msg);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_enroll_pending.clear();
    s_enroll_msg = msg;
    xSemaphoreGive(s_lock);
    return r;
  }

  if (identify) {
    std::vector<float> q = embed(img, *best);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const Sample *match = nullptr;
    float best_sim = -1;
    for (const Sample &s : s_samples) {
      float sim = 0;
      for (int i = 0; i < s_feat_len; i++) sim += s.feat[i] * q[i];
      if (sim > best_sim) {
        best_sim = sim;
        match = &s;
      }
    }
    r.identified = true;
    r.similarity = best_sim < 0 ? 0 : best_sim;
    r.name = (match && best_sim >= FACE_MATCH_THRESHOLD) ? match->name : "unknown";
    xSemaphoreGive(s_lock);
  }
  return r;
}

bool faces_valid_name(const char *name) {
  size_t n = strlen(name);
  if (n == 0 || n >= NAME_LEN || strcmp(name, "unknown") == 0) return false;
  for (size_t i = 0; i < n; i++) {
    char c = name[i];
    if (!(isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_')) return false;
  }
  return true;
}

bool faces_request_enroll(const char *name) {
  if (!faces_valid_name(name)) return false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_enroll_pending = name;
  s_enroll_msg = std::string("Waiting for one face to enroll ") + name;
  xSemaphoreGive(s_lock);
  return true;
}

std::string faces_enroll_message() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  std::string m = s_enroll_msg;
  xSemaphoreGive(s_lock);
  return m;
}

std::vector<std::pair<std::string, int>> faces_list() {
  std::map<std::string, int> counts;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (const Sample &s : s_samples) counts[s.name]++;
  xSemaphoreGive(s_lock);
  return {counts.begin(), counts.end()};
}

int faces_forget(const char *name) {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  size_t before = s_samples.size();
  s_samples.erase(std::remove_if(s_samples.begin(), s_samples.end(),
                                 [&](const Sample &s) { return s.name == name; }),
                  s_samples.end());
  int removed = before - s_samples.size();
  if (removed) save_locked();
  xSemaphoreGive(s_lock);
  ESP_LOGI(TAG, "forgot %s (%d samples)", name, removed);
  return removed;
}

void faces_forget_all() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_samples.clear();
  save_locked();
  xSemaphoreGive(s_lock);
  ESP_LOGI(TAG, "forgot everyone");
}
