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
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "human_face_detect.hpp"
#include "human_face_recognition.hpp"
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
    ESP_LOGW(TAG, "no SD card (%s): faces stay in flash", esp_err_to_name(err));
    s_card = nullptr;
    return false;
  }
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

bool faces_init() {
  s_lock = xSemaphoreCreateMutex();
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

FaceStore faces_store() {
  FaceStore st;
  st.where = s_db == SD_DB ? "sd" : "flash";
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
      std::vector<float> e = embed(img, *best);
      Sample s;
      s.name = pending;
      s.feat.assign(e.begin(), e.end());
      xSemaphoreTake(s_lock, portMAX_DELAY);
      s_samples.push_back(std::move(s));
      r.enroll_ok = append_locked();
      if (!r.enroll_ok) s_samples.pop_back();  // keep RAM and the store the same
      int n = std::count_if(s_samples.begin(), s_samples.end(),
                            [&](const Sample &x) { return x.name == pending; });
      xSemaphoreGive(s_lock);
      if (r.enroll_ok) {
        snprintf(msg, sizeof(msg), "Stored sample %d for %s", n, pending.c_str());
      } else {
        snprintf(msg, sizeof(msg), "Enroll failed: could not write the %s store",
                 s_db == SD_DB ? "SD card" : "flash");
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
