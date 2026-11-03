// Link to the Main board: one JSON object per line. Events only; no images ever go over this link.
// Protocol: firmware/vision/README.md. The same lines run over UART1 (115200 8N1) and over a TCP link
// this board opens to Main's link server (port 7070, mDNS _evelink._tcp). The old WebSocket at
// ws://<board>/link (used by Main 0.7.x and older) still works. Events and heartbeats go out on all of
// them; Main uses one.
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
