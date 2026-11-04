// EVE Vision board: camera, on-device face detection and recognition,
// local enrollment dashboard, events to the Main board over UART.
#include <cstring>

#include "camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "faces.h"
#include "link.h"
#include "logbuf.h"
#include "nvs_flash.h"
#include "stream.h"
#include "usb_cam.h"
#include "version.h"
#include "vision.h"
#include "web.h"
#include "wifi.h"

static const char *TAG = "main";

// Free internal RAM after each start step (now / lowest so far), to see which step uses it.
static void heap_mark(const char *step) {
  ESP_LOGI(TAG, "after %s: internal RAM free %u, lowest %u", step,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
}

extern "C" void app_main() {
  logbuf_start();
  ESP_LOGI(TAG, "EVE Vision boot | firmware " EVE_VISION_VERSION);
  heap_mark("start");
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ESP_ERROR_CHECK(nvs_flash_init());
  }

  stream_init();
  if (!camera_init()) {
    ESP_LOGE(TAG, "no camera, stopping");
    return;
  }
  heap_mark("camera");
  if (!faces_init()) {
    ESP_LOGE(TAG, "face store unavailable, stopping");
    return;
  }
  heap_mark("face models and store");
  link_init();
  heap_mark("link");
  wifi_start();
  heap_mark("wifi");
  web_start();
  heap_mark("web");
  usb_cam_start();
  heap_mark("usb webcam");
  vision_start();
  heap_mark("camera task");
}
