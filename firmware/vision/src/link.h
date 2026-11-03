// Link to the Main board: one JSON object per line. Events only; no images ever go over this link.
// Protocol: firmware/vision/README.md. Two transports carry the same lines: UART1 (115200 8N1), and a
// WebSocket at ws://<board>/link that Main opens when the UART link is down (WiFi fallback). Events and
// heartbeats go out on both; Main uses one of them.
#pragma once

#include "esp_http_server.h"

void link_init();

void link_send_face(const char *id, float conf, float x, float y);
void link_send_lost();
void link_send_enroll_result(const char *id, bool ok);

// WiFi link, called by the dashboard server (web.cpp) for /link once the login was checked.
void link_wifi_open(httpd_handle_t server, int fd);
esp_err_t link_wifi_frame(httpd_req_t *req);
void link_wifi_closed(int fd);
