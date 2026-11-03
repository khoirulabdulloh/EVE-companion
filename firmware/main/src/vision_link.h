// Link to the Vision board (protocol: firmware/vision/README.md). Prints what Vision sends, forwards JSON
// commands typed on the serial monitor, and keeps the latest face.
// Two transports carry the same JSON lines: UART (preferred), and WiFi as a fallback. When no heartbeat
// arrives over UART for 3 s, Main opens a WebSocket to Vision (ws://<vision>/link, address from Vision's
// heartbeat or mDNS eve-vision.local) and uses it until UART heartbeats come back.
#pragma once

#include <Arduino.h>

namespace vision {
struct Face {
  String id;       // name, or "unknown"
  float conf = 0;  // similarity, 0..1
  float x = 0.5f;  // face centre in the image, 0..1 from the top-left
  float y = 0.5f;
  uint32_t ms = 0; // millis() of the last face event; 0 = none yet
};

extern bool verbose;  // print face/lost/heartbeat events (replies, errors and online/offline always print)

void begin();
void loop();                   // call every loop iteration
void send(const char* json, bool echo = true);  // one command line, e.g. {"cmd":"ping"}; echo = print it
void printStatus();
bool isOnline();        // heartbeat seen within the last 3 s, over either transport
const char* linkVia();  // transport in use: "uart", "wifi" or "none"
// Sends a command and waits (blocking, running loop()) for an answer line with "t":type.
bool request(const char* json, const char* type, String& answer, uint32_t timeoutMs);
const Face& face();  // latest face event
bool faceIsNew();    // true once per face event received since the last call
}  // namespace vision
