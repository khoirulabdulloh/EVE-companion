// Copy to secrets.h (git-ignored) and fill in. Without secrets.h these
// defaults are used: the board starts its own WiFi access point.
#pragma once

#define WIFI_SSID ""  // empty: start access point AP_SSID instead of joining a network
#define WIFI_PASS ""

#define AP_SSID "NOVA-Vision"
#define AP_PASS "nova-setup"  // at least 8 characters

// Dashboard login (HTTP basic auth). Change before using on a shared network.
#define DASH_USER "nova"
#define DASH_PASS "change-me"
