// Link to the Main board: one JSON object per line. Events only; no images ever go over this link.
// Protocol: firmware/vision/README.md. The same lines run over UART1 (115200 8N1) and over a TCP link
// this board opens to Main's link server (port 7070, mDNS _evelink._tcp). Events and heartbeats go out
// on both; Main uses one.
#pragma once

void link_init();

void link_send_face(const char *id, float conf, float x, float y);
void link_send_lost();
void link_send_enroll_result(const char *id, bool ok, int count);
