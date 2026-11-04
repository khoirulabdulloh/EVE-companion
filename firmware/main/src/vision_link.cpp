#include "vision_link.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <lwip/sockets.h>

#include "console.h"
#include "netcfg.h"
#include "pins.h"
#include "version.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
// Shared token Vision sends in its hello on the TCP link; must match LINK_TOKEN in Vision's secrets.h.
#ifndef LINK_TOKEN
#define LINK_TOKEN "eve-link"
#endif

namespace vision {
bool verbose = false;

namespace {
enum class Via { None, Uart, Tcp };
constexpr uint32_t kOfflineMs = 3000;  // no heartbeat for this long = that transport is down
constexpr uint32_t kDropMs = 5000;     // TCP client silent this long (or no hello yet): close it
constexpr uint32_t kTcpHbMs = 1000;    // Main's heartbeat to Vision over TCP
constexpr uint16_t kLinkPort = 7070;
constexpr uint32_t kTargetEveryMs = 30000;  // link_target to Vision over UART, see sendTarget()
HardwareSerial link(1);
WiFiServer server(kLinkPort);
WiFiClient client;
bool serverStarted = false;
bool clientAuthed = false;  // hello with the right token received
uint32_t clientRxMs = 0;    // millis() of the last line from the client (or of the connect)
uint32_t tcpTxMs = 0;
String line, tcpLine;
uint32_t uartHbMs = 0;  // millis() of the last heartbeat per transport
uint32_t tcpHbMs = 0;
String visionIp;  // from the TCP link or Vision's heartbeat
String visionFw;  // from Vision's hello
uint32_t sessions = 0;  // TCP logins since boot
String dropWhy;         // why the TCP link last closed
uint32_t dropMs = 0;
uint32_t targetMs = 0;  // millis() of the last link_target sent
IPAddress targetIp;     // address in that link_target
Via via = Via::None;
uint32_t linesIn = 0;
Face latest;
bool faceNew = false;
String reply;          // latest line that is not an event (an answer to a command)
uint32_t replies = 0;  // counts those lines

bool fresh(uint32_t ms) { return ms && millis() - ms < kOfflineMs; }

const char* viaName(Via v) { return v == Via::Uart ? "uart" : v == Via::Tcp ? "tcp" : "none"; }

// Lines are handled the same whichever transport brought them.
void handleLine(const String& l, Via from) {
  const bool heartbeat = l.indexOf("\"t\":\"hb\"") >= 0;
  if (heartbeat) (from == Via::Uart ? uartHbMs : tcpHbMs) = millis();
  if (from == Via::Tcp && fresh(uartHbMs)) return;  // UART works: the TCP copy is a duplicate
  linesIn++;
  if (heartbeat) {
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

// One line to the TCP client without blocking: WiFiClient::write waits up to 10 s per call when the
// socket is not writable, which stalls the whole loop. A line that does not fit in the send buffer means
// Vision stopped reading, so the client is dropped instead.
void dropClient(const char* why);
void tcpWriteLine(const char* json) {
  if (!client) return;
  char buf[600];
  const int len = snprintf(buf, sizeof(buf), "%s\n", json);
  if (len <= 0 || len >= (int)sizeof(buf)) return;
  if (::send(client.fd(), buf, len, MSG_DONTWAIT) != len) dropClient("send failed or buffer full");
}

void dropClient(const char* why) {
  if (!client) return;
  Console.printf("vision: TCP link closed (%s)\n", why);
  dropWhy = why;
  dropMs = millis();
  client.stop();
  clientAuthed = false;
  tcpHbMs = 0;
}

// First line from a new client: {"t":"hello","board":"vision","fw":"0.4.0","ip":"...","token":"..."}.
void checkHello(const String& l) {
  JsonDocument doc;
  if (deserializeJson(doc, l) || strcmp(doc["t"] | "", "hello") != 0 || strcmp(doc["token"] | "", LINK_TOKEN) != 0) {
    dropClient("no hello or wrong token");
    return;
  }
  clientAuthed = true;
  sessions++;
  visionIp = client.remoteIP().toString();
  visionFw = doc["fw"] | "";
  tcpHbMs = millis();
  tcpWriteLine("{\"t\":\"hello\",\"board\":\"main\",\"fw\":\"" EVE_FW_VERSION "\",\"ok\":true}");
  if (!clientAuthed) return;  // the answer could not be sent
  Console.printf("vision: TCP link up from %s, firmware %s\n", visionIp.c_str(), visionFw.c_str());
}

// Link server: one Vision client at a time (a new connection replaces the old one). Never blocks and
// never looks Vision up: Vision finds Main (mDNS or its cached address) and connects.
void runTcp() {
  if (WiFi.status() != WL_CONNECTED) {
    dropClient("WiFi down");
    return;
  }
  if (!serverStarted) {
    server.begin();
    server.setNoDelay(true);
    netcfg::advertise("evelink", "tcp", kLinkPort);
    serverStarted = true;
    Console.printf("vision: TCP link server on port %u (_evelink._tcp)\n", kLinkPort);
  }
  WiFiClient incoming = server.accept();
  if (incoming) {
    if (client) dropClient("replaced by a new connection");
    client = incoming;
    client.setNoDelay(true);
    clientAuthed = false;
    clientRxMs = millis();
    tcpLine = "";
  }
  if (!client) return;
  if (!client.connected()) {
    dropClient("Vision disconnected");
    return;
  }
  for (int n = client.available(); n > 0; n--) {
    const char c = client.read();
    if (c == '\n') {
      tcpLine.trim();
      if (!tcpLine.isEmpty()) {
        clientRxMs = millis();
        if (clientAuthed) handleLine(tcpLine, Via::Tcp);
        else checkHello(tcpLine);
      }
      tcpLine = "";
      if (!client) return;  // refused by checkHello
    } else if (tcpLine.length() < 512) {
      tcpLine += c;
    }
  }
  const uint32_t now = millis();
  if (now - clientRxMs > kDropMs) {
    dropClient(clientAuthed ? "no heartbeat for 5 s" : "no hello in 5 s");
    return;
  }
  if (clientAuthed && now - tcpTxMs >= kTcpHbMs) {
    tcpTxMs = now;
    char hb[48];
    snprintf(hb, sizeof(hb), "{\"t\":\"hb\",\"up\":%lu}", (unsigned long)(now / 1000));
    tcpWriteLine(hb);
  }
}
// While UART works, tells Vision where the link server is: {"cmd":"link_target","ip":"...","port":7070}.
// Vision then connects straight to it, without mDNS. Sent when UART comes up, when Main's IP changes and
// every 30 s. Vision does not answer it.
void sendTarget() {
  if (!fresh(uartHbMs) || WiFi.status() != WL_CONNECTED) return;
  const IPAddress ip = WiFi.localIP();
  const uint32_t now = millis();
  if (ip == targetIp && targetMs && now - targetMs < kTargetEveryMs) return;
  link.printf("{\"cmd\":\"link_target\",\"ip\":\"%s\",\"port\":%u}\n", ip.toString().c_str(), kLinkPort);
  targetIp = ip;
  targetMs = now;
}
}  // namespace

void begin() { link.begin(115200, SERIAL_8N1, PIN_VISION_RX, PIN_VISION_TX); }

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
  runTcp();
  sendTarget();
  const Via now = fresh(uartHbMs) ? Via::Uart : clientAuthed && fresh(tcpHbMs) ? Via::Tcp : Via::None;
  if (now != via) {
    if (now == Via::Uart) {
      Console.println("vision: online (UART)");
      targetMs = 0;  // tell Vision where the link server is right away
    }
    else if (now == Via::Tcp) Console.println("vision: online over the TCP link (no UART heartbeat)");
    else Console.println("vision: offline (no heartbeat for 3 s)");
    via = now;
  }
}

void send(const char* json, bool echo) {
  if (via == Via::Tcp) {
    tcpWriteLine(json);
  } else {
    link.print(json);
    link.print('\n');
  }
  if (echo) Console.printf("to vision: %s\n", json);
}

void printStatus() {
  const uint32_t now = millis();
  const auto ago = [now](uint32_t ms, uint32_t unit) { return ms ? String((now - ms) / unit) : String("never"); };
  Console.printf("vision: %s, link %s, %u lines received, last heartbeat UART %s ms, TCP %s ms ago, "
                 "TCP client %s, %u TCP sessions, last close: %s (%s s ago), Vision IP %s, firmware %s, events %s\n",
                 via != Via::None ? "online" : "offline", viaName(via), linesIn, ago(uartHbMs, 1).c_str(),
                 ago(tcpHbMs, 1).c_str(), clientAuthed ? "logged in" : client ? "waiting for hello" : "none",
                 sessions, dropWhy.isEmpty() ? "never" : dropWhy.c_str(), ago(dropMs, 1000).c_str(),
                 visionIp.isEmpty() ? "unknown" : visionIp.c_str(), visionFw.isEmpty() ? "unknown" : visionFw.c_str(),
                 verbose ? "on" : "off");
}
bool isOnline() { return via != Via::None; }
const char* linkVia() { return viaName(via); }
const String& ip() { return visionIp; }
uint32_t tcpSessions() { return sessions; }
const String& lastDrop() { return dropWhy; }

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
