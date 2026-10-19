// NOVA Vision board: camera, on-device face detection and recognition,
// local enrollment dashboard, events to the Main board over UART.
#include <cstring>

#include "camera.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "faces.h"
#include "link.h"
#include "nvs_flash.h"
#include "stream.h"
#include "usb_cam.h"
#include "vision.h"
#include "web.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

static const char *TAG = "main";

static void on_wifi_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    ESP_LOGW(TAG, "WiFi disconnected, retrying");
    esp_wifi_connect();
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *e = (ip_event_got_ip_t *)data;
    ESP_LOGI(TAG, "dashboard: http://" IPSTR "/", IP2STR(&e->ip_info.ip));
  }
}

static void wifi_start() {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  wifi_config_t cfg = {};

  if (strlen(WIFI_SSID) > 0) {
    esp_netif_create_default_wifi_sta();
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, nullptr);
    strncpy((char *)cfg.sta.ssid, WIFI_SSID, sizeof(cfg.sta.ssid));
    strncpy((char *)cfg.sta.password, WIFI_PASS, sizeof(cfg.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_LOGI(TAG, "joining WiFi %s", WIFI_SSID);
  } else {
    esp_netif_create_default_wifi_ap();
    strncpy((char *)cfg.ap.ssid, AP_SSID, sizeof(cfg.ap.ssid));
    strncpy((char *)cfg.ap.password, AP_PASS, sizeof(cfg.ap.password));
    cfg.ap.ssid_len = strlen(AP_SSID);
    cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    cfg.ap.max_connection = 2;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_LOGI(TAG, "access point %s, dashboard: http://192.168.4.1/", AP_SSID);
  }
  ESP_ERROR_CHECK(esp_wifi_start());
}

extern "C" void app_main() {
  ESP_LOGI(TAG, "NOVA Vision boot");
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
