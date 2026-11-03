#include "link.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "cJSON.h"
#include "config.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "faces.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "stream.h"
#include "version.h"
#include "vision.h"
#include "wifi.h"

static const char *TAG = "link";
static const uart_port_t PORT = UART_NUM_1;      // link to the Main board
static const uart_port_t USB_PORT = UART_NUM_0;  // USB-UART (CH343): same commands for a PC, logs share the line
static SemaphoreHandle_t s_tx_lock;
static httpd_handle_t s_ws_server = nullptr;  // WiFi link to Main (/link), one connection at a time
static int s_ws_fd = -1;                      // its socket, -1 = none; changed with s_tx_lock held

enum Chan { CH_USB, CH_MAIN, CH_WIFI };  // where a command came from, so the answer goes back there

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
  } else {
    const uart_port_t port = ch == CH_USB ? USB_PORT : PORT;
    uart_write_bytes(port, json, strlen(json));
    uart_write_bytes(port, "\n", 1);
  }
  xSemaphoreGive(s_tx_lock);
}

// Events and heartbeats go to Main on both links; Main ignores the WiFi copy while UART works.
static void send_line(const char *json) {
  send_to(CH_MAIN, json);
  send_to(CH_WIFI, json);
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
    // "ip" lets Main reach this board over WiFi later, should the UART link fail.
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"t\":\"hb\",\"up\":%lld,\"people\":%d,\"stream\":%s,\"ip\":\"%s\"}",
             esp_timer_get_time() / 1000000, (int)faces_list().size(), stream_enabled() ? "true" : "false",
             wifi_ip().c_str());
    send_line(buf);
    vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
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
  ESP_LOGI(TAG, "UART1 TX=%d RX=%d @ %d", LINK_TX_PIN, LINK_RX_PIN, LINK_BAUD);
}
