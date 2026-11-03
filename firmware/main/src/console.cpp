#include "console.h"

#include <WebSocketsServer.h>
#include <WiFi.h>
#include <freertos/semphr.h>

ConsoleMirror Console;

namespace {
// Output waiting for the WebSocket; more than this (a slow client) is dropped rather than eating the heap.
constexpr size_t kMaxPending = 8192;

WebSocketsServer server(console::kPort);
bool started = false;
volatile int clientCount = 0;
SemaphoreHandle_t lock = nullptr;  // write() can run in any task, the server only in loop()
String pending;
console::LineHandler handler = nullptr;
console::DataHandler dataHandler = nullptr;

void queue(const uint8_t* data, size_t size) {
  if (clientCount == 0 || lock == nullptr) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (pending.length() + size <= kMaxPending) pending.concat(reinterpret_cast<const char*>(data), size);
  xSemaphoreGive(lock);
}

void onEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      clientCount++;
      Console.printf("console: dashboard connected over WiFi (%s)\n", server.remoteIP(num).toString().c_str());
      break;
    case WStype_DISCONNECTED:
      if (clientCount > 0) clientCount--;
      if (clientCount == 0) {
        xSemaphoreTake(lock, portMAX_DELAY);
        pending = "";
        xSemaphoreGive(lock);
      }
      Serial.println("console: dashboard disconnected");
      break;
    case WStype_TEXT: {  // one or more lines, run like lines typed on the serial port
      String text(reinterpret_cast<const char*>(payload), length);
      for (int start = 0; start < static_cast<int>(text.length());) {
        int end = text.indexOf('\n', start);
        if (end < 0) end = text.length();
        handler(text.substring(start, end));
        start = end + 1;
      }
      break;
    }
    case WStype_BIN:
      dataHandler(payload, length);
      break;
    default:
      break;
  }
}
}  // namespace

size_t ConsoleMirror::write(uint8_t c) { return write(&c, 1); }

size_t ConsoleMirror::write(const uint8_t* data, size_t size) {
  queue(data, size);
  return Serial.write(data, size);
}

namespace console {
void loop(LineHandler onLine, DataHandler onData) {
  if (!started) {
    if (WiFi.status() != WL_CONNECTED) return;
    lock = xSemaphoreCreateMutex();
    handler = onLine;
    dataHandler = onData;
    server.onEvent(onEvent);
    server.enableHeartbeat(15000, 3000, 2);  // drop a dashboard that went away without closing
    server.begin();
    started = true;
    Serial.printf("console: dashboard over WiFi at ws://%s:%u/ (or eve.local)\n", WiFi.localIP().toString().c_str(), kPort);
  }
  server.loop();
  if (clientCount == 0) return;
  // Whole lines only; a line still being printed waits for its end.
  xSemaphoreTake(lock, portMAX_DELAY);
  const int end = pending.lastIndexOf('\n');
  String out;
  if (end >= 0) {
    out = pending.substring(0, end + 1);
    pending.remove(0, end + 1);
  }
  xSemaphoreGive(lock);
  if (out.length()) server.broadcastTXT(out);
}

int clients() { return clientCount; }
}  // namespace console
