// Link to the Vision board (protocol: firmware/vision/README.md). Prints what Vision sends, forwards JSON
// commands typed on the serial monitor, and keeps the latest face.
// Two transports carry the same JSON lines: UART (preferred while its heartbeats arrive), and a TCP link
// over WiFi. Main runs the TCP link server (TCP port 7070, mDNS service _evelink._tcp on eve.local);
// Vision connects to the address Main sends it over UART (link_target), else finds Main by mDNS, and logs
// in with LINK_TOKEN. Main never looks Vision up itself.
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
const char* linkVia();  // transport in use: "uart", "tcp" or "none"
const String& ip();     // Vision's WiFi address (TCP link or heartbeat); empty when unknown
uint32_t tcpSessions();  // TCP logins since boot (a count above 1 means the link reconnected)
const String& lastDrop();  // why the TCP link last closed, e.g. "no heartbeat for 5 s"; empty = never
// Sends a command and waits (blocking, running loop()) for an answer line with "t":type.
bool request(const char* json, const char* type, String& answer, uint32_t timeoutMs);
const Face& face();  // latest face event
bool faceIsNew();    // true once per face event received since the last call
}  // namespace vision
