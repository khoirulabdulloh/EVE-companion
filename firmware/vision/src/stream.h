// Shared JPEG preview for the WiFi stream and the USB webcam.
// Off by default: video only leaves the board while the preview is switched on.
#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_camera.h"

void stream_init();
bool stream_enabled();
void stream_set_enabled(bool on);

void stream_client_add();
void stream_client_remove();
void stream_set_uvc_active(bool active);

// True when the preview is on and someone (browser or USB host) is watching.
bool stream_wanted();

// Encodes the frame to JPEG and makes it the latest preview frame.
void stream_publish(const camera_fb_t *fb);

// Waits up to timeout_ms for a frame newer than *seq, copies it into *buf
// (grown in PSRAM as needed) and returns its length, or 0 on timeout.
size_t stream_wait_frame(uint8_t **buf, size_t *cap, uint32_t *seq, int timeout_ms);
