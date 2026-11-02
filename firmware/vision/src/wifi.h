// WiFi for the Vision board: up to WIFI_MAX networks stored in NVS, sent by the Main board over the
// UART link (the web dashboard adds them on Main once; Main forwards them). With networks saved the board
// joins them in turn until one works; with none it opens its own access point AP_SSID (secrets.h).
// WiFi from secrets.h, when set, is used as one more network. Personal (password) networks only.
#pragma once

#include <string>
#include <vector>

constexpr int WIFI_MAX = 5;

void wifi_start();
bool wifi_add(const char *ssid, const char *pass);  // false = invalid; replaces the same SSID, newest first
bool wifi_remove(const char *ssid);
std::vector<std::string> wifi_list();  // saved SSIDs, newest first
std::string wifi_ip();                 // station IP, empty when not connected
std::string wifi_ssid();               // network in use, empty when not connected
