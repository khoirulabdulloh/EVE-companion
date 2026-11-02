#include "vision_link.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include "pins.h"

namespace vision {
bool verbose = false;

namespace {
constexpr uint32_t kOfflineMs = 3000;  // no heartbeat for this long = Vision offline
HardwareSerial link(1);
String line;
uint32_t lastHeartbeatMs = 0;
bool online = false;
uint32_t linesIn = 0;
Face latest;
bool faceNew = false;

void handleLine() {
  linesIn++;
  const bool heartbeat = line.indexOf("\"t\":\"hb\"") >= 0;
  if (heartbeat) {
    lastHeartbeatMs = millis();
    if (!online) Serial.println("vision: online");
    online = true;
  }
  const bool faceEvent = line.indexOf("\"t\":\"face\"") >= 0;
  if (faceEvent) {
    JsonDocument doc;
    if (!deserializeJson(doc, line)) {
      latest.id = doc["id"] | "unknown";
      latest.conf = doc["conf"] | 0.0f;
      latest.x = doc["x"] | 0.5f;
      latest.y = doc["y"] | 0.5f;
      latest.ms = millis();
      faceNew = true;
    }
  }
  const bool event = heartbeat || faceEvent || line.indexOf("\"t\":\"lost\"") >= 0;
  if (!event || verbose) Serial.printf("vision: %s\n", line.c_str());
}
}  // namespace

void begin() { link.begin(115200, SERIAL_8N1, PIN_VISION_RX, PIN_VISION_TX); }

void loop() {
  while (link.available()) {
    const char c = link.read();
    if (c == '\n') {
      line.trim();
      if (line.length() > 0) handleLine();
      line = "";
    } else if (line.length() < 256) {
      line += c;
    }
  }
  if (online && millis() - lastHeartbeatMs > kOfflineMs) {
    online = false;
    Serial.println("vision: offline (no heartbeat for 3 s)");
  }
}

void send(const char* json, bool echo) {
  link.print(json);
  link.print('\n');
  if (echo) Serial.printf("to vision: %s\n", json);
}

void printStatus() {
  Serial.printf("vision: %s, %u lines received, last heartbeat %u ms ago, events %s\n",
                online ? "online" : "offline", linesIn,
                lastHeartbeatMs ? millis() - lastHeartbeatMs : 0, verbose ? "on" : "off");
}
bool isOnline() { return online; }

const Face& face() { return latest; }

bool faceIsNew() {
  const bool was = faceNew;
  faceNew = false;
  return was;
}
}  // namespace vision
