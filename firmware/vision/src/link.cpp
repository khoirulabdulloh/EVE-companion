#include "link.h"

#include <cstdio>
#include <cstring>

#include "cJSON.h"
#include "config.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "faces.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "stream.h"

static const char *TAG = "link";
static const uart_port_t PORT = UART_NUM_1;
static SemaphoreHandle_t s_tx_lock;

static void send_line(const char *json) {
  xSemaphoreTake(s_tx_lock, portMAX_DELAY);
  uart_write_bytes(PORT, json, strlen(json));
  uart_write_bytes(PORT, "\n", 1);
  xSemaphoreGive(s_tx_lock);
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

static void send_ack(const char *cmd, bool ok) {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"t\":\"ack\",\"cmd\":\"%s\",\"ok\":%s}", cmd, ok ? "true" : "false");
  send_line(buf);
}

static void handle_line(const char *line) {
  cJSON *msg = cJSON_Parse(line);
  const cJSON *cmd = msg ? cJSON_GetObjectItem(msg, "cmd") : nullptr;
  if (!cJSON_IsString(cmd)) {
    send_line("{\"t\":\"err\",\"msg\":\"bad json\"}");
    cJSON_Delete(msg);
    return;
  }
  const char *c = cmd->valuestring;
  const cJSON *id = cJSON_GetObjectItem(msg, "id");
  const char *name = cJSON_IsString(id) ? id->valuestring : "";

  if (strcmp(c, "ping") == 0) {
    send_line("{\"t\":\"pong\"}");
  } else if (strcmp(c, "enroll") == 0) {
    send_ack(c, faces_request_enroll(name));  // result follows as "enrolled"
  } else if (strcmp(c, "forget") == 0) {
    send_ack(c, faces_valid_name(name) && faces_forget(name) > 0);
  } else if (strcmp(c, "forget_all") == 0) {
    faces_forget_all();
    send_ack(c, true);
  } else if (strcmp(c, "stream") == 0) {
    stream_set_enabled(cJSON_IsTrue(cJSON_GetObjectItem(msg, "on")));
    send_ack(c, true);
  } else if (strcmp(c, "list") == 0) {
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "t", "people");
    cJSON *ids = cJSON_AddArrayToObject(out, "ids");
    for (const auto &p : faces_list()) cJSON_AddItemToArray(ids, cJSON_CreateString(p.first.c_str()));
    char *s = cJSON_PrintUnformatted(out);
    send_line(s);
    cJSON_free(s);
    cJSON_Delete(out);
  } else {
    send_line("{\"t\":\"err\",\"msg\":\"unknown cmd\"}");
  }
  cJSON_Delete(msg);
}

static void rx_task(void *) {
  char line[256];
  size_t len = 0;
  bool overflow = false;
  uint8_t ch;
  for (;;) {
    if (uart_read_bytes(PORT, &ch, 1, portMAX_DELAY) != 1) continue;
    if (ch == '\r') continue;
    if (ch == '\n') {
      line[len] = 0;
      if (overflow) {
        send_line("{\"t\":\"err\",\"msg\":\"line too long\"}");
      } else if (len > 0) {
        handle_line(line);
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
    char buf[96];
    snprintf(buf, sizeof(buf), "{\"t\":\"hb\",\"up\":%lld,\"people\":%d,\"stream\":%s}",
             esp_timer_get_time() / 1000000, (int)faces_list().size(), stream_enabled() ? "true" : "false");
    send_line(buf);
    vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
  }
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
  xTaskCreate(rx_task, "link_rx", 4096, nullptr, 4, nullptr);
  xTaskCreate(heartbeat_task, "link_hb", 3072, nullptr, 3, nullptr);
  ESP_LOGI(TAG, "UART1 TX=%d RX=%d @ %d", LINK_TX_PIN, LINK_RX_PIN, LINK_BAUD);
}
