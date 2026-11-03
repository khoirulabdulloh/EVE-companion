#include "vision_link.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>

#include "console.h"
#include "netcfg.h"
#include "pins.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
// Login for Vision's WiFi link: the Vision dashboard user and password (firmware/vision/src/secrets.h).
#ifndef VISION_USER
#define VISION_USER "admin"
#endif
#ifndef VISION_PASS
#define VISION_PASS "admin"
#endif

namespace vision {
bool verbose = false;

namespace {
enum class Via { None, Uart, Wifi };
constexpr uint32_t kOfflineMs = 3000;     // no heartbeat for this long = that transport is down
constexpr uint32_t kWifiTryMs = 10000;    // no heartbeat over the WebSocket this long: look Vision up again
constexpr uint32_t kFindEveryMs = 30000;  // mDNS lookups while Vision is not found (each blocks up to 1 s)
constexpr const char* kVisionMdns = "eve-vision";  // eve-vision.local
constexpr uint16_t kVisionPort = 80;
HardwareSerial link(1);
WebSocketsClient ws;
String line;
uint32_t uartHbMs = 0;  // millis() of the last heartbeat per transport
uint32_t wifiHbMs = 0;
bool wsStarted = false;  // ws.begin() called
bool wsConnected = false;
uint32_t wsStartMs = 0;
uint32_t nextFindMs = 0;
String visionIp;  // from Vision's heartbeat (either transport) or mDNS
Via via = Via::None;
uint32_t linesIn = 0;
Face latest;
bool faceNew = false;
String reply;          // latest line that is not an event (an answer to a command)
uint32_t replies = 0;  // counts those lines

bool fresh(uint32_t ms) { return ms && millis() - ms < kOfflineMs; }

const char* viaName(Via v) { return v == Via::Uart ? "uart" : v == Via::Wifi ? "wifi" : "none"; }

// Lines are handled the same whichever transport brought them.
void handleLine(const String& l, Via from) {
  if (from == Via::Wifi && fresh(uartHbMs)) return;  // UART works: the WiFi copy is a duplicate
  linesIn++;
  const bool heartbeat = l.indexOf("\"t\":\"hb\"") >= 0;
  if (heartbeat) {
    (from == Via::Uart ? uartHbMs : wifiHbMs) = millis();
    const int at = l.indexOf("\"ip\":\"");
    if (at >= 0) {
      const String ip = l.substring(at + 6, l.indexOf('"', at + 6));
      if (!ip.isEmpty()) visionIp = ip;
    }
  }
  const bool faceEvent = l.indexOf("\"t\":\"face\"") >= 0;
  if (faceEvent) {
    JsonDocument doc;
    if (!deserializeJson(doc, l)) {
      latest.id = doc["id"] | "unknown";
      latest.conf = doc["conf"] | 0.0f;
      latest.x = doc["x"] | 0.5f;
      latest.y = doc["y"] | 0.5f;
      latest.ms = millis();
      faceNew = true;
    }
  }
  const bool event = heartbeat || faceEvent || l.indexOf("\"t\":\"lost\"") >= 0;
  if (!event) {
    reply = l;
    replies++;
  }
  if (!event || verbose) Console.printf("vision: %s\n", l.c_str());
}

void onWsEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      wsConnected = true;
      Console.printf("vision: WiFi link connected to %s\n", visionIp.c_str());
      break;
    case WStype_DISCONNECTED:
      if (wsConnected) Console.println("vision: WiFi link closed");
      wsConnected = false;
      break;
    case WStype_TEXT: {  // one or more lines
      String l;
      for (size_t i = 0; i <= length; i++) {
        const char c = i < length ? (char)payload[i] : '\n';
        if (c == '\n') {
          l.trim();
          if (!l.isEmpty()) handleLine(l, Via::Wifi);
          l = "";
        } else {
          l += c;
        }
      }
      break;
    }
    default:
      break;
  }
}

void stopWifi() {
  if (!wsStarted) return;
  ws.disconnect();
  wsStarted = false;
  wsConnected = false;
  wifiHbMs = 0;
}

// While no UART heartbeat arrives, keeps a WebSocket open to Vision: its address from the last heartbeat,
// else mDNS. Closes it once UART heartbeats are back.
void runWifiFallback() {
  const uint32_t now = millis();
  if (fresh(uartHbMs) || now < kOfflineMs || WiFi.status() != WL_CONNECTED) {
    stopWifi();
    return;
  }
  // No heartbeat for a while (never connected, or a half-open socket after Vision reset): start over.
  const uint32_t lastSign = wifiHbMs > wsStartMs ? wifiHbMs : wsStartMs;
  if (wsStarted && now - lastSign > kWifiTryMs) {
    Console.printf("vision: no heartbeat over WiFi from %s, looking Vision up again\n", visionIp.c_str());
    stopWifi();
    visionIp = "";
  }
  if (!wsStarted) {
    if (visionIp.isEmpty()) {
      if (now < nextFindMs) return;
      nextFindMs = now + kFindEveryMs;
      const IPAddress ip = netcfg::findHost(kVisionMdns);
      if (ip == IPAddress(0, 0, 0, 0)) return;
      visionIp = ip.toString();
    }
    ws.begin(visionIp.c_str(), kVisionPort, "/link");
    ws.setAuthorization(VISION_USER, VISION_PASS);
    ws.setReconnectInterval(3000);
    wsStarted = true;
    wsStartMs = now;
    Console.printf("vision: no UART heartbeat, trying WiFi ws://%s/link\n", visionIp.c_str());
  }
  ws.loop();
}
}  // namespace

void begin() {
  link.begin(115200, SERIAL_8N1, PIN_VISION_RX, PIN_VISION_TX);
  ws.onEvent(onWsEvent);
}

void loop() {
  while (link.available()) {
    const char c = link.read();
    if (c == '\n') {
      line.trim();
      if (line.length() > 0) handleLine(line, Via::Uart);
      line = "";
    } else if (line.length() < 256) {
      line += c;
    }
  }
  runWifiFallback();
  const Via now = fresh(uartHbMs) ? Via::Uart : wsConnected && fresh(wifiHbMs) ? Via::Wifi : Via::None;
  if (now != via) {
    if (now == Via::Uart) Console.println("vision: online (UART)");
    else if (now == Via::Wifi) Console.println("vision: online over WiFi (UART link down)");
    else Console.println("vision: offline (no heartbeat for 3 s)");
    via = now;
  }
}

void send(const char* json, bool echo) {
  if (via == Via::Wifi) {
    ws.sendTXT(json);
  } else {
    link.print(json);
    link.print('\n');
  }
  if (echo) Console.printf("to vision: %s\n", json);
}

void printStatus() {
  Console.printf("vision: %s, link %s, %u lines received, last heartbeat %u ms ago (UART), Vision IP %s, events %s\n",
                via != Via::None ? "online" : "offline", viaName(via), linesIn,
                uartHbMs ? millis() - uartHbMs : 0, visionIp.isEmpty() ? "unknown" : visionIp.c_str(),
                verbose ? "on" : "off");
}
bool isOnline() { return via != Via::None; }
const char* linkVia() { return viaName(via); }

bool request(const char* json, const char* type, String& answer, uint32_t timeoutMs) {
  const uint32_t before = replies;
  const String want = String("\"t\":\"") + type + "\"";
  send(json, false);
  for (const uint32_t start = millis(); millis() - start < timeoutMs; delay(5)) {
    loop();
    if (replies != before && reply.indexOf(want) >= 0) {
      answer = reply;
      return true;
    }
  }
  return false;
}

const Face& face() { return latest; }

bool faceIsNew() {
  const bool was = faceNew;
  faceNew = false;
  return was;
}
}  // namespace vision
