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
// Token Vision sends to log in to Main's TCP link (port 7070). Default "eve-link"; when you change it,
// set the same LINK_TOKEN in firmware/vision/src/secrets.h.
// #define LINK_TOKEN "eve-link"
