// Vision board settings. Pin source of truth: hardware/pinout.md.
#pragma once

// Camera (OV2640/OV3660 on the Freenove board). Fixed by the board; taken from
// Freenove's camera_pins.h, model CAMERA_MODEL_ESP32S3_EYE.
#define CAM_PIN_XCLK 15
#define CAM_PIN_SIOD 4
#define CAM_PIN_SIOC 5
#define CAM_PIN_D7 16  // Y9
#define CAM_PIN_D6 17  // Y8
#define CAM_PIN_D5 18  // Y7
#define CAM_PIN_D4 12  // Y6
#define CAM_PIN_D3 10  // Y5
#define CAM_PIN_D2 8   // Y4
#define CAM_PIN_D1 9   // Y3
#define CAM_PIN_D0 11  // Y2
#define CAM_PIN_VSYNC 6
#define CAM_PIN_HREF 7
#define CAM_PIN_PCLK 13
// The camera is mounted upside down on the user's board (image was upside down, 2026-10-26).
// Face detection expects upright faces.
#define CAM_ROTATE_180 1
// Extra turn clockwise in software (0, 90, 180 or 270), on top of the sensor flip above, before face
// detection. Changeable with {"cmd":"rotate","deg":90} (kept in NVS); this is the default.
// User request 2026-11-04: picture 90 degrees clockwise.
#define CAM_ROTATE_DEFAULT 90

// microSD slot (fixed by the board, Freenove SDMMC example), used in 1-bit mode for the face store.
// No clash with the camera or the link pins.
#define SD_PIN_CMD 38
#define SD_PIN_CLK 39
#define SD_PIN_D0 40

// Link to the Main board (UART1). Cross-wired: Vision TX -> Main RX (GPIO 40),
// Vision RX <- Main TX (GPIO 41).
#define LINK_TX_PIN 42
#define LINK_RX_PIN 41
#define LINK_BAUD 115200

// Face recognition tuning. Cosine similarity, 0..1; raise to cut false accepts.
#define FACE_MATCH_THRESHOLD 0.55f
#define RECOGNIZE_INTERVAL_MS 1000  // re-check identity while a face stays in view
#define FACE_EVENT_INTERVAL_MS 200  // "face" events to Main, for head tracking
#define FACE_LOST_MS 1000           // no face this long -> "lost" event
#define HEARTBEAT_MS 1000

#define WEB_PORT 80
#define STREAM_PORT 81
#define MDNS_NAME "eve-vision"  // eve-vision.local, plus the _evevision._tcp service
// TCP link to Main's link server: found by mDNS service _evelink._tcp, else MAIN_MDNS_NAME.local.
#define MAIN_MDNS_NAME "eve"
#define MAIN_LINK_PORT 7070
#define LINK_DROP_MS 5000  // nothing from Main this long: close and reconnect
#define LINK_TARGET_MS 60000  // Main's link_target (UART) counts this long; after that mDNS again
