#pragma once

#include <Arduino.h>

// Console output: everything goes to Serial (USB) and, while the web dashboard is connected over WiFi, to
// its WebSocket (port 81, ws://eve.local:81/) too. The WiFi link carries the same lines as the serial port
// in both directions. Use Console.print/printf/println instead of Serial for anything the dashboard shows.
class ConsoleMirror : public Print {
 public:
  size_t write(uint8_t c) override;
  size_t write(const uint8_t* data, size_t size) override;
};

extern ConsoleMirror Console;

namespace console {
constexpr uint16_t kPort = 81;
using LineHandler = void (*)(String line);
using DataHandler = void (*)(const uint8_t* data, size_t size);
// Starts the WebSocket server once WiFi is up, sends queued output, hands each line a client sends to
// onLine (like a line typed on the serial port) and each binary message to onData. Call from loop().
void loop(LineHandler onLine, DataHandler onData);
int clients();
}  // namespace console
