#include "faces.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sys/stat.h>
#include <unistd.h>

#include "config.h"
#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "human_face_detect.hpp"
#include "human_face_recognition.hpp"
#include "nvs.h"
#include "sdmmc_cmd.h"

static const char *TAG = "faces";
static const char *FLASH_MOUNT = "/faces";
static const char *FLASH_DB = "/faces/faces.bin";
static const char *SD_MOUNT = "/sd";
static const char *SD_DIR = "/sd/eve";
static const char *SD_DB = "/sd/eve/faces.bin";
static const uint32_t DB_MAGIC = 0x41564F4E;  // "NOVA": kept so stores written by older firmware still load
static const int NAME_LEN = 32;

// Embeddings live in PSRAM. With the default heap settings every allocation under 16 KB (one sample is
// about 2 KB) comes from internal RAM, which WiFi and the face models need.
template <class T>
struct PsramAlloc {
  using value_type = T;
  PsramAlloc() = default;
  template <class U>
  PsramAlloc(const PsramAlloc<U> &) {}
  T *allocate(size_t n) {
    void *p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(n * sizeof(T));
    if (!p) abort();
    return (T *)p;
  }
  void deallocate(T *p, size_t) { free(p); }
};
template <class T, class U>
bool operator==(const PsramAlloc<T> &, const PsramAlloc<U> &) { return true; }
template <class T, class U>
bool operator!=(const PsramAlloc<T> &, const PsramAlloc<U> &) { return false; }

// Own store instead of esp-dl's DataBase: its delete only flags a record and
// leaves the embedding in flash, and its query returns positions, not ids.
// File: magic, feat_len, count, then count x (char name[32], float feat[feat_len]).
// The same file format is used on the SD card (/sd/eve/faces.bin) and in the flash "storage" partition.
struct Sample {
  std::string name;
  std::vector<float, PsramAlloc<float>> feat;
};

static SemaphoreHandle_t s_lock;
static HumanFaceDetect *s_detect;
static HumanFaceFeat *s_feat;
static int s_feat_len;
static std::vector<Sample, PsramAlloc<Sample>> s_samples;
static std::string s_enroll_pending;
static std::string s_enroll_msg = "Ready";
static bool s_flash_ok = false;
static bool s_sd_ok = false;
static std::string s_sd_err = "not checked";
static float s_thr = FACE_MATCH_THRESHOLD, s_margin = FACE_MATCH_MARGIN;
static std::string s_last_quality = "no face checked yet";

// A guided enrollment in progress (faces_request_enroll). Guarded by s_lock.
struct EnrollRun {
  bool active = false;
  std::string name;
  int want = 0;
  int64_t start = 0, last = 0;  // ms
  std::vector<Sample, PsramAlloc<Sample>> taken;
};
static EnrollRun s_run;

// Accuracy test counters (faces_test_set). Guarded by s_lock.
struct TestRun {
  bool active = false;
  std::string label;  // enrolled name, or "other"
  int frames = 0, skipped = 0, correct = 0, false_accept = 0, false_reject = 0;
  std::vector<float, PsramAlloc<float>> genuine, impostor;  // label's own score; best other person's score
};
static TestRun s_test;

static int64_t now_ms() { return esp_timer_get_time() / 1000; }
static sdmmc_card_t *s_card = nullptr;
static const char *s_db = FLASH_DB;  // the store in use

static long record_size() { return NAME_LEN + (long)sizeof(float) * s_feat_len; }

// Overwrites a file with zeros so deleted embeddings do not linger in its sectors. Best effort: flash
// wear levelling and the SD card's own controller may keep old copies.
static void wipe_file(const char *path) {
  FILE *f = fopen(path, "r+b");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  static const uint8_t zeros[256] = {};
  for (long done = 0; done < size; done += sizeof(zeros)) {
    fwrite(zeros, 1, std::min<long>(sizeof(zeros), size - done), f);
  }
  fclose(f);
}

static bool write_record(FILE *f, const Sample &s) {
  char name[NAME_LEN] = {};
  strncpy(name, s.name.c_str(), NAME_LEN - 1);
  return fwrite(name, NAME_LEN, 1, f) == 1 &&
         fwrite(s.feat.data(), sizeof(float), s_feat_len, f) == (size_t)s_feat_len;
}

// Rewrites the whole store (after a delete).
static bool save_to(const char *path) {
  wipe_file(path);
  FILE *f = fopen(path, "wb");
  if (!f) {
    ESP_LOGE(TAG, "cannot write %s", path);
    return false;
  }
  uint32_t head[3] = {DB_MAGIC, (uint32_t)s_feat_len, (uint32_t)s_samples.size()};
  bool ok = fwrite(head, sizeof(head), 1, f) == 1;
  for (const Sample &s : s_samples) ok = ok && write_record(f, s);
  ok = fclose(f) == 0 && ok;
  if (!ok) ESP_LOGE(TAG, "write error on %s", path);
  return ok;
}

static bool save_locked() { return save_to(s_db); }

// Adds the newest sample without rewriting the rest: with hundreds of samples a full rewrite would hold
// the camera task for seconds. The record goes in first and the count after, so a power cut in between
// leaves the old count, and the half-written record is simply overwritten by the next enrollment.
static bool append_locked() {
  FILE *f = fopen(s_db, "r+b");
  if (!f) return save_locked();
  const uint32_t n = s_samples.size();
  bool ok = fseek(f, 12 + (long)(n - 1) * record_size(), SEEK_SET) == 0 && write_record(f, s_samples.back());
  ok = ok && fflush(f) == 0;
  ok = ok && fseek(f, 8, SEEK_SET) == 0 && fwrite(&n, sizeof(n), 1, f) == 1;
  ok = fclose(f) == 0 && ok;
  if (!ok) ESP_LOGE(TAG, "append error on %s", s_db);
  return ok;
}

static bool load_from(const char *path) {  // false: no usable store there
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  uint32_t head[3];
  if (fread(head, sizeof(head), 1, f) != 1 || head[0] != DB_MAGIC || head[1] != (uint32_t)s_feat_len) {
    ESP_LOGW(TAG, "%s empty or from another model, ignoring it", path);
    fclose(f);
    return false;
  }
  s_samples.reserve(head[2]);
  for (uint32_t i = 0; i < head[2]; i++) {
    char name[NAME_LEN];
    Sample s;
    s.feat.resize(s_feat_len);
    if (fread(name, NAME_LEN, 1, f) != 1 ||
        fread(s.feat.data(), sizeof(float), s_feat_len, f) != (size_t)s_feat_len) {
      ESP_LOGW(TAG, "%s truncated at sample %u", path, (unsigned)i);
      break;
    }
    name[NAME_LEN - 1] = 0;
    s.name = name;
    s_samples.push_back(std::move(s));
  }
  fclose(f);
  return true;
}

static bool mount_flash() {
  esp_vfs_fat_mount_config_t mc = {};
  mc.format_if_mount_failed = true;
  mc.max_files = 4;
  mc.allocation_unit_size = CONFIG_WL_SECTOR_SIZE;
  wl_handle_t wl;
  esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(FLASH_MOUNT, "storage", &mc, &wl);
  if (err != ESP_OK) ESP_LOGE(TAG, "flash store mount failed: %s", esp_err_to_name(err));
  return err == ESP_OK;
}

// Freenove ESP32-S3 CAM card slot, SDMMC 1-bit. The card is never formatted by the firmware: a card that
// does not mount (no card, exFAT, damaged) leaves the faces in flash.
static bool mount_sd() {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_DEFAULT;  // 20 MHz: plenty for a few hundred KB
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 1;
  slot.clk = (gpio_num_t)SD_PIN_CLK;
  slot.cmd = (gpio_num_t)SD_PIN_CMD;
  slot.d0 = (gpio_num_t)SD_PIN_D0;
  slot.d1 = GPIO_NUM_NC;
  slot.d2 = GPIO_NUM_NC;
  slot.d3 = GPIO_NUM_NC;
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  esp_vfs_fat_sdmmc_mount_config_t mc = {};
  mc.format_if_mount_failed = false;
  mc.max_files = 4;
  mc.allocation_unit_size = 16 * 1024;
  esp_err_t err = esp_vfs_fat_sdmmc_mount(SD_MOUNT, &host, &slot, &mc, &s_card);
  if (err != ESP_OK) {
    if (err == ESP_FAIL) {
      s_sd_err = "card found but no FAT32 file system (format it FAT32)";
    } else if (err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_RESPONSE || err == ESP_ERR_NOT_FOUND) {
      s_sd_err = std::string("no card, or it does not answer (") + esp_err_to_name(err) + ")";
    } else {
      s_sd_err = std::string("mount failed: ") + esp_err_to_name(err);
    }
    ESP_LOGW(TAG, "no SD card: %s; faces stay in flash", s_sd_err.c_str());
    s_card = nullptr;
    return false;
  }
  s_sd_err = "ok";
  ESP_LOGI(TAG, "SD card %s, %llu MB", s_card->cid.name,
           (unsigned long long)s_card->csd.capacity * s_card->csd.sector_size / (1024 * 1024));
  mkdir(SD_DIR, 0775);
  return true;
}

static bool file_exists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

// First boot with a card: the faces in flash are copied to the card, read back, and only then removed
// from flash, so nothing is lost if the copy fails.
static void migrate_flash_to_sd() {
  if (!s_flash_ok || !load_from(FLASH_DB) || s_samples.empty()) {
    s_samples.clear();
    return;
  }
  const size_t n = s_samples.size();
  if (!save_to(SD_DB)) {
    ESP_LOGE(TAG, "copy to SD failed, keeping %u samples in flash", (unsigned)n);
    s_db = FLASH_DB;
    return;
  }
  s_samples.clear();
  if (!load_from(SD_DB) || s_samples.size() != n) {
    ESP_LOGE(TAG, "SD copy does not read back, keeping the flash store");
    s_samples.clear();
    load_from(FLASH_DB);
    s_db = FLASH_DB;
    return;
  }
  wipe_file(FLASH_DB);
  unlink(FLASH_DB);
  ESP_LOGI(TAG, "moved %u samples from flash to the SD card", (unsigned)n);
}

static void load_tuning() {
  nvs_handle_t h;
  if (nvs_open("faces", NVS_READONLY, &h) != ESP_OK) return;
  uint32_t v;
  if (nvs_get_u32(h, "thr", &v) == ESP_OK) s_thr = v / 1000.0f;
  if (nvs_get_u32(h, "margin", &v) == ESP_OK) s_margin = v / 1000.0f;
  nvs_close(h);
}

bool faces_init() {
  s_lock = xSemaphoreCreateMutex();
  load_tuning();
  ESP_LOGI(TAG, "match threshold %.2f, margin %.2f", s_thr, s_margin);
  s_flash_ok = mount_flash();
  s_sd_ok = mount_sd();
  if (!s_flash_ok && !s_sd_ok) return false;

  s_detect = new HumanFaceDetect();
  s_feat = new HumanFaceFeat();
  s_feat_len = s_feat->get_feat_len();

  if (s_sd_ok) {
    s_db = SD_DB;
    if (file_exists(SD_DB)) {
      load_from(SD_DB);
    } else {
      migrate_flash_to_sd();
    }
  } else {
    s_db = FLASH_DB;
    if (!load_from(FLASH_DB)) ESP_LOGI(TAG, "no store yet");
  }
  ESP_LOGI(TAG, "feature length %d, %u samples loaded from %s", s_feat_len, (unsigned)s_samples.size(),
           s_db == SD_DB ? "SD card" : "flash");
  return true;
}

std::string faces_sd_rescan() {
  if (s_sd_ok) {
    const esp_err_t e = sdmmc_get_status(s_card);
    if (e == ESP_OK) return "SD card ok, faces are on it";
    return std::string("SD card does not answer (") + esp_err_to_name(e) + "): put it back and restart Vision";
  }
  if (!mount_sd()) return "No usable SD card: " + s_sd_err;
  s_sd_ok = true;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_samples.clear();
  s_db = SD_DB;
  if (file_exists(SD_DB)) {
    load_from(SD_DB);
  } else {
    migrate_flash_to_sd();
  }
  char msg[96];
  snprintf(msg, sizeof(msg), "SD card mounted; %u samples, kept on the %s", (unsigned)s_samples.size(),
           s_db == SD_DB ? "SD card" : "flash (copy to the card failed)");
  xSemaphoreGive(s_lock);
  ESP_LOGI(TAG, "%s", msg);
  return msg;
}

FaceStore faces_store() {
  FaceStore st;
  st.where = s_db == SD_DB ? "sd" : "flash";
  st.sd_error = s_sd_err;
  st.record_bytes = record_size();
  uint64_t total = 0, free_b = 0;
  if (esp_vfs_fat_info(s_db == SD_DB ? SD_MOUNT : FLASH_MOUNT, &total, &free_b) == ESP_OK) {
    st.total_kb = total / 1024;
    st.free_kb = free_b / 1024;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  st.samples = s_samples.size();
  xSemaphoreGive(s_lock);
  // The store grows one record per sample; RAM (PSRAM) also holds every sample.
  const uint64_t ram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  const uint64_t room = std::min<uint64_t>(free_b, ram > 512 * 1024 ? ram - 512 * 1024 : 0);
  st.room_samples = st.record_bytes ? room / st.record_bytes : 0;
  return st;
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

template <class A, class B>
static float dot(const A &a, const B &b) {
  float sim = 0;
  for (int i = 0; i < s_feat_len; i++) sim += a[i] * b[i];
  return sim;
}

// ---- Matching -------------------------------------------------------------------------------------

// Score of every enrolled person for one embedding: the mean of their FACE_TOPK best sample
// similarities, so one lucky sample cannot carry a match. Call with s_lock held.
static std::map<std::string, float> person_scores_locked(const std::vector<float> &q) {
  struct Top {
    float v[FACE_TOPK];
    int n = 0;
  };
  std::map<std::string, Top> tops;
  for (const Sample &s : s_samples) {
    const float sim = dot(s.feat, q);
    Top &t = tops[s.name];
    int i;
    if (t.n < FACE_TOPK) {
      i = t.n++;
    } else if (sim > t.v[FACE_TOPK - 1]) {
      i = FACE_TOPK - 1;  // replaces the smallest of the kept ones
    } else {
      continue;
    }
    t.v[i] = sim;
    for (; i > 0 && t.v[i] > t.v[i - 1]; i--) std::swap(t.v[i], t.v[i - 1]);  // keep descending
  }
  std::map<std::string, float> out;
  for (const auto &kv : tops) {
    float sum = 0;
    for (int i = 0; i < kv.second.n; i++) sum += kv.second.v[i];
    out[kv.first] = sum / kv.second.n;
  }
  return out;
}

// Best person (skipping `exclude`) and the runner-up's score.
static void best_two(const std::map<std::string, float> &scores, const std::string &exclude, std::string *name,
                     float *s1, float *s2) {
  *s1 = 0;
  *s2 = 0;
  name->clear();
  for (const auto &kv : scores) {
    if (kv.first == exclude) continue;
    if (kv.second > *s1) {
      *s2 = *s1;
      *s1 = kv.second;
      *name = kv.first;
    } else if (kv.second > *s2) {
      *s2 = kv.second;
    }
  }
}

// ---- Face quality ---------------------------------------------------------------------------------

struct Quality {
  const char *why = nullptr;  // nullptr = good enough
  int size = 0;
  float luma = 0, sharp = 0, yaw = 0, roll = 0, pitch = 0.5f;
};

static int luma_at(const camera_fb_t *fb, int x, int y) {  // RGB565, high byte first
  const uint8_t *px = fb->buf + 2 * (y * fb->width + x);
  const uint16_t v = (px[0] << 8) | px[1];
  const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  return (r * 8 * 77 + g * 4 * 150 + b * 8 * 29) >> 8;
}

// strict = enrollment: bigger face, more frontal, away from the frame edge.
static Quality check_quality(const camera_fb_t *fb, const dl::detect::result_t &d, bool strict) {
  Quality q;
  const int w = fb->width, h = fb->height;
  const int x0 = std::max(0, d.box[0]), y0 = std::max(0, d.box[1]);
  const int x1 = std::min(w - 2, d.box[2]), y1 = std::min(h - 2, d.box[3]);
  q.size = d.box[2] - d.box[0];
  if (d.keypoint.size() >= 10) {
    // esp-dl keypoints: left eye, left mouth corner, nose, right eye, right mouth corner (image sides).
    const std::vector<int> &k = d.keypoint;
    const float ex = k[6] - k[0], ey = k[7] - k[1];
    const float eye_dist = std::sqrt(ex * ex + ey * ey);
    const float eye_y = (k[1] + k[7]) / 2.0f, mouth_y = (k[3] + k[9]) / 2.0f;
    q.roll = std::atan2(ey, ex) * 57.2958f;
    q.yaw = eye_dist > 1 ? (k[4] - (k[0] + k[6]) / 2.0f) / eye_dist : 9;
    q.pitch = mouth_y > eye_y + 1 ? (k[5] - eye_y) / (mouth_y - eye_y) : 0.5f;
  }
  if (x1 > x0 + 4 && y1 > y0 + 4) {
    long sum = 0, grad = 0;
    int n = 0;
    for (int y = y0; y < y1; y += 2) {
      for (int x = x0; x < x1; x += 2) {
        const int l = luma_at(fb, x, y);
        sum += l;
        grad += std::abs(luma_at(fb, x + 1, y) - l) + std::abs(luma_at(fb, x, y + 1) - l);
        n++;
      }
    }
    q.luma = (float)sum / n;
    q.sharp = (float)grad / n;
  }
  if (q.size < (strict ? ENROLL_MIN_FACE_PX : ID_MIN_FACE_PX)) {
    q.why = "face too small, come closer";
  } else if (strict && (d.box[0] < FACE_EDGE_PX || d.box[1] < FACE_EDGE_PX || d.box[2] > w - 1 - FACE_EDGE_PX ||
                        d.box[3] > h - 1 - FACE_EDGE_PX)) {
    q.why = "face at the edge of the picture, move to the middle";
  } else if (d.keypoint.size() < 10) {
    q.why = "no face landmarks";
  } else if (std::fabs(q.roll) > (strict ? FACE_MAX_ROLL_DEG : ID_MAX_ROLL_DEG)) {
    q.why = "head tilted sideways, keep it level";
  } else if (std::fabs(q.yaw) > (strict ? ENROLL_MAX_YAW : ID_MAX_YAW)) {
    q.why = "head turned too far, face the camera";
  } else if (q.pitch < (strict ? FACE_PITCH_MIN : ID_PITCH_MIN) || q.pitch > (strict ? FACE_PITCH_MAX : ID_PITCH_MAX)) {
    q.why = "head tipped up or down, face the camera";
  } else if (q.luma < (strict ? FACE_MIN_LUMA : ID_MIN_LUMA)) {
    q.why = "too dark, add light";
  } else if (q.luma > (strict ? FACE_MAX_LUMA : ID_MAX_LUMA)) {
    q.why = "too bright, avoid strong light on the face";
  } else if (q.sharp < (strict ? FACE_MIN_SHARP : ID_MIN_SHARP)) {
    q.why = "blurry, hold still";
  }
  return q;
}

static std::string describe(const Quality &q) {
  char buf[128];
  snprintf(buf, sizeof(buf), "size %d px, light %.0f, sharp %.1f, yaw %.2f, roll %.0f, pitch %.2f: %s", q.size,
           q.luma, q.sharp, q.yaw, q.roll, q.pitch, q.why ? q.why : "ok");
  return buf;
}

// ---- Guided enrollment ----------------------------------------------------------------------------

static const char *const HINTS[] = {"turn your head slightly left", "turn slightly right", "tip your chin slightly up",
                                    "tip slightly down", "look straight at the camera"};

// Ends the run and stores the samples taken if there are enough (or a reason was given: nothing
// stored). Call with s_lock held.
static void finish_enroll_locked(FaceResult &r, const char *why) {
  const int got = s_run.taken.size();
  const int need = std::min(ENROLL_MIN_SAMPLES, s_run.want);
  char msg[200];
  r.enroll_done = true;
  r.enroll_name = s_run.name;
  r.enroll_ok = false;
  if (why) {
    snprintf(msg, sizeof(msg), "Enroll of %s stopped: %s", s_run.name.c_str(), why);
  } else if (got < need) {
    snprintf(msg, sizeof(msg),
             "Enroll of %s: time is up with %d good sample(s), nothing stored. Try again facing the camera in good light",
             s_run.name.c_str(), got);
  } else {
    int stored = 0;
    for (Sample &s : s_run.taken) {
      s_samples.push_back(std::move(s));
      if (!append_locked()) {
        s_samples.pop_back();  // keep RAM and the store the same
        break;
      }
      stored++;
    }
    const int total = std::count_if(s_samples.begin(), s_samples.end(),
                                    [&](const Sample &x) { return x.name == s_run.name; });
    r.enroll_ok = stored == got;
    r.enroll_count = stored;
    if (r.enroll_ok) {
      snprintf(msg, sizeof(msg), "Stored %d samples for %s (%d in total)", stored, s_run.name.c_str(), total);
    } else {
      snprintf(msg, sizeof(msg), "Enroll of %s: only %d of %d samples could be written to the %s", s_run.name.c_str(),
               stored, got, s_db == SD_DB ? "SD card" : "flash");
    }
  }
  ESP_LOGI(TAG, "%s", msg);
  s_enroll_msg = msg;
  s_run.active = false;
  s_run.taken.clear();
  s_run.taken.shrink_to_fit();
}

static void set_enroll_msg(const char *msg) {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_enroll_msg = msg;
  xSemaphoreGive(s_lock);
}

static void enroll_step(const camera_fb_t *fb, const dl::image::img_t &img, std::list<dl::detect::result_t> &dets,
                        FaceResult &r) {
  const int64_t now = now_ms();
  char msg[240];
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const std::string name = s_run.name;
  const int want = s_run.want, got = s_run.taken.size();
  if (now - s_run.start > ENROLL_TIMEOUT_MS) {
    finish_enroll_locked(r, nullptr);
    xSemaphoreGive(s_lock);
    return;
  }
  const bool too_soon = now - s_run.last < ENROLL_GAP_MS;
  xSemaphoreGive(s_lock);
  if (too_soon) return;

  if (dets.size() != 1) {
    snprintf(msg, sizeof(msg), "Sample %d/%d for %s: %s", got + 1, want, name.c_str(),
             dets.empty() ? "waiting for a face" : "more than one face in view, need exactly one");
    set_enroll_msg(msg);
    return;
  }
  const Quality q = check_quality(fb, dets.front(), true);
  if (q.why) {
    snprintf(msg, sizeof(msg), "Sample %d/%d for %s: %s", got + 1, want, name.c_str(), describe(q).c_str());
    set_enroll_msg(msg);
    return;
  }

  std::vector<float> e = embed(img, dets.front());
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (!s_run.active || s_run.name != name) {  // replaced meanwhile
    xSemaphoreGive(s_lock);
    return;
  }
  for (const Sample &t : s_run.taken) {
    if (dot(t.feat, e) > ENROLL_DUP_SIM) {
      snprintf(msg, sizeof(msg), "Sample %d/%d for %s: same as one already taken, %s", got + 1, want, name.c_str(),
               HINTS[got % 5]);
      s_enroll_msg = msg;
      xSemaphoreGive(s_lock);
      return;
    }
  }
  std::string other;
  float s1, s2;
  best_two(person_scores_locked(e), name, &other, &s1, &s2);
  if (!other.empty() && s1 >= s_thr) {
    snprintf(msg, sizeof(msg), "this face matches %s (%.2f); delete %s first if that is wrong", other.c_str(), s1,
             other.c_str());
    finish_enroll_locked(r, msg);
    xSemaphoreGive(s_lock);
    return;
  }
  Sample s;
  s.name = name;
  s.feat.assign(e.begin(), e.end());
  s_run.taken.push_back(std::move(s));
  s_run.last = now;
  if ((int)s_run.taken.size() >= want) {
    finish_enroll_locked(r, nullptr);
  } else {
    snprintf(msg, sizeof(msg), "Sample %d/%d for %s taken, now %s", got + 1, want, name.c_str(), HINTS[(got + 1) % 5]);
    s_enroll_msg = msg;
  }
  xSemaphoreGive(s_lock);
}

// ---- Accuracy test --------------------------------------------------------------------------------

// One identification while the test runs. Call with s_lock held.
static void test_record_locked(const std::map<std::string, float> &scores, const std::string &decision) {
  s_test.frames++;
  const bool other = s_test.label == "other";
  std::string best;
  float s1, s2;
  best_two(scores, other ? "" : s_test.label, &best, &s1, &s2);
  if (!best.empty() && s_test.impostor.size() < 5000) s_test.impostor.push_back(s1);  // best wrong person
  if (!other) {
    auto it = scores.find(s_test.label);
    if (it != scores.end() && s_test.genuine.size() < 5000) s_test.genuine.push_back(it->second);
  }
  if (decision == (other ? "unknown" : s_test.label)) {
    s_test.correct++;
  } else if (decision == "unknown") {
    s_test.false_reject++;
  } else {
    s_test.false_accept++;  // taken for someone else
  }
}

bool faces_test_set(bool on, const char *label, bool reset) {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  bool ok = true;
  if (reset) s_test = TestRun();
  if (on) {
    const std::string l = label ? label : "";
    const bool known = std::any_of(s_samples.begin(), s_samples.end(), [&](const Sample &s) { return s.name == l; });
    ok = l == "other" || known;
    if (ok) {
      s_test.label = l;
      s_test.active = true;
    }
  } else {
    s_test.active = false;
  }
  const bool active = s_test.active;
  const std::string label_now = s_test.label;
  xSemaphoreGive(s_lock);
  ESP_LOGI(TAG, "accuracy test %s %s", active ? "on, label" : "off", active ? label_now.c_str() : "");
  return ok;
}

bool faces_test_active() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  const bool on = s_test.active;
  xSemaphoreGive(s_lock);
  return on;
}

template <class V>
static cJSON *score_summary(const V &v, float thr) {
  cJSON *o = cJSON_CreateObject();
  cJSON_AddNumberToObject(o, "n", v.size());
  if (!v.empty()) {
    float lo = 1, hi = -1, sum = 0;
    int above = 0;
    for (float x : v) {
      lo = std::min(lo, x);
      hi = std::max(hi, x);
      sum += x;
      above += x >= thr;
    }
    cJSON_AddNumberToObject(o, "min", lo);
    cJSON_AddNumberToObject(o, "avg", sum / v.size());
    cJSON_AddNumberToObject(o, "max", hi);
    cJSON_AddNumberToObject(o, "above_threshold", above);
  }
  int bins[20] = {};
  for (float x : v) bins[std::min(19, std::max(0, (int)(x * 20)))]++;
  cJSON_AddItemToObject(o, "hist", cJSON_CreateIntArray(bins, 20));  // 0.05 wide, 0..1
  return o;
}

cJSON *faces_test_report() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddBoolToObject(j, "active", s_test.active);
  cJSON_AddStringToObject(j, "label", s_test.label.c_str());
  cJSON_AddNumberToObject(j, "frames", s_test.frames);
  cJSON_AddNumberToObject(j, "skipped", s_test.skipped);
  cJSON_AddNumberToObject(j, "correct", s_test.correct);
  cJSON_AddNumberToObject(j, "false_accept", s_test.false_accept);
  cJSON_AddNumberToObject(j, "false_reject", s_test.false_reject);
  cJSON_AddNumberToObject(j, "threshold", s_thr);
  cJSON_AddNumberToObject(j, "margin", s_margin);
  cJSON_AddItemToObject(j, "genuine", score_summary(s_test.genuine, s_thr));
  cJSON_AddItemToObject(j, "impostor", score_summary(s_test.impostor, s_thr));
  // Suggestion: just above the highest wrong-person score, so nobody is taken for someone else.
  if (!s_test.impostor.empty()) {
    const float hi = *std::max_element(s_test.impostor.begin(), s_test.impostor.end());
    const float t = std::min(0.90f, std::max(0.40f, std::ceil((hi + 0.03f) * 100) / 100));
    const int pass = std::count_if(s_test.genuine.begin(), s_test.genuine.end(), [&](float x) { return x >= t; });
    cJSON_AddNumberToObject(j, "suggested_threshold", t);
    if (!s_test.genuine.empty()) {
      cJSON_AddNumberToObject(j, "genuine_pass_at_suggested", (double)pass / s_test.genuine.size());
    }
  }
  xSemaphoreGive(s_lock);
  return j;
}

// ---- Tuning ---------------------------------------------------------------------------------------

bool faces_set_tuning(float threshold, float margin) {
  if (!(threshold >= 0.30f && threshold <= 0.95f && margin >= 0 && margin <= 0.50f)) return false;
  nvs_handle_t h;
  if (nvs_open("faces", NVS_READWRITE, &h) != ESP_OK) return false;
  const bool ok = nvs_set_u32(h, "thr", (uint32_t)lroundf(threshold * 1000)) == ESP_OK &&
                  nvs_set_u32(h, "margin", (uint32_t)lroundf(margin * 1000)) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (ok) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_thr = threshold;
    s_margin = margin;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "match threshold %.2f, margin %.2f", threshold, margin);
  }
  return ok;
}

void faces_tuning(float *threshold, float *margin) {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  *threshold = s_thr;
  *margin = s_margin;
  xSemaphoreGive(s_lock);
}

// ---- Per frame ------------------------------------------------------------------------------------

FaceResult faces_process(const camera_fb_t *fb, bool identify) {
  FaceResult r;
  // esp32-camera delivers RGB565 high byte first.
  dl::image::img_t img = {fb->buf, (uint16_t)fb->width, (uint16_t)fb->height,
                          dl::image::DL_IMAGE_PIX_TYPE_RGB565BE};
  std::list<dl::detect::result_t> &dets = s_detect->run(img);

  xSemaphoreTake(s_lock, portMAX_DELAY);
  const bool enrolling = s_run.active;
  xSemaphoreGive(s_lock);
  if (enrolling) enroll_step(fb, img, dets, r);
  if (dets.empty()) return r;

  auto best = std::max_element(dets.begin(), dets.end(), [](const auto &a, const auto &b) {
    return a.box_area() < b.box_area();
  });
  r.present = true;
  r.count = dets.size();
  r.x = (best->box[0] + best->box[2]) / 2.0f / fb->width;
  r.y = (best->box[1] + best->box[3]) / 2.0f / fb->height;
  if (enrolling || !identify) return r;

  const Quality q = check_quality(fb, *best, false);
  if (q.why) {  // a poor view gives no vote rather than a guess
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_last_quality = describe(q);
    if (s_test.active) s_test.skipped++;
    xSemaphoreGive(s_lock);
    return r;
  }
  std::vector<float> e = embed(img, *best);
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_last_quality = describe(q);
  const std::map<std::string, float> scores = person_scores_locked(e);
  std::string name;
  float s1, s2;
  best_two(scores, "", &name, &s1, &s2);
  r.identified = true;
  r.similarity = s1;
  const bool clear_winner = scores.size() < 2 || s1 - s2 >= s_margin;  // margin only with 2+ people
  r.name = (!name.empty() && s1 >= s_thr && clear_winner) ? name : "unknown";
  if (s_test.active) test_record_locked(scores, r.name);
  xSemaphoreGive(s_lock);
  return r;
}

bool faces_valid_name(const char *name) {
  size_t n = strlen(name);
  if (n == 0 || n >= NAME_LEN || strcmp(name, "unknown") == 0 || strcmp(name, "other") == 0) return false;
  for (size_t i = 0; i < n; i++) {
    char c = name[i];
    if (!(isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_')) return false;
  }
  return true;
}

bool faces_request_enroll(const char *name, int n) {
  if (!faces_valid_name(name)) return false;
  if (n <= 0) n = ENROLL_DEFAULT_SAMPLES;
  n = std::min(n, ENROLL_MAX_SAMPLES);
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_run = EnrollRun();
  s_run.active = true;
  s_run.name = name;
  s_run.want = n;
  s_run.start = now_ms();
  char msg[96];
  snprintf(msg, sizeof(msg), "Look at the camera: taking %d samples for %s", n, name);
  s_enroll_msg = msg;
  xSemaphoreGive(s_lock);
  return true;
}

std::string faces_enroll_message() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  std::string m = s_enroll_msg;
  xSemaphoreGive(s_lock);
  return m;
}

std::string faces_last_quality() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  std::string m = s_last_quality;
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
