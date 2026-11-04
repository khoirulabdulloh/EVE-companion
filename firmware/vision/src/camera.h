#pragma once

#include "esp_camera.h"

// Starts the camera: RGB565, 320x240, frame buffers in PSRAM.
bool camera_init();

// Software rotation clockwise: 0, 90, 180 or 270 (CAM_ROTATE_DEFAULT until set; kept in NVS).
int camera_rotation();
bool camera_set_rotation(int deg);  // false = not one of the four
// The frame turned by camera_rotation() into a buffer of its own (90/270: 240x320). Returns fb itself when
// the rotation is 0. The result stays valid until the next call; fb must still be returned as usual.
const camera_fb_t *camera_rotate(const camera_fb_t *fb);
