#include "stream.h"

#include <cstdlib>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "stream";

static SemaphoreHandle_t s_lock;
static volatile bool s_enabled = false;
static volatile int s_clients = 0;
static volatile bool s_uvc_active = false;
static uint8_t *s_jpg = nullptr;
static size_t s_len = 0;
static uint32_t s_seq = 0;

void stream_init() { s_lock = xSemaphoreCreateMutex(); }

bool stream_enabled() { return s_enabled; }

void stream_set_enabled(bool on) {
  s_enabled = on;
  if (!on) {
    // Drop the last frame so nothing stale is served after switching off.
    xSemaphoreTake(s_lock, portMAX_DELAY);
    free(s_jpg);
    s_jpg = nullptr;
    s_len = 0;
    xSemaphoreGive(s_lock);
  }
  ESP_LOGI(TAG, "preview %s", on ? "on" : "off");
}

void stream_client_add() { s_clients = s_clients + 1; }
void stream_client_remove() { s_clients = s_clients - 1; }
void stream_set_uvc_active(bool active) { s_uvc_active = active; }

// A PC opening the USB webcam is an explicit local action, so it needs no
// separate "preview on"; the WiFi stream still requires the preview switch.
bool stream_wanted() { return s_uvc_active || (s_enabled && s_clients > 0); }

void stream_publish(const camera_fb_t *fb) {
  uint8_t *jpg = nullptr;
  size_t len = 0;
  if (!frame2jpg(const_cast<camera_fb_t *>(fb), 80, &jpg, &len)) {
    ESP_LOGW(TAG, "JPEG encode failed");
    return;
  }
  xSemaphoreTake(s_lock, portMAX_DELAY);
  free(s_jpg);
  s_jpg = jpg;
  s_len = len;
  s_seq++;
  xSemaphoreGive(s_lock);
}

size_t stream_wait_frame(uint8_t **buf, size_t *cap, uint32_t *seq, int timeout_ms) {
  for (int waited = 0; waited <= timeout_ms; waited += 20) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_jpg && s_seq != *seq) {
      if (*cap < s_len) {
        uint8_t *grown = (uint8_t *)heap_caps_realloc(*buf, s_len, MALLOC_CAP_SPIRAM);
        if (!grown) {
          xSemaphoreGive(s_lock);
          return 0;
        }
        *buf = grown;
        *cap = s_len;
      }
      memcpy(*buf, s_jpg, s_len);
      size_t len = s_len;
      *seq = s_seq;
      xSemaphoreGive(s_lock);
      return len;
    }
    xSemaphoreGive(s_lock);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return 0;
}
