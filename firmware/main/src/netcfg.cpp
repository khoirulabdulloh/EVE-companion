#include "netcfg.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "console.h"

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
constexpr uint32_t kTryMs = 15000;           // per saved network; none up after all = open the setup page
constexpr uint32_t kSetupTimeoutMs = 600000;  // setup page untouched this long = restart and retry WiFi
constexpr const char* kMdnsName = "eve";      // the robot answers as eve.local

Settings current;
bool setupMode = false;
uint32_t connectStartMs = 0;  // 0 = not waiting for WiFi
uint32_t setupStartMs = 0;
int order[kMaxNetworks];      // saved networks in the order they are tried
int orderCount = 0;
int attempt = 0;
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

int indexOf(const String& ssid) {
  for (int i = 0; i < current.count; i++) {
    if (current.networks[i].ssid == ssid) return i;
  }
  return -1;
}

void store() {
  Preferences prefs;
  prefs.begin("net", false);
  prefs.putUChar("count", current.count);
  for (int i = 0; i < kMaxNetworks; i++) {
    const Network empty;
    const Network& n = i < current.count ? current.networks[i] : empty;
    const String k = String(i);
    prefs.putString(("s" + k).c_str(), n.ssid);
    prefs.putString(("u" + k).c_str(), n.username);
    prefs.putString(("i" + k).c_str(), n.identity);
    prefs.putString(("p" + k).c_str(), n.password);
  }
  prefs.putString("host", current.host);
  prefs.putUShort("port", current.port);
  prefs.end();
}

void beginAttempt() {
  const Network& n = current.networks[order[attempt]];
  Console.printf("wifi: joining \"%s\" (%d of %d)\n", n.ssid.c_str(), attempt + 1, orderCount);
  WiFi.disconnect();
  if (n.username.isEmpty()) {
    WiFi.begin(n.ssid.c_str(), n.password.c_str());
  } else {
    // PEAP without a CA certificate: the server certificate is not checked.
    const String& identity = n.identity.isEmpty() ? n.username : n.identity;
    WiFi.begin(n.ssid.c_str(), WPA2_AUTH_PEAP, identity.c_str(), n.username.c_str(), n.password.c_str());
  }
  connectStartMs = millis();
}

void scanNetworks() {
  networks = "";
  const int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty() || networks.indexOf(">" + escape(ssid) + "<") >= 0) continue;  // hidden or listed
    const bool enterprise = WiFi.encryptionType(i) == WIFI_AUTH_WPA2_ENTERPRISE;
    networks += "<option value=\"" + escape(ssid) + "\">" + escape(ssid) + "</option>";
    Console.printf("setup: found \"%s\" (%d dBm%s)\n", ssid.c_str(), WiFi.RSSI(i), enterprise ? ", enterprise" : "");
  }
  WiFi.scanDelete();
}

void handleRoot() {
  setupStartMs = millis();
  const Network empty;
  const Network& first = current.count > 0 ? current.networks[0] : empty;
  String page = F(
      "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width'>"
      "<title>EVE setup</title><style>body{font-family:sans-serif;max-width:28em;margin:1em auto;padding:0 1em}"
      "label{display:block;margin-top:.8em}input{width:100%;padding:.4em;box-sizing:border-box}"
      "small{color:#666}button{margin-top:1.2em;padding:.6em 1.5em}</style></head><body><h2>EVE setup</h2>"
      "<p><small>EVE remembers up to 5 networks; saving here adds this one.</small></p>"
      "<form method=post action=/save><label>WiFi name (SSID)<input name=ssid list=nets required value=\"");
  page += escape(first.ssid);
  page += F("\"><datalist id=nets>");
  page += networks;
  page += F("</datalist></label><label>Username <small>only for Enterprise WiFi (office, campus); "
            "leave empty for home WiFi</small><input name=user autocomplete=off value=\"");
  page += escape(first.username);
  page += F("\"></label><label>Identity <small>Enterprise only, optional; empty = username</small>"
            "<input name=identity autocomplete=off value=\"");
  page += escape(first.identity);
  page += F("\"></label><label>Password <small>empty keeps the saved one</small>"
            "<input name=pass type=password autocomplete=off></label>"
            "<label>Backend PC address <small>optional: EVE finds the backend by itself (mDNS); "
            "only needed where that is blocked</small><input name=host value=\"");
  page += escape(current.host);
  page += F("\"></label><label>Backend port<input name=port type=number min=1 max=65535 value=\"");
  page += current.port;
  page += F("\"></label><button>Save and restart</button></form></body></html>");
  server.send(200, "text/html", page);
}

void handleSave() {
  Network next;
  next.ssid = server.arg("ssid");
  next.username = server.arg("user");
  next.identity = server.arg("identity");
  next.password = server.arg("pass");
  const String host = server.arg("host");
  const long port = server.arg("port").toInt();
  if (port < 1 || port > 65535 || !addNetwork(next) || !setBackend(host, port)) {
    server.send(400, "text/plain", "Check the fields: SSID 1-32 characters, password up to 63, port 1-65535.");
    return;
  }
  server.send(200, "text/html",
              "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
              "<p>Saved. EVE restarts and joins the WiFi. If it cannot connect, "
              "the EVE-Setup network comes back.</p>");
  Console.printf("setup: saved WiFi \"%s\"%s, backend %s:%u, restarting\n", next.ssid.c_str(),
                next.username.isEmpty() ? "" : " (enterprise)", current.host.isEmpty() ? "(mDNS)" : current.host.c_str(),
                current.port);
  delay(1000);
  ESP.restart();
}
}  // namespace

void begin() {
#ifdef WIFI_SSID
  if (strlen(WIFI_SSID) > 0) {
    current.networks[0].ssid = WIFI_SSID;
    current.networks[0].password = WIFI_PASS;
#ifdef WIFI_USER
    current.networks[0].username = WIFI_USER;
#endif
    current.count = 1;
  }
#endif
#ifdef BACKEND_HOST
  current.host = BACKEND_HOST;
  current.port = BACKEND_PORT;
#endif
  Preferences prefs;
  if (prefs.begin("net", true)) {  // read-only; fails when nothing was ever saved
    if (prefs.isKey("count")) {
      current.count = min<int>(prefs.getUChar("count", 0), kMaxNetworks);
      for (int i = 0; i < current.count; i++) {
        const String k = String(i);
        current.networks[i].ssid = prefs.getString(("s" + k).c_str());
        current.networks[i].username = prefs.getString(("u" + k).c_str());
        current.networks[i].identity = prefs.getString(("i" + k).c_str());
        current.networks[i].password = prefs.getString(("p" + k).c_str());
      }
    } else if (prefs.isKey("ssid")) {  // settings from before the network list: one network
      current.networks[0].ssid = prefs.getString("ssid");
      current.networks[0].username = prefs.getString("user");
      current.networks[0].identity = prefs.getString("identity");
      current.networks[0].password = prefs.getString("pass");
      current.count = current.networks[0].ssid.isEmpty() ? 0 : 1;
    }
    if (prefs.isKey("host")) current.host = prefs.getString("host");
    current.port = prefs.getUShort("port", current.port);
    prefs.end();
  }
}

const Settings& settings() { return current; }

bool configured() { return current.count > 0; }

void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // power save adds latency to every packet
  // Saved networks in range first, strongest first (the scan is sorted by signal), then the rest
  // (hidden networks do not show up in a scan).
  orderCount = 0;
  bool used[kMaxNetworks] = {};
  const int found = WiFi.scanNetworks();
  for (int i = 0; i < found; i++) {
    const int k = indexOf(WiFi.SSID(i));
    if (k >= 0 && !used[k]) {
      used[k] = true;
      order[orderCount++] = k;
    }
  }
  WiFi.scanDelete();
  for (int k = 0; k < current.count; k++) {
    if (!used[k]) order[orderCount++] = k;
  }
  attempt = 0;
  if (orderCount > 0) beginAttempt();
}

void startSetup() {
  if (setupMode) return;
  setupMode = true;
  connectStartMs = 0;
  Console.println("setup: scanning WiFi networks");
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
  Console.printf("setup: join WiFi \"%s\" (password \"%s\") and open http://%s/\n", kApName, kApPass,
                WiFi.softAPIP().toString().c_str());
}

bool inSetup() { return setupMode; }

void loop() {
  if (setupMode) {
    dns.processNextRequest();
    server.handleClient();
    if (millis() - setupStartMs > kSetupTimeoutMs && WiFi.softAPgetStationNum() == 0) {
      Console.println("setup: no one connected for 10 min, restarting to retry WiFi");
      ESP.restart();
    }
    return;
  }
  if (connectStartMs == 0) return;
  if (WiFi.status() == WL_CONNECTED) {
    connectStartMs = 0;
    Console.printf("wifi: connected to \"%s\", IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  } else if (millis() - connectStartMs > kTryMs) {
    if (++attempt < orderCount) {
      beginAttempt();
    } else {
      Console.println("setup: no saved WiFi came up");
      startSetup();
    }
  }
}

String connectedSsid() { return WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String(); }

bool mdnsReady() {
  static bool mdnsStarted = false;
  if (!mdnsStarted) mdnsStarted = MDNS.begin(kMdnsName);
  return mdnsStarted;
}

void advertise(const char* service, const char* proto, uint16_t port) {
  if (mdnsReady()) MDNS.addService(service, proto, port);
}

bool findBackend(String& host, uint16_t& port, bool& viaMdns) {
  const int found = mdnsReady() ? MDNS.queryService("eve", "tcp") : 0;
  for (int i = 0; i < found; i++) {
    // An answer can come without the address and port records (seen with a Windows PC: 0.0.0.0:0);
    // then ask for the host name's address, and skip the answer if there is still none.
    IPAddress ip = MDNS.address(i);
    if (ip == IPAddress(0, 0, 0, 0) && !MDNS.hostname(i).isEmpty()) ip = MDNS.queryHost(MDNS.hostname(i));
    if (ip == IPAddress(0, 0, 0, 0)) continue;
    host = ip.toString();
    port = MDNS.port(i) ? MDNS.port(i) : current.port;
    viaMdns = true;
    return true;
  }
  if (current.host.isEmpty()) return false;
  host = current.host;
  port = current.port;
  viaMdns = false;
  return true;
}

bool addNetwork(Network net) {
  net.ssid.trim();
  net.username.trim();
  net.identity.trim();
  if (net.ssid.isEmpty() || net.ssid.length() > 32 || net.password.length() > 63) return false;
  const int old = indexOf(net.ssid);
  if (old >= 0 && net.password.isEmpty()) net.password = current.networks[old].password;
  // Move everything down one place (dropping the old copy, or the oldest when full); the new one goes first.
  int last = old >= 0 ? old : min(current.count, kMaxNetworks - 1);
  for (int i = last; i > 0; i--) current.networks[i] = current.networks[i - 1];
  current.networks[0] = net;
  if (old < 0 && current.count < kMaxNetworks) current.count++;
  store();
  return true;
}

bool removeNetwork(const String& ssid) {
  const int k = indexOf(ssid);
  if (k < 0) return false;
  for (int i = k; i < current.count - 1; i++) current.networks[i] = current.networks[i + 1];
  current.networks[--current.count] = Network();
  store();
  return true;
}

bool setBackend(String host, uint16_t port) {
  host.trim();
  if (port == 0 || host.length() > 63) return false;
  current.host = host;
  current.port = port;
  store();
  return true;
}

void printScan() {
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  if (n < 0 && WiFi.status() != WL_CONNECTED) {
    // The ESP32 does not scan while it is joining a network (ESP_ERR_WIFI_STATE), and on the C5 a
    // disconnect does not end the join: restart the WiFi driver, scan, then join again.
    WiFi.mode(WIFI_OFF);
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    n = WiFi.scanNetworks();
    if (connectStartMs != 0) beginAttempt();
  }
  if (n < 0) {
    Console.printf("@scan {\"error\":\"scan failed (code %d), try again\"}\n", n);
    return;
  }
  JsonDocument doc;
  JsonArray list = doc.to<JsonArray>();
  for (int i = 0; i < n; i++) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;  // hidden network
    bool listed = false;           // same name from another access point: keep the first (strongest)
    for (JsonObject other : list) listed = listed || ssid == (other["ssid"] | "");
    if (listed) continue;
    JsonObject net = list.add<JsonObject>();
    net["ssid"] = ssid;
    net["rssi"] = WiFi.RSSI(i);
    const wifi_auth_mode_t auth = WiFi.encryptionType(i);
    net["auth"] = auth == WIFI_AUTH_OPEN ? "open" : auth == WIFI_AUTH_WPA2_ENTERPRISE ? "enterprise" : "personal";
    net["saved"] = indexOf(ssid) >= 0;
  }
  WiFi.scanDelete();
  Console.print("@scan ");
  serializeJson(doc, Console);
  Console.println();
}

void printStatus() {
  JsonDocument doc;
  JsonArray list = doc["networks"].to<JsonArray>();
  for (int i = 0; i < current.count; i++) {
    JsonObject n = list.add<JsonObject>();
    n["ssid"] = current.networks[i].ssid;
    if (!current.networks[i].username.isEmpty()) n["user"] = current.networks[i].username;
  }
  doc["host"] = current.host;
  doc["port"] = current.port;
  doc["setup"] = setupMode;
  doc["wifi"] = WiFi.status() == WL_CONNECTED;
  if (WiFi.status() == WL_CONNECTED) {
    doc["ssid"] = WiFi.SSID();
    doc["ip"] = WiFi.localIP().toString();
    doc["rssi"] = WiFi.RSSI();
  }
  Console.print("@net ");
  serializeJson(doc, Console);
  Console.println();
}
}  // namespace netcfg
