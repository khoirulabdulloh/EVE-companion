// Network settings (WiFi + backend address) stored in flash, and a setup page to change them.
// Settings saved from the page win over secrets.h, which only gives the first defaults.
// Setup mode: the robot opens its own access point "EVE-Setup" and serves a form at
// http://192.168.4.1/ (any address opens it). It starts when nothing is configured, when WiFi does not
// come up within 30 s, on serial key n, or by holding touch pad 2 for 5 s.
// WiFi can be WPA2/WPA3-Personal (password only) or WPA2-Enterprise PEAP (username + password).
#pragma once

#include <Arduino.h>

namespace netcfg {
struct Settings {
  String ssid;
  String username;  // empty = Personal (password only); set = Enterprise (PEAP)
  String identity;  // Enterprise outer identity; empty = same as username
  String password;
  String host;      // backend PC
  uint16_t port = 8765;
};

void begin();        // loads the settings
const Settings& settings();
bool configured();   // an SSID and a backend host are set
void connectWifi();  // starts connecting with the stored settings
void startSetup();   // opens the access point and the setup page
bool inSetup();
void loop();         // call every loop iteration: setup page, WiFi timeout
}  // namespace netcfg
