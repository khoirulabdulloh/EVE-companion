#include "usb_cam.h"

#include <sys/time.h>

#include "camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "stream.h"
#include "usb_device_uvc.h"

static const char *TAG = "usb_cam";
static const size_t UVC_BUF_SIZE = 64 * 1024;  // a 320x240 JPEG is ~10-20 KB

static uvc_fb_t s_fb;
static uint8_t *s_buf;
static size_t s_cap;
static uint32_t s_seq;

static esp_err_t on_start(uvc_format_t format, int width, int height, int rate, void *) {
  ESP_LOGI(TAG, "host opened webcam %dx%d @ %d fps", width, height, rate);
  stream_set_uvc_active(true);
  return ESP_OK;
}

static void on_stop(void *) {
  ESP_LOGI(TAG, "host closed webcam");
  stream_set_uvc_active(false);
}

// The UVC component treats NULL as an error and retries at once, so block
// here until a preview frame exists.
static uvc_fb_t *on_fb_get(void *) {
  size_t len = 0;
  while (!len) len = stream_wait_frame(&s_buf, &s_cap, &s_seq, 1000);
  s_fb.buf = s_buf;
  s_fb.len = len;
  const bool portrait = camera_rotation() == 90 || camera_rotation() == 270;  // UVC still announces 320x240
  s_fb.width = portrait ? 240 : 320;
  s_fb.height = portrait ? 320 : 240;
  s_fb.format = UVC_FORMAT_JPEG;
  gettimeofday(&s_fb.timestamp, nullptr);
  return &s_fb;
}

static void on_fb_return(uvc_fb_t *, void *) {}

void usb_cam_start() {
  uvc_device_config_t cfg = {};
  cfg.uvc_buffer = (uint8_t *)heap_caps_malloc(UVC_BUF_SIZE, MALLOC_CAP_SPIRAM);
  cfg.uvc_buffer_size = UVC_BUF_SIZE;
  cfg.start_cb = on_start;
  cfg.fb_get_cb = on_fb_get;
  cfg.fb_return_cb = on_fb_return;
  cfg.stop_cb = on_stop;
  if (!cfg.uvc_buffer || uvc_device_config(0, &cfg) != ESP_OK || uvc_device_init() != ESP_OK) {
    ESP_LOGE(TAG, "USB webcam init failed");
    return;
  }
  ESP_LOGI(TAG, "USB webcam ready on the USB-OTG port");
}
