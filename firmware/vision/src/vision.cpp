#include "vision.h"

#include <algorithm>
#include <cstring>

#include "camera.h"
#include "config.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "faces.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "link.h"
#include "stream.h"

static const char *TAG = "vision";

static SemaphoreHandle_t s_lock;
static VisionStatus s_status;
static size_t s_heap_int_low = SIZE_MAX;  // lowest free internal RAM seen by the camera loop (after boot)

static int64_t now_ms() { return esp_timer_get_time() / 1000; }

static void vision_task(void *) {
  bool tracking = false;
  std::string name = "unknown";  // confirmed identity, what Main hears
  float similarity = 0;
  std::string candidate;  // latest identification result and how many times in a row it came
  int votes = 0;
  int64_t last_identify = 0, last_seen = 0, last_event = 0, fps_start = now_ms();
  int frames = 0;
  float fps = 0;

  for (;;) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      ESP_LOGW(TAG, "no frame");
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    int64_t now = now_ms();
    // Recognition is slow (~250 ms): it runs on every frame until FACE_CONFIRM_VOTES results in a row
    // agree (and while the accuracy test runs), then once per RECOGNIZE_INTERVAL_MS. Detection runs
    // every frame for tracking.
    const bool settled = tracking && candidate == name && votes >= FACE_CONFIRM_VOTES;
    bool identify = !settled || faces_test_active() || now - last_identify >= RECOGNIZE_INTERVAL_MS;
    const camera_fb_t *frame = camera_rotate(fb);  // upright for detection and the preview
    FaceResult r = faces_process(frame, identify);
    if (stream_wanted()) stream_publish(frame);
    esp_camera_fb_return(fb);

    if (r.enroll_done) link_send_enroll_result(r.enroll_name.c_str(), r.enroll_ok, r.enroll_count);
    if (r.present) {
      if (r.identified) {
        last_identify = now;
        if (r.name == candidate) {
          votes++;
        } else {
          candidate = r.name;
          votes = 1;
        }
        if (votes >= FACE_CONFIRM_VOTES) {
          if (candidate != name) {
            ESP_LOGI(TAG, "face: %s (%.2f), %d in view, %.1f fps", candidate.c_str(), r.similarity, r.count, fps);
          }
          name = candidate;
          similarity = r.similarity;
        }
      }
      tracking = true;
      last_seen = now;
      if (now - last_event >= FACE_EVENT_INTERVAL_MS) {
        link_send_face(name.c_str(), similarity, r.x, r.y);
        last_event = now;
      }
    } else if (tracking && now - last_seen > FACE_LOST_MS) {
      tracking = false;
      name = "unknown";
      similarity = 0;
      candidate.clear();
      votes = 0;
      ESP_LOGI(TAG, "face lost");
      link_send_lost();
    }

    s_heap_int_low = std::min(s_heap_int_low, heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    frames++;
    if (now - fps_start >= 10000) {
      fps = frames * 1000.0f / (now - fps_start);
      ESP_LOGI(TAG, "%.1f fps, %d face(s) in view", fps, r.count);
      frames = 0;
      fps_start = now;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_status.present = tracking;
    s_status.count = r.count;
    s_status.name = tracking ? name : "";
    s_status.similarity = tracking ? similarity : 0;
    if (r.present) {
      s_status.x = r.x;
      s_status.y = r.y;
    }
    s_status.fps = fps;
    s_status.heap_int_low = s_heap_int_low;
    xSemaphoreGive(s_lock);
  }
}

void vision_start() {
  s_lock = xSemaphoreCreateMutex();
  // Large stack for the neural network code; core 1 keeps WiFi on core 0. The stack goes to PSRAM to
  // spare internal RAM, but only with the store on the SD card: this task writes enrolled samples, and
  // a flash write with the stack in PSRAM crashes (the cache is off during flash writes). The store only
  // ever moves from flash to SD at runtime, never back.
  const bool on_sd = strcmp(faces_store().where, "sd") == 0;
  BaseType_t ok = pdFAIL;
  if (on_sd) {
    ok = xTaskCreatePinnedToCoreWithCaps(vision_task, "vision", 16 * 1024, nullptr, 5, nullptr, 1,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  if (ok != pdPASS) xTaskCreatePinnedToCore(vision_task, "vision", 16 * 1024, nullptr, 5, nullptr, 1);
  ESP_LOGI(TAG, "camera task stack in %s", ok == pdPASS ? "PSRAM" : "internal RAM");
}

VisionStatus vision_status() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  VisionStatus s = s_status;
  xSemaphoreGive(s_lock);
  return s;
}
