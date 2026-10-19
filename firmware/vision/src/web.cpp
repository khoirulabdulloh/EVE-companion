#include "web.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "cJSON.h"
#include "config.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "faces.h"
#include "mbedtls/base64.h"
#include "stream.h"
#include "vision.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

static const char *TAG = "web";

extern const char dashboard_html_start[] asm("_binary_dashboard_html_start");
extern const char dashboard_html_end[] asm("_binary_dashboard_html_end");

static char s_auth[128];   // expected "Basic <base64(user:pass)>"
static char s_token[17];   // stream token, new on every boot

static bool authorized(httpd_req_t *req) {
  char got[128];
  if (httpd_req_get_hdr_value_str(req, "Authorization", got, sizeof(got)) == ESP_OK && strcmp(got, s_auth) == 0) {
    return true;
  }
  httpd_resp_set_status(req, "401 Unauthorized");
  httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"NOVA Vision\"");
  httpd_resp_send(req, "Login required", HTTPD_RESP_USE_STRLEN);
  return false;
}

// Reads a query parameter and URL-decodes it in place.
static bool query_param(httpd_req_t *req, const char *key, char *out, size_t len) {
  char query[128];
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) return false;
  if (httpd_query_key_value(query, key, out, len) != ESP_OK) return false;
  char *w = out;
  for (const char *r = out; *r; r++) {
    if (*r == '+') {
      *w++ = ' ';
    } else if (*r == '%' && r[1] && r[2]) {
      char hex[3] = {r[1], r[2], 0};
      *w++ = (char)strtol(hex, nullptr, 16);
      r += 2;
    } else {
      *w++ = *r;
    }
  }
  *w = 0;
  return true;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *json) {
  char *s = cJSON_PrintUnformatted(json);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_send(req, s, HTTPD_RESP_USE_STRLEN);
  cJSON_free(s);
  cJSON_Delete(json);
  return ESP_OK;
}

static esp_err_t send_result(httpd_req_t *req, bool ok, const char *msg) {
  cJSON *j = cJSON_CreateObject();
  cJSON_AddBoolToObject(j, "ok", ok);
  cJSON_AddStringToObject(j, "msg", msg);
  return send_json(req, j);
}

static esp_err_t index_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, dashboard_html_start, dashboard_html_end - dashboard_html_start - 1);
}

static esp_err_t status_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  VisionStatus v = vision_status();
  cJSON *j = cJSON_CreateObject();
  cJSON_AddBoolToObject(j, "present", v.present);
  cJSON_AddNumberToObject(j, "faces", v.count);
  cJSON_AddStringToObject(j, "id", v.name.c_str());
  cJSON_AddNumberToObject(j, "conf", v.similarity);
  cJSON_AddNumberToObject(j, "fps", v.fps);
  cJSON_AddBoolToObject(j, "stream", stream_enabled());
  cJSON_AddStringToObject(j, "token", s_token);
  cJSON_AddNumberToObject(j, "stream_port", STREAM_PORT);
  cJSON_AddStringToObject(j, "enroll", faces_enroll_message().c_str());
  cJSON_AddNumberToObject(j, "uptime", esp_timer_get_time() / 1000000);
  cJSON *people = cJSON_AddArrayToObject(j, "people");
  for (const auto &p : faces_list()) {
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "id", p.first.c_str());
    cJSON_AddNumberToObject(o, "samples", p.second);
    cJSON_AddItemToArray(people, o);
  }
  return send_json(req, j);
}

static esp_err_t enroll_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  char name[48] = "";
  query_param(req, "name", name, sizeof(name));
  if (!faces_request_enroll(name)) {
    return send_result(req, false, "Name must be 1-31 letters, digits, space, - or _");
  }
  return send_result(req, true, "Look at the camera");
}

static esp_err_t forget_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  char name[48] = "";
  query_param(req, "name", name, sizeof(name));
  int n = faces_forget(name);
  return send_result(req, n > 0, n > 0 ? "Deleted" : "No such person");
}

static esp_err_t forget_all_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  faces_forget_all();
  return send_result(req, true, "Everyone deleted");
}

static esp_err_t stream_toggle_handler(httpd_req_t *req) {
  if (!authorized(req)) return ESP_OK;
  char on[4] = "0";
  query_param(req, "on", on, sizeof(on));
  stream_set_enabled(strcmp(on, "1") == 0);
  return send_result(req, true, stream_enabled() ? "Preview on" : "Preview off");
}

// MJPEG on its own server: the loop blocks its server task for as long as
// the viewer stays connected. Browsers do not reuse port-80 basic auth on
// port 81, so the dashboard passes a per-boot token instead.
static esp_err_t mjpeg_handler(httpd_req_t *req) {
  char token[20] = "";
  if (!query_param(req, "t", token, sizeof(token)) || strcmp(token, s_token) != 0) {
    httpd_resp_set_status(req, "403 Forbidden");
    return httpd_resp_send(req, "Bad token", HTTPD_RESP_USE_STRLEN);
  }
  if (!stream_enabled()) {
    httpd_resp_set_status(req, "409 Conflict");
    return httpd_resp_send(req, "Preview is off", HTTPD_RESP_USE_STRLEN);
  }
  httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=frame");
  stream_client_add();
  uint8_t *buf = nullptr;
  size_t cap = 0;
  uint32_t seq = 0;
  esp_err_t err = ESP_OK;
  while (err == ESP_OK && stream_enabled()) {
    size_t len = stream_wait_frame(&buf, &cap, &seq, 1000);
    if (!len) continue;
    char head[80];
    int n = snprintf(head, sizeof(head), "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                     (unsigned)len);
    err = httpd_resp_send_chunk(req, head, n);
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, (const char *)buf, len);
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, "\r\n", 2);
  }
  stream_client_remove();
  free(buf);
  if (err == ESP_OK) httpd_resp_send_chunk(req, nullptr, 0);
  return ESP_OK;
}

static void add(httpd_handle_t h, const char *uri, httpd_method_t method, esp_err_t (*fn)(httpd_req_t *)) {
  httpd_uri_t u = {};
  u.uri = uri;
  u.method = method;
  u.handler = fn;
  httpd_register_uri_handler(h, &u);
}

void web_start() {
  char creds[64];
  snprintf(creds, sizeof(creds), "%s:%s", DASH_USER, DASH_PASS);
  size_t olen = 0;
  strcpy(s_auth, "Basic ");
  mbedtls_base64_encode((unsigned char *)s_auth + 6, sizeof(s_auth) - 6, &olen, (const unsigned char *)creds,
                        strlen(creds));
  snprintf(s_token, sizeof(s_token), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port = WEB_PORT;
  httpd_handle_t web = nullptr;
  if (httpd_start(&web, &cfg) != ESP_OK) {
    ESP_LOGE(TAG, "dashboard server failed to start");
    return;
  }
  add(web, "/", HTTP_GET, index_handler);
  add(web, "/api/status", HTTP_GET, status_handler);
  add(web, "/api/enroll", HTTP_POST, enroll_handler);
  add(web, "/api/forget", HTTP_POST, forget_handler);
  add(web, "/api/forget_all", HTTP_POST, forget_all_handler);
  add(web, "/api/stream", HTTP_POST, stream_toggle_handler);

  httpd_config_t scfg = HTTPD_DEFAULT_CONFIG();
  scfg.server_port = STREAM_PORT;
  scfg.ctrl_port = cfg.ctrl_port + 1;
  httpd_handle_t stream = nullptr;
  if (httpd_start(&stream, &scfg) != ESP_OK) {
    ESP_LOGE(TAG, "stream server failed to start");
    return;
  }
  add(stream, "/stream", HTTP_GET, mjpeg_handler);
  ESP_LOGI(TAG, "dashboard on port %d, preview on port %d", WEB_PORT, STREAM_PORT);
}
