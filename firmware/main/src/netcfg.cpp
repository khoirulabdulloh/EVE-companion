#include "netcfg.h"

#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#if __has_include("secrets.h")
#include "secrets.h"
#endif

namespace netcfg {
namespace {
constexpr const char* kApName = "EVE-Setup";
#ifdef SETUP_AP_PASS
constexpr const char* kApPass = SETUP_AP_PASS;
#else
constexpr const char* kApPass = "eve-setup";  // 8+ characters; set SETUP_AP_PASS in secrets.h to change
#endif
constexpr uint32_t kConnectTimeoutMs = 30000;  // no WiFi after this long = open the setup page
constexpr uint32_t kSetupTimeoutMs = 600000;   // setup page untouched this long = restart and retry WiFi

Settings current;
bool setupMode = false;
uint32_t connectStartMs = 0;  // 0 = not waiting for WiFi
uint32_t setupStartMs = 0;
String networks;  // <option> list from the scan when setup started
WebServer server(80);
DNSServer dns;

String escape(const String& s) {
  String out;
  for (const char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

void scanNetworks() {
  networks = "";
  const int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty() || networks.indexOf(">" + escape(ssid) + "<") >= 0) continue;  // hidden or listed
    const bool enterprise = WiFi.encryptionType(i) == WIFI_AUTH_WPA2_ENTERPRISE;
    networks += "<option value=\"" + escape(ssid) + "\">" + escape(ssid) + "</option>";
    Serial.printf("setup: found \"%s\" (%d dBm%s)\n", ssid.c_str(), WiFi.RSSI(i), enterprise ? ", enterprise" : "");
  }
  WiFi.scanDelete();
}

void handleRoot() {
  setupStartMs = millis();
  String page = F(
      "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width'>"
      "<title>EVE setup</title><style>body{font-family:sans-serif;max-width:28em;margin:1em auto;padding:0 1em}"
      "label{display:block;margin-top:.8em}input{width:100%;padding:.4em;box-sizing:border-box}"
      "small{color:#666}button{margin-top:1.2em;padding:.6em 1.5em}</style></head><body><h2>EVE setup</h2>"
      "<form method=post action=/save><label>WiFi name (SSID)<input name=ssid list=nets required value=\"");
  page += escape(current.ssid);
  page += F("\"><datalist id=nets>");
  page += networks;
  page += F("</datalist></label><label>Username <small>only for Enterprise WiFi (office, campus); "
            "leave empty for home WiFi</small><input name=user autocomplete=off value=\"");
  page += escape(current.username);
  page += F("\"></label><label>Identity <small>Enterprise only, optional; empty = username</small>"
            "<input name=identity autocomplete=off value=\"");
  page += escape(current.identity);
  page += F("\"></label><label>Password <small>empty keeps the saved one</small>"
            "<input name=pass type=password autocomplete=off></label>"
            "<label>Backend PC address<input name=host required value=\"");
  page += escape(current.host);
  page += F("\"></label><label>Backend port<input name=port type=number min=1 max=65535 value=\"");
  page += current.port;
  page += F("\"></label><button>Save and restart</button></form></body></html>");
  server.send(200, "text/html", page);
}

void handleSave() {
  Settings next = current;
  next.ssid = server.arg("ssid");
  next.username = server.arg("user");
  next.identity = server.arg("identity");
  if (server.arg("pass").length() > 0) next.password = server.arg("pass");
  next.host = server.arg("host");
  next.port = server.arg("port").toInt();
  next.ssid.trim();
  next.username.trim();
  next.identity.trim();
  next.host.trim();
  if (next.ssid.isEmpty() || next.ssid.length() > 32 || next.host.isEmpty() || next.port == 0 ||
      next.password.length() > 63) {
    server.send(400, "text/plain", "Check the fields: SSID 1-32 characters, password up to 63, a backend address and port.");
    return;
  }
  Preferences prefs;
  prefs.begin("net", false);
  prefs.putString("ssid", next.ssid);
  prefs.putString("user", next.username);
  prefs.putString("identity", next.identity);
  prefs.putString("pass", next.password);
  prefs.putString("host", next.host);
  prefs.putUShort("port", next.port);
  prefs.end();
  server.send(200, "text/html",
              "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
              "<p>Saved. EVE restarts and joins the WiFi. If it cannot connect within 30 s, "
              "the EVE-Setup network comes back.</p>");
  Serial.printf("setup: saved WiFi \"%s\"%s, backend %s:%u, restarting\n", next.ssid.c_str(),
                next.username.isEmpty() ? "" : " (enterprise)", next.host.c_str(), next.port);
  delay(1000);
  ESP.restart();
}
}  // namespace

void begin() {
#ifdef WIFI_SSID
  current.ssid = WIFI_SSID;
  current.password = WIFI_PASS;
#endif
#ifdef WIFI_USER
  current.username = WIFI_USER;
#endif
#ifdef BACKEND_HOST
  current.host = BACKEND_HOST;
  current.port = BACKEND_PORT;
#endif
  Preferences prefs;
  if (prefs.begin("net", true)) {  // read-only; fails when nothing was ever saved
    if (prefs.isKey("ssid")) {
      current.ssid = prefs.getString("ssid");
      current.username = prefs.getString("user");
      current.identity = prefs.getString("identity");
      current.password = prefs.getString("pass");
      current.host = prefs.getString("host");
      current.port = prefs.getUShort("port", 8765);
    }
    prefs.end();
  }
}

const Settings& settings() { return current; }

bool configured() { return !current.ssid.isEmpty() && !current.host.isEmpty(); }

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // power save adds latency to every packet
  if (current.username.isEmpty()) {
    WiFi.begin(current.ssid.c_str(), current.password.c_str());
  } else {
    // PEAP without a CA certificate: the server certificate is not checked.
    const String& identity = current.identity.isEmpty() ? current.username : current.identity;
    WiFi.begin(current.ssid.c_str(), WPA2_AUTH_PEAP, identity.c_str(), current.username.c_str(),
               current.password.c_str());
  }
  connectStartMs = millis();
}

void startSetup() {
  if (setupMode) return;
  setupMode = true;
  connectStartMs = 0;
  Serial.println("setup: scanning WiFi networks");
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);  // the scan needs the station interface
  scanNetworks();
  WiFi.softAP(kApName, kApPass);
  dns.start(53, "*", WiFi.softAPIP());  // every name resolves to the robot, so any address opens the page
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);
  server.begin();
  setupStartMs = millis();
  Serial.printf("setup: join WiFi \"%s\" (password \"%s\") and open http://%s/\n", kApName, kApPass,
                WiFi.softAPIP().toString().c_str());
}

bool inSetup() { return setupMode; }

void loop() {
  if (setupMode) {
    dns.processNextRequest();
    server.handleClient();
    if (millis() - setupStartMs > kSetupTimeoutMs && WiFi.softAPgetStationNum() == 0) {
      Serial.println("setup: no one connected for 10 min, restarting to retry WiFi");
      ESP.restart();
    }
    return;
  }
  if (connectStartMs == 0) return;
  if (WiFi.status() == WL_CONNECTED) {
    connectStartMs = 0;
  } else if (millis() - connectStartMs > kConnectTimeoutMs) {
    Serial.printf("setup: WiFi \"%s\" not up after 30 s\n", current.ssid.c_str());
    startSetup();
  }
}
}  // namespace netcfg
