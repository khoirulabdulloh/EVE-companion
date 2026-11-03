// Copy to secrets.h (git-ignored) and fill in. Without secrets.h these
// defaults are used: the board starts its own WiFi access point.
#pragma once

#define WIFI_SSID ""  // empty: start access point AP_SSID instead of joining a network
#define WIFI_PASS ""

#define AP_SSID "EVE-Vision"
#define AP_PASS "eve-setup"  // at least 8 characters

// Dashboard login (HTTP basic auth). admin/admin is easy to guess: change it in secrets.h before
// using the dashboard on a shared network.
#define DASH_USER "admin"
#define DASH_PASS "admin"

// Token for the TCP link to Main (default "eve-link"); must match LINK_TOKEN in firmware/main/src/secrets.h.
// #define LINK_TOKEN "eve-link"
