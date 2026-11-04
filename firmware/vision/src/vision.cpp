#include "vision.h"

#include "camera.h"
#include "config.h"
#include "esp_camera.h"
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

static int64_t now_ms() { return esp_timer_get_time() / 1000; }

static void vision_task(void *) {
  bool tracking = false;
  std::string name = "unknown";
  float similarity = 0;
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
    // Recognition is slow (~250 ms), so run it on a new face and then once
    // per RECOGNIZE_INTERVAL_MS; detection runs every frame for tracking.
    bool identify = !tracking || now - last_identify >= RECOGNIZE_INTERVAL_MS;
    const camera_fb_t *frame = camera_rotate(fb);  // upright for detection and the preview
    FaceResult r = faces_process(frame, identify);
    if (stream_wanted()) stream_publish(frame);
    esp_camera_fb_return(fb);

    if (r.enroll_done) link_send_enroll_result(r.enroll_name.c_str(), r.enroll_ok);
    if (r.present) {
      if (r.identified) {
        if (!tracking || r.name != name) {
          ESP_LOGI(TAG, "face: %s (%.2f), %d in view, %.1f fps", r.name.c_str(), r.similarity, r.count, fps);
        }
        name = r.name;
        similarity = r.similarity;
        last_identify = now;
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
      ESP_LOGI(TAG, "face lost");
      link_send_lost();
    }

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
    xSemaphoreGive(s_lock);
  }
}

void vision_start() {
  s_lock = xSemaphoreCreateMutex();
  // Large stack for the neural network code; core 1 keeps WiFi on core 0.
  xTaskCreatePinnedToCore(vision_task, "vision", 16 * 1024, nullptr, 5, nullptr, 1);
}

VisionStatus vision_status() {
  xSemaphoreTake(s_lock, portMAX_DELAY);
  VisionStatus s = s_status;
  xSemaphoreGive(s_lock);
  return s;
}
