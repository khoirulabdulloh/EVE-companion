#include "camera.h"

#include "config.h"
#include "esp_camera.h"
#include "esp_log.h"

static const char *TAG = "camera";

bool camera_init() {
  camera_config_t c = {};
  c.pin_pwdn = -1;
  c.pin_reset = -1;
  c.pin_xclk = CAM_PIN_XCLK;
  c.pin_sccb_sda = CAM_PIN_SIOD;
  c.pin_sccb_scl = CAM_PIN_SIOC;
  c.pin_d7 = CAM_PIN_D7;
  c.pin_d6 = CAM_PIN_D6;
  c.pin_d5 = CAM_PIN_D5;
  c.pin_d4 = CAM_PIN_D4;
  c.pin_d3 = CAM_PIN_D3;
  c.pin_d2 = CAM_PIN_D2;
  c.pin_d1 = CAM_PIN_D1;
  c.pin_d0 = CAM_PIN_D0;
  c.pin_vsync = CAM_PIN_VSYNC;
  c.pin_href = CAM_PIN_HREF;
  c.pin_pclk = CAM_PIN_PCLK;
  c.xclk_freq_hz = 20000000;
  c.ledc_timer = LEDC_TIMER_0;
  c.ledc_channel = LEDC_CHANNEL_0;
  // RGB565 because the face models need raw pixels; JPEG is encoded only
  // while a preview is being watched.
  c.pixel_format = PIXFORMAT_RGB565;
  c.frame_size = FRAMESIZE_QVGA;
  c.jpeg_quality = 12;
  c.fb_count = 2;
  c.fb_location = CAMERA_FB_IN_PSRAM;
  c.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
    return false;
  }
  sensor_t *s = esp_camera_sensor_get();
  ESP_LOGI(TAG, "sensor PID 0x%02x, 320x240 RGB565", s ? s->id.PID : 0);
  if (s && CAM_ROTATE_180) {
    // Flip + mirror = 180 degree turn. Done in the sensor, so detection and the preview both get
    // an upright image at no CPU cost.
    s->set_vflip(s, 1);
    s->set_hmirror(s, 1);
  }
  return true;
}
