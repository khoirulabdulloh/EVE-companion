#pragma once

// Bump on every firmware change that gets flashed (MAJOR.MINOR.PATCH); shown at boot and in the
// {"cmd":"status"} answer. The dashboard's Flash page reads it from the boot line text in firmware.bin.
#define EVE_VISION_VERSION "0.5.0"
