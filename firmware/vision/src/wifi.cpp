#include "wifi.h"

#include <cstring>

#include "config.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mdns.h"
#include "nvs.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

static const char *TAG = "wifi";

struct Net {
  std::string ssid, pass;
};

static std::vector<Net> s_nets;  // newest first; the secrets.h network, if any, joins at the end
static SemaphoreHandle_t s_lock;
static size_t s_current = 0;     // index being tried or in use
static bool s_sta = false;       // station mode (false = own access point)
static char s_ip[16] = "";

static void load() {
  nvs_handle_t h;
  if (nvs_open("wifi", NVS_READONLY, &h) == ESP_OK) {
    uint8_t n = 0;
    nvs_get_u8(h, "n", &n);
    for (int i = 0; i < n && i < WIFI_MAX; i++) {
      char key[4], ssid[33] = "", pass[64] = "";
      size_t len = sizeof(ssid);
      snprintf(key, sizeof(key), "s%d", i);
      if (nvs_get_str(h, key, ssid, &len) != ESP_OK) continue;
      len = sizeof(pass);
      snprintf(key, sizeof(key), "p%d", i);
      nvs_get_str(h, key, pass, &len);
      s_nets.push_back({ssid, pass});
    }
    nvs_close(h);
  }
}

static void save() {  // the list as it is, at most WIFI_MAX
  nvs_handle_t h;
  if (nvs_open("wifi", NVS_READWRITE, &h) != ESP_OK) return;
  uint8_t n = 0;
  for (const Net &net : s_nets) {
    if (n == WIFI_MAX) break;
    char key[4];
    snprintf(key, sizeof(key), "s%d", n);
    nvs_set_str(h, key, net.ssid.c_str());
    snprintf(key, sizeof(key), "p%d", n);
    nvs_set_str(h, key, net.pass.c_str());
    n++;
  }
  nvs_set_u8(h, "n", n);
  nvs_commit(h);
  nvs_close(h);
}

static void add_secrets_network() {
  if (strlen(WIFI_SSID) == 0) return;
  for (const Net &net : s_nets) {
    if (net.ssid == WIFI_SSID) return;
  }
  s_nets.push_back({WIFI_SSID, WIFI_PASS});
}

static void join_current() {  // call with s_lock held
  if (s_nets.empty()) return;
  if (s_current >= s_nets.size()) s_current = 0;
  wifi_config_t cfg = {};
  strncpy((char *)cfg.sta.ssid, s_nets[s_current].ssid.c_str(), sizeof(cfg.sta.ssid));
  strncpy((char *)cfg.sta.password, s_nets[s_current].pass.c_str(), sizeof(cfg.sta.password));
  esp_wifi_set_config(WIFI_IF_STA, &cfg);
  ESP_LOGI(TAG, "joining WiFi %s", s_nets[s_current].ssid.c_str());
  esp_wifi_connect();
}

static void on_wifi_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    join_current();
    xSemaphoreGive(s_lock);
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_ip[0] == 0) s_current++;  // never got an IP on this one: try the next saved network
    s_ip[0] = 0;
    ESP_LOGW(TAG, "WiFi disconnected, retrying");
    vTaskDelay(pdMS_TO_TICKS(500));
    join_current();
    xSemaphoreGive(s_lock);
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *e = (ip_event_got_ip_t *)data;
    snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&e->ip_info.ip));
    ESP_LOGI(TAG, "dashboard: http://%s/", s_ip);
  }
}

static void start_station() {
  esp_wifi_set_mode(WIFI_MODE_STA);
  s_sta = true;
}

void wifi_start() {
  s_lock = xSemaphoreCreateMutex();
  load();
  add_secrets_network();
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();
  esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, nullptr);
  if (!s_nets.empty()) {
    start_station();
  } else {
    wifi_config_t cfg = {};
    strncpy((char *)cfg.ap.ssid, AP_SSID, sizeof(cfg.ap.ssid));
    strncpy((char *)cfg.ap.password, AP_PASS, sizeof(cfg.ap.password));
    cfg.ap.ssid_len = strlen(AP_SSID);
    cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    cfg.ap.max_connection = 2;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_LOGI(TAG, "no WiFi saved: access point %s, dashboard: http://192.168.4.1/", AP_SSID);
  }
  ESP_ERROR_CHECK(esp_wifi_start());
  // No modem sleep: with it the AP holds every packet to this board until the next beacon (ping 150-370 ms),
  // which cut the camera preview to under 1 fps and slows the link to Main.
  esp_wifi_set_ps(WIFI_PS_NONE);
  // eve-vision.local, and the service Main looks for when the UART link is down.
  if (mdns_init() == ESP_OK) {
    mdns_hostname_set(MDNS_NAME);
    mdns_instance_name_set("EVE Vision");
    mdns_service_add(nullptr, "_evevision", "_tcp", WEB_PORT, nullptr, 0);
  }
}

bool wifi_add(const char *ssid, const char *pass) {
  const size_t ssid_len = strlen(ssid), pass_len = strlen(pass);
  if (!s_lock || ssid_len == 0 || ssid_len > 32 || pass_len > 63 || (pass_len > 0 && pass_len < 8)) return false;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (size_t i = 0; i < s_nets.size(); i++) {
    if (s_nets[i].ssid == ssid) {
      s_nets.erase(s_nets.begin() + i);
      break;
    }
  }
  s_nets.insert(s_nets.begin(), Net{ssid, pass});
  if (s_nets.size() > WIFI_MAX) s_nets.resize(WIFI_MAX);
  save();
  if (!s_sta) {
    // Running as access point: switch to the new network now. STA_START then joins it.
    s_current = 0;
    esp_wifi_stop();
    start_station();
    esp_wifi_start();
  } else if (s_ip[0] == 0) {
    s_current = 0;  // not connected: the next retry takes the new network
  }
  xSemaphoreGive(s_lock);
  ESP_LOGI(TAG, "saved WiFi %s", ssid);
  return true;
}

bool wifi_remove(const char *ssid) {
  if (!s_lock) return false;  // the link can deliver a command before wifi_start()
  xSemaphoreTake(s_lock, portMAX_DELAY);
  bool found = false;
  for (size_t i = 0; i < s_nets.size(); i++) {
    if (s_nets[i].ssid == ssid) {
      s_nets.erase(s_nets.begin() + i);
      found = true;
      break;
    }
  }
  if (found) save();
  xSemaphoreGive(s_lock);
  return found;  // the connection in use, if it was this one, stays up until it drops
}

std::vector<std::string> wifi_list() {
  std::vector<std::string> out;
  if (!s_lock) return out;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  for (const Net &net : s_nets) out.push_back(net.ssid);
  xSemaphoreGive(s_lock);
  return out;
}

std::string wifi_ip() { return s_ip; }

std::string wifi_ssid() {
  if (!s_lock) return "";
  xSemaphoreTake(s_lock, portMAX_DELAY);
  std::string s = (s_ip[0] && s_current < s_nets.size()) ? s_nets[s_current].ssid : "";
  xSemaphoreGive(s_lock);
  return s;
}
