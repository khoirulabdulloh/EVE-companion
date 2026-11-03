#include "link.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

#include "cJSON.h"
#include "config.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "faces.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "nvs.h"
#include "stream.h"
#include "version.h"
#include "vision.h"
#include "wifi.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef LINK_TOKEN
#define LINK_TOKEN "eve-link"  // must match LINK_TOKEN on Main
#endif

static const char *TAG = "link";
static const uart_port_t PORT = UART_NUM_1;      // link to the Main board
static const uart_port_t USB_PORT = UART_NUM_0;  // USB-UART (CH343): same commands for a PC, logs share the line
static SemaphoreHandle_t s_tx_lock;
static httpd_handle_t s_ws_server = nullptr;  // WiFi link to Main (/link), one connection at a time
static int s_ws_fd = -1;                      // its socket, -1 = none; changed with s_tx_lock held
static int s_tcp_fd = -1;  // TCP link to Main's link server, -1 = none; changed with s_tx_lock held
static int s_tcp_sessions = 0;           // sessions Main accepted since boot
static const char *s_tcp_last = "never";  // why the last session ended

static uint32_t nvs_ip(const char *key);
static bool set_manual_main_ip(const char *ip);

enum Chan { CH_USB, CH_MAIN, CH_WIFI, CH_TCP };  // where a command came from, so the answer goes back there

static void send_to(Chan ch, const char *json) {
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  if (ch == CH_WIFI) {
    if (s_ws_fd >= 0) {
      httpd_ws_frame_t f = {};
      f.final = true;
      f.type = HTTPD_WS_TYPE_TEXT;
      f.payload = (uint8_t *)json;
      f.len = strlen(json);
      if (httpd_ws_send_frame_async(s_ws_server, s_ws_fd, &f) != ESP_OK) s_ws_fd = -1;
    }
  } else if (ch == CH_TCP) {
    // A failed send closes nothing here: the TCP task sees the dead socket and reconnects.
    if (s_tcp_fd >= 0 && send(s_tcp_fd, json, strlen(json), 0) >= 0) send(s_tcp_fd, "\n", 1, 0);
  } else {
    const uart_port_t port = ch == CH_USB ? USB_PORT : PORT;
    uart_write_bytes(port, json, strlen(json));
    uart_write_bytes(port, "\n", 1);
  }
  xSemaphoreGive(s_tx_lock);
}

// Events and heartbeats go to Main on every link; Main ignores the WiFi copies while UART works.
static void send_line(const char *json) {
  send_to(CH_MAIN, json);
  send_to(CH_WIFI, json);
  send_to(CH_TCP, json);
}

// Names are restricted by faces_valid_name(), so they need no JSON escaping.
void link_send_face(const char *id, float conf, float x, float y) {
  char buf[128];
  snprintf(buf, sizeof(buf), "{\"t\":\"face\",\"id\":\"%s\",\"conf\":%.2f,\"x\":%.2f,\"y\":%.2f}", id, conf, x, y);
  send_line(buf);
}

void link_send_lost() { send_line("{\"t\":\"lost\"}"); }

void link_send_enroll_result(const char *id, bool ok) {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"t\":\"enrolled\",\"id\":\"%s\",\"ok\":%s}", id, ok ? "true" : "false");
  send_line(buf);
}

static void send_ack(Chan port, const char *cmd, bool ok) {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"t\":\"ack\",\"cmd\":\"%s\",\"ok\":%s}", cmd, ok ? "true" : "false");
  send_to(port, buf);
}

static void send_json(Chan port, cJSON *out) {
  char *s = cJSON_PrintUnformatted(out);
  send_to(port, s);
  cJSON_free(s);
  cJSON_Delete(out);
}

// Replies go back on the port the command came from.
static void handle_line(Chan from, const char *line) {
  cJSON *msg = cJSON_Parse(line);
  const cJSON *cmd = msg ? cJSON_GetObjectItem(msg, "cmd") : nullptr;
  if (!cJSON_IsString(cmd)) {
    send_to(from, "{\"t\":\"err\",\"msg\":\"bad json\"}");
    cJSON_Delete(msg);
    return;
  }
  const char *c = cmd->valuestring;
  const cJSON *id = cJSON_GetObjectItem(msg, "id");
  const char *name = cJSON_IsString(id) ? id->valuestring : "";

  if (strcmp(c, "ping") == 0) {
    send_to(from, "{\"t\":\"pong\"}");
  } else if (strcmp(c, "enroll") == 0) {
    send_ack(from, c, faces_request_enroll(name));  // result follows as "enrolled" on the Main link
  } else if (strcmp(c, "forget") == 0) {
    send_ack(from, c, faces_valid_name(name) && faces_forget(name) > 0);
  } else if (strcmp(c, "forget_all") == 0) {
    faces_forget_all();
    send_ack(from, c, true);
  } else if (strcmp(c, "stream") == 0) {
    stream_set_enabled(cJSON_IsTrue(cJSON_GetObjectItem(msg, "on")));
    send_ack(from, c, true);
  } else if (strcmp(c, "list") == 0) {
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "t", "people");
    cJSON *ids = cJSON_AddArrayToObject(out, "ids");
    for (const auto &p : faces_list()) cJSON_AddItemToArray(ids, cJSON_CreateString(p.first.c_str()));
    send_json(from, out);
  } else if (strcmp(c, "status") == 0) {
    VisionStatus v = vision_status();
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "t", "status");
    cJSON_AddStringToObject(out, "version", EVE_VISION_VERSION);
    cJSON_AddStringToObject(out, "slot", esp_ota_get_running_partition()->label);
    cJSON_AddBoolToObject(out, "present", v.present);
    cJSON_AddNumberToObject(out, "faces", v.count);
    cJSON_AddStringToObject(out, "id", v.name.c_str());
    cJSON_AddNumberToObject(out, "conf", v.similarity);
    cJSON_AddNumberToObject(out, "fps", v.fps);
    cJSON_AddBoolToObject(out, "stream", stream_enabled());
    cJSON_AddNumberToObject(out, "link_sessions", s_tcp_sessions);
    cJSON_AddStringToObject(out, "link_last", s_tcp_last);
    cJSON_AddBoolToObject(out, "main_ip_manual", nvs_ip("manual") != 0);
    cJSON_AddStringToObject(out, "enroll", faces_enroll_message().c_str());
    cJSON *people = cJSON_AddArrayToObject(out, "people");
    for (const auto &p : faces_list()) {
      cJSON *o = cJSON_CreateObject();
      cJSON_AddStringToObject(o, "id", p.first.c_str());
      cJSON_AddNumberToObject(o, "samples", p.second);
      cJSON_AddItemToArray(people, o);
    }
    send_json(from, out);
  } else if (strcmp(c, "wifi_add") == 0) {  // from Main; the password is never echoed back
    const cJSON *ssid = cJSON_GetObjectItem(msg, "ssid");
    const cJSON *pass = cJSON_GetObjectItem(msg, "pass");
    send_ack(from, c, cJSON_IsString(ssid) && wifi_add(ssid->valuestring, cJSON_IsString(pass) ? pass->valuestring : ""));
  } else if (strcmp(c, "wifi_remove") == 0) {
    const cJSON *ssid = cJSON_GetObjectItem(msg, "ssid");
    send_ack(from, c, cJSON_IsString(ssid) && wifi_remove(ssid->valuestring));
  } else if (strcmp(c, "main_ip") == 0) {  // Main's address for the TCP link; "" = find it by mDNS
    const cJSON *ip = cJSON_GetObjectItem(msg, "ip");
    send_ack(from, c, cJSON_IsString(ip) && set_manual_main_ip(ip->valuestring));
  } else if (strcmp(c, "wifi_list") == 0) {
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "t", "wifi");
    cJSON *ssids = cJSON_AddArrayToObject(out, "ssids");
    for (const auto &s : wifi_list()) cJSON_AddItemToArray(ssids, cJSON_CreateString(s.c_str()));
    cJSON_AddStringToObject(out, "ssid", wifi_ssid().c_str());
    cJSON_AddStringToObject(out, "ip", wifi_ip().c_str());
    send_json(from, out);
  } else {
    send_to(from, "{\"t\":\"err\",\"msg\":\"unknown cmd\"}");
  }
  cJSON_Delete(msg);
}

static void rx_task(void *arg) {
  const uart_port_t port = (uart_port_t)(intptr_t)arg;
  const Chan from = port == USB_PORT ? CH_USB : CH_MAIN;
  char line[256];
  size_t len = 0;
  bool overflow = false;
  uint8_t ch;
  for (;;) {
    if (uart_read_bytes(port, &ch, 1, portMAX_DELAY) != 1) continue;
    if (ch == '\r') continue;
    if (ch == '\n') {
      line[len] = 0;
      if (overflow) {
        send_to(from, "{\"t\":\"err\",\"msg\":\"line too long\"}");
      } else if (len > 0 && line[0] == '{') {  // ignore anything that is not a JSON command
        handle_line(from, line);
      }
      len = 0;
      overflow = false;
    } else if (len < sizeof(line) - 1) {
      line[len++] = (char)ch;
    } else {
      overflow = true;
    }
  }
}

static void heartbeat_task(void *) {
  for (;;) {
    // "ip": this board's WiFi address, shown in Main's status.
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"t\":\"hb\",\"up\":%lld,\"people\":%d,\"stream\":%s,\"ip\":\"%s\"}",
             esp_timer_get_time() / 1000000, (int)faces_list().size(), stream_enabled() ? "true" : "false",
             wifi_ip().c_str());
    send_line(buf);
    vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
  }
}

// ---- TCP link: this board is the client of Main's link server (Main 0.8.0+). Main's address: the one set
// by {"cmd":"main_ip"} (for networks that block mDNS), else the last good session's, else mDNS
// (_evelink._tcp, then eve.local). Both addresses are kept in NVS ("link": "manual", "ip").

static uint32_t nvs_ip(const char *key) {  // 0 = none
  nvs_handle_t h;
  uint32_t ip = 0;
  if (nvs_open("link", NVS_READONLY, &h) == ESP_OK) {
    nvs_get_u32(h, key, &ip);
    nvs_close(h);
  }
  return ip;
}

static void set_nvs_ip(const char *key, uint32_t ip) {
  nvs_handle_t h;
  if (nvs_ip(key) == ip || nvs_open("link", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u32(h, key, ip);
  nvs_commit(h);
  nvs_close(h);
}

static bool set_manual_main_ip(const char *ip) {  // "" clears it; takes effect on the next connect
  in_addr a = {};
  if (ip[0] && inet_aton(ip, &a) == 0) return false;
  set_nvs_ip("manual", ip[0] ? a.s_addr : 0);
  return true;
}

static uint32_t find_main_ip(uint16_t *port) {  // blocks up to about 4 s; 0 = not found
  uint32_t ip = 0;
  mdns_result_t *r = nullptr;
  if (mdns_query_ptr("_evelink", "_tcp", 2000, 1, &r) == ESP_OK && r) {
    for (mdns_ip_addr_t *a = r->addr; a && !ip; a = a->next) {
      if (a->addr.type == ESP_IPADDR_TYPE_V4) ip = a->addr.u_addr.ip4.addr;
    }
    if (r->port) *port = r->port;
    mdns_query_results_free(r);
  }
  esp_ip4_addr_t a = {};
  if (!ip && mdns_query_a(MAIN_MDNS_NAME, 2000, &a) == ESP_OK) ip = a.addr;
  return ip;
}

static int connect_to(uint32_t ip, uint16_t port) {  // socket, or -1 after about 2 s
  int s = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
  if (s < 0) return -1;
  sockaddr_in to = {};
  to.sin_family = AF_INET;
  to.sin_port = htons(port);
  to.sin_addr.s_addr = ip;
  fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
  if (connect(s, (sockaddr *)&to, sizeof(to)) != 0) {
    fd_set w;
    FD_ZERO(&w);
    FD_SET(s, &w);
    timeval tv = {2, 0};
    int err = 0;
    socklen_t len = sizeof(err);
    if (errno != EINPROGRESS || select(s + 1, nullptr, &w, nullptr, &tv) != 1 ||
        getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) {
      close(s);
      return -1;
    }
  }
  fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) & ~O_NONBLOCK);
  timeval tv = {1, 0};  // a stuck send (Main gone) gives up after 1 s instead of holding s_tx_lock
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  int one = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  return s;
}

// One session: hello with the token, then command lines from Main until it closes the socket or stays
// silent for LINK_DROP_MS (Main sends a heartbeat every second). True when Main accepted the hello.
static bool run_session(int s, uint32_t ip) {
  char buf[256];
  snprintf(buf, sizeof(buf), "{\"t\":\"hello\",\"board\":\"vision\",\"fw\":\"%s\",\"ip\":\"%s\",\"token\":\"%s\"}\n",
           EVE_VISION_VERSION, wifi_ip().c_str(), LINK_TOKEN);
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  const bool sent = send(s, buf, strlen(buf), 0) > 0;
  if (sent) s_tcp_fd = s;  // the hello goes first, then events and heartbeats go out here too
  xSemaphoreGive(s_tx_lock);
  bool accepted = false;
  int64_t last_rx = esp_timer_get_time();
  char line[256];
  size_t len = 0;
  s_tcp_last = sent ? "?" : "send failed";
  while (sent) {
    const int n = recv(s, buf, sizeof(buf), 0);
    const int64_t now = esp_timer_get_time();
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
      s_tcp_last = !accepted ? "refused (token?)" : n == 0 ? "closed by Main" : "socket error";
      break;
    }
    if (n < 0) {
      if (now - last_rx > LINK_DROP_MS * 1000LL) {
        s_tcp_last = "no data from Main for 5 s";
        break;
      }
      continue;
    }
    last_rx = now;
    for (int i = 0; i < n; i++) {
      const char ch = buf[i];
      if (ch == '\r') continue;
      if (ch != '\n') {
        if (len < sizeof(line) - 1) line[len++] = ch;
        continue;
      }
      line[len] = 0;
      len = 0;
      if (strstr(line, "\"t\":\"hello\"")) {
        accepted = true;
        s_tcp_sessions++;
        set_nvs_ip("ip", ip);
        ESP_LOGI(TAG, "TCP link to Main up (" IPSTR ")", IP2STR((esp_ip4_addr_t *)&ip));
      } else if (line[0] == '{' && !strstr(line, "\"t\":\"hb\"")) {  // Main's heartbeat only keeps it alive
        handle_line(CH_TCP, line);
      }
    }
  }
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  s_tcp_fd = -1;
  xSemaphoreGive(s_tx_lock);
  close(s);
  return accepted;
}

// Connects to Main and keeps reconnecting: 1 s after a good session, then doubling up to 16 s.
static void tcp_task(void *) {
  uint32_t backoff_ms = 1000;
  for (;;) {
    if (!wifi_ip().empty()) {
      uint16_t port = MAIN_LINK_PORT;
      const uint32_t manual = nvs_ip("manual");
      uint32_t ip = manual ? manual : nvs_ip("ip");
      int s = ip ? connect_to(ip, port) : -1;
      if (s < 0 && !manual) {  // cached address gone or never known: ask mDNS
        ip = find_main_ip(&port);
        s = ip ? connect_to(ip, port) : -1;
      }
      if (s >= 0) {
        if (run_session(s, ip)) backoff_ms = 1000;
        ESP_LOGW(TAG, "TCP link to Main closed (%s), reconnecting", s_tcp_last);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(backoff_ms));
    if (backoff_ms < 16000) backoff_ms *= 2;
  }
}

void link_wifi_open(httpd_handle_t server, int fd) {
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  s_ws_server = server;
  s_ws_fd = fd;  // a new Main connection replaces an old one
  xSemaphoreGive(s_tx_lock);
  ESP_LOGI(TAG, "Main connected over WiFi (socket %d)", fd);
}

void link_wifi_closed(int fd) {
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  const bool was = s_ws_fd == fd;
  if (was) s_ws_fd = -1;
  xSemaphoreGive(s_tx_lock);
  if (was) ESP_LOGI(TAG, "Main left the WiFi link");
}

// One WebSocket message from Main: one or more command lines.
esp_err_t link_wifi_frame(httpd_req_t *req) {
  httpd_ws_frame_t f = {};
  if (httpd_ws_recv_frame(req, &f, 0) != ESP_OK || f.len > 1024) return ESP_FAIL;  // ESP_FAIL closes it
  char *buf = (char *)malloc(f.len + 1);
  if (!buf) return ESP_FAIL;
  f.payload = (uint8_t *)buf;
  if (f.len && httpd_ws_recv_frame(req, &f, f.len) != ESP_OK) {
    free(buf);
    return ESP_FAIL;
  }
  buf[f.len] = 0;
  if (f.type == HTTPD_WS_TYPE_TEXT) {
    char *save = nullptr;
    for (char *line = strtok_r(buf, "\r\n", &save); line; line = strtok_r(nullptr, "\r\n", &save)) {
      if (strlen(line) >= 256) {
        send_to(CH_WIFI, "{\"t\":\"err\",\"msg\":\"line too long\"}");
      } else if (line[0] == '{') {
        handle_line(CH_WIFI, line);
      }
    }
  }
  free(buf);
  return ESP_OK;
}

void link_init() {
  s_tx_lock = xSemaphoreCreateMutex();
  uart_config_t cfg = {};
  cfg.baud_rate = LINK_BAUD;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  ESP_ERROR_CHECK(uart_driver_install(PORT, 1024, 1024, 0, nullptr, 0));
  ESP_ERROR_CHECK(uart_param_config(PORT, &cfg));
  ESP_ERROR_CHECK(uart_set_pin(PORT, LINK_TX_PIN, LINK_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
  xTaskCreate(rx_task, "link_rx", 4096, (void *)(intptr_t)PORT, 4, nullptr);
  // Commands from a PC on the USB-UART port. Logs keep using the console on
  // the same pins; a driver on UART0 only adds the receive side.
  ESP_ERROR_CHECK(uart_driver_install(USB_PORT, 1024, 1024, 0, nullptr, 0));
  xTaskCreate(rx_task, "usb_rx", 4096, (void *)(intptr_t)USB_PORT, 4, nullptr);
  xTaskCreate(heartbeat_task, "link_hb", 3072, nullptr, 3, nullptr);
  xTaskCreate(tcp_task, "link_tcp", 4096, nullptr, 3, nullptr);
  ESP_LOGI(TAG, "UART1 TX=%d RX=%d @ %d", LINK_TX_PIN, LINK_RX_PIN, LINK_BAUD);
}
