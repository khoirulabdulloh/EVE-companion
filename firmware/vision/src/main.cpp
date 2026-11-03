// EVE Vision board: camera, on-device face detection and recognition,
// local enrollment dashboard, events to the Main board over UART.
#include <cstring>

#include "camera.h"
#include "esp_log.h"
#include "faces.h"
#include "link.h"
#include "nvs_flash.h"
#include "stream.h"
#include "usb_cam.h"
#include "version.h"
#include "vision.h"
#include "web.h"
#include "wifi.h"

static const char *TAG = "main";

extern "C" void app_main() {
  ESP_LOGI(TAG, "EVE Vision boot | firmware " EVE_VISION_VERSION);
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
  if (!faces_init()) {
    ESP_LOGE(TAG, "face store unavailable, stopping");
    return;
  }
  link_init();
  wifi_start();
  web_start();
  usb_cam_start();
  vision_start();
}
