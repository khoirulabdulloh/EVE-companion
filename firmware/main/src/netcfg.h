// Network settings stored in flash: up to kMaxNetworks WiFi networks and a fallback backend address,
// plus a setup page to add a network. secrets.h only gives the first defaults.
// WiFi: EVE scans and joins the strongest saved network in range, then tries the other saved ones in turn
// (15 s each). Each network is entered once; EVE then joins it by itself whenever it is back in range.
// Networks are added from the web dashboard over USB serial (#wifi add, see main.cpp) or from the setup page.
// Setup mode: the robot opens its own access point "EVE-Setup" and serves a form at
// http://192.168.4.1/ (any address opens it). It starts when nothing is saved, when no saved WiFi comes
// up, on serial key n, or by holding touch pad 2 for 5 s.
// WiFi can be WPA2/WPA3-Personal (password only) or WPA2-Enterprise PEAP (username + password).
// Backend: found on the WiFi by mDNS (service _eve._tcp, announced by `python -m eve_backend`), so no IP
// has to be typed. The saved backend address is only the fallback for networks that block mDNS.
#pragma once

#include <Arduino.h>

namespace netcfg {
constexpr int kMaxNetworks = 5;

struct Network {
  String ssid;
  String username;  // empty = Personal (password only); set = Enterprise (PEAP)
  String identity;  // Enterprise outer identity; empty = same as username
  String password;
};

struct Settings {
  Network networks[kMaxNetworks];  // most recently added first
  int count = 0;
  String host;  // fallback backend address; empty = mDNS only
  uint16_t port = 8765;
};

void begin();        // loads the settings
const Settings& settings();
bool configured();   // at least one WiFi network is saved
void connectWifi();  // scans, then starts joining the best saved network
void startSetup();   // opens the access point and the setup page
bool inSetup();
void loop();         // call every loop iteration: setup page, trying the next network
String connectedSsid();  // empty when not connected

// Backend address: asks mDNS first (blocks up to about 3 s), then falls back to the saved address.
// Returns false when neither is known. viaMdns tells which one it was.
bool findBackend(String& host, uint16_t& port, bool& viaMdns);
// Announces a service of this robot (eve.local) by mDNS, e.g. advertise("evelink", "tcp", 7070).
void advertise(const char* service, const char* proto, uint16_t port);

// Changes are stored at once. A new network is used on the next connect.
// addNetwork replaces a saved network with the same SSID; when the list is full the oldest is dropped.
// An empty password with an SSID that is already saved keeps the saved password.
bool addNetwork(Network net);  // false = invalid (SSID 1-32 characters, password up to 63)
bool removeNetwork(const String& ssid);
bool setBackend(String host, uint16_t port);  // empty host = rely on mDNS only

// Answers for the web dashboard (one JSON line each, see main.cpp): "@scan [...]" and "@net {...}".
void printScan();
void printStatus();  // never includes passwords
}  // namespace netcfg
