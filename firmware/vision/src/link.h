// UART link to the Main board: one JSON object per line, 115200 8N1.
// Events only; no images ever go over this link. Protocol: firmware/vision/README.md.
#pragma once

void link_init();

void link_send_face(const char *id, float conf, float x, float y);
void link_send_lost();
void link_send_enroll_result(const char *id, bool ok);
