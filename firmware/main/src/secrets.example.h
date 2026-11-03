// Copy to secrets.h (git-ignored) and fill in. Never commit secrets.h.
// Optional: these are only first defaults. Settings saved from the WiFi setup page (serial key n,
// or the EVE-Setup network) are stored in flash and win over this file.
#pragma once

#define WIFI_SSID "your-wifi"
#define WIFI_PASS "your-password"
// #define WIFI_USER "your-username"     // only for WPA2-Enterprise (PEAP) networks
#define BACKEND_HOST "192.168.1.10"  // the PC running `python -m eve_backend`
#define BACKEND_PORT 8765
// #define SETUP_AP_PASS "eve-setup"     // password of the EVE-Setup network, 8+ characters
// Login of the Vision board dashboard, used for the Vision WiFi link when the UART link is down.
// Defaults admin/admin; set these when Vision's secrets.h has its own DASH_USER/DASH_PASS.
// #define VISION_USER "admin"
// #define VISION_PASS "admin"
