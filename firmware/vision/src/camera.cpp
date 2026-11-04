#include "camera.h"

#include "config.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "camera";
static int s_rotation = -1;  // -1 = not loaded from NVS yet
static uint16_t *s_rot_buf = nullptr;
static camera_fb_t s_rot_fb;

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
  // Read the rotation from NVS now: the camera task may run with its stack in PSRAM, and any flash
  // access from such a task (an NVS read too) crashes.
  camera_rotation();
  return true;
}

int camera_rotation() {
  if (s_rotation < 0) {
    s_rotation = CAM_ROTATE_DEFAULT;
    nvs_handle_t h;
    if (nvs_open("cam", NVS_READONLY, &h) == ESP_OK) {
      uint16_t deg;
      if (nvs_get_u16(h, "rot", &deg) == ESP_OK) s_rotation = deg;
      nvs_close(h);
    }
  }
  return s_rotation;
}

bool camera_set_rotation(int deg) {
  if (deg != 0 && deg != 90 && deg != 180 && deg != 270) return false;
  s_rotation = deg;
  nvs_handle_t h;
  if (nvs_open("cam", NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_u16(h, "rot", (uint16_t)deg);
    nvs_commit(h);
    nvs_close(h);
  }
  ESP_LOGI(TAG, "rotation %d degrees clockwise", deg);
  return true;
}

const camera_fb_t *camera_rotate(const camera_fb_t *fb) {
  const int deg = camera_rotation();
  const int w = fb->width, h = fb->height;
  if (deg == 0 || fb->format != PIXFORMAT_RGB565) return fb;
  if (!s_rot_buf) s_rot_buf = (uint16_t *)heap_caps_malloc((size_t)w * h * 2, MALLOC_CAP_SPIRAM);
  if (!s_rot_buf) return fb;
  const uint16_t *src = (const uint16_t *)fb->buf;
  uint16_t *dst = s_rot_buf;
  // Pixels are copied as 16-bit words, so the byte order of RGB565 does not matter.
  for (int y = 0; y < h; y++) {
    const uint16_t *row = src + y * w;
    if (deg == 90) {
      for (int x = 0; x < w; x++) dst[x * h + (h - 1 - y)] = row[x];
    } else if (deg == 270) {
      for (int x = 0; x < w; x++) dst[(w - 1 - x) * h + y] = row[x];
    } else {
      for (int x = 0; x < w; x++) dst[(h - 1 - y) * w + (w - 1 - x)] = row[x];
    }
  }
  s_rot_fb = *fb;
  s_rot_fb.buf = (uint8_t *)s_rot_buf;
  if (deg != 180) {
    s_rot_fb.width = h;
    s_rot_fb.height = w;
  }
  return &s_rot_fb;
}
