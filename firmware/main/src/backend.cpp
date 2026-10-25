#include "backend.h"

#include <Arduino.h>

bool backend::verbose = false;

#if __has_include("secrets.h")
#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <freertos/stream_buffer.h>

#include "audio.h"
#include "secrets.h"

namespace {
constexpr size_t kChunkSamples = 480;        // 20 ms
constexpr size_t kPlayBufferBytes = 64000;   // about 1.3 s of reply audio
constexpr size_t kMicBufferBytes = 9600;     // 200 ms
// Half duplex: no mic while EVE talks, nor shortly after. 300 ms let the speaker's tail through and
// EVE answered herself (C5 bench 2026-10-25).
constexpr uint32_t kMicMuteAfterPlayMs = 800;

WebSocketsClient ws;
StreamBufferHandle_t playBuffer;
StreamBufferHandle_t micBuffer;
volatile bool connected = false;
volatile bool conversing = false;
volatile bool flushPlayback = false;
volatile uint32_t lastPlayMs = 0;
backend::ToolHandler toolHandler = nullptr;
backend::HelloHandler helloHandler = nullptr;

void micTask(void*) {
  int16_t block[kChunkSamples];
  for (;;) {
    if (!conversing) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    const size_t got = audio::read(block, kChunkSamples);
    if (millis() - lastPlayMs < kMicMuteAfterPlayMs) continue;
    xStreamBufferSend(micBuffer, block, got * sizeof(int16_t), 0);  // drop if the loop falls behind
  }
}

void playTask(void*) {
  int16_t block[kChunkSamples];
  for (;;) {
    const size_t bytes = xStreamBufferReceive(playBuffer, block, sizeof(block), pdMS_TO_TICKS(50));
    if (flushPlayback) {
      while (xStreamBufferReceive(playBuffer, block, sizeof(block), 0) > 0) {
      }
      flushPlayback = false;
      continue;
    }
    if (bytes == 0) continue;
    audio::write(block, bytes / sizeof(int16_t));
    lastPlayMs = millis();
  }
}

void endConversation() {
  conversing = false;
  flushPlayback = true;
  Serial.println("backend: conversation ended");
}

void onEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      connected = true;
      if (backend::verbose) Serial.println("backend: connected");
      JsonDocument hello;
      hello["t"] = "hello";
      if (helloHandler) helloHandler(hello.as<JsonObject>());
      String json;
      serializeJson(hello, json);
      ws.sendTXT(json);
      break;
    }
    case WStype_DISCONNECTED:
      if (connected && backend::verbose) Serial.println("backend: disconnected");
      connected = false;
      if (conversing) endConversation();
      break;
    case WStype_BIN:
      // Blocks while the buffer is full: TCP back-pressure paces the backend to playback speed.
      if (xStreamBufferSend(playBuffer, payload, length, pdMS_TO_TICKS(3000)) < length) {
        Serial.println("backend: playback buffer full, audio dropped");
      }
      break;
    case WStype_TEXT: {
      JsonDocument msg;
      if (deserializeJson(msg, payload, length)) break;
      const char* kind = msg["t"] | "";
      if (strcmp(kind, "say") == 0) {
        Serial.printf("EVE: %s\n", msg["text"] | "");
      } else if (strcmp(kind, "call") == 0) {
        // A tool call from the model (set_expression, move_head, read_sensors): run it, send the result.
        JsonDocument reply;
        reply["t"] = "result";
        reply["id"] = msg["id"];
        JsonObject result = reply["result"].to<JsonObject>();
        const char* name = msg["name"] | "";
        if (backend::verbose) Serial.printf("backend: tool %s\n", name);
        if (toolHandler) {
          toolHandler(name, msg["args"].as<JsonObjectConst>(), result);
        } else {
          result["error"] = "no tools on this robot";
        }
        String json;
        serializeJson(reply, json);
        ws.sendTXT(json);
      } else if (strcmp(kind, "interrupt") == 0) {
        flushPlayback = true;
      } else if (strcmp(kind, "end") == 0) {
        endConversation();
      } else if (strcmp(kind, "done") == 0) {
        if (backend::verbose) Serial.println("backend: reply done");
      }
      break;
    }
    default:
      break;
  }
}
}  // namespace

namespace backend {
void begin(ToolHandler onTool, HelloHandler onHello) {
  toolHandler = onTool;
  helloHandler = onHello;
  playBuffer = xStreamBufferCreate(kPlayBufferBytes, 1);
  micBuffer = xStreamBufferCreate(kMicBufferBytes, 1);
  xTaskCreate(micTask, "mic", 4096, nullptr, 5, nullptr);
  xTaskCreate(playTask, "play", 4096, nullptr, 5, nullptr);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // power save adds latency to every packet
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ws.begin(BACKEND_HOST, BACKEND_PORT, "/");
  ws.onEvent(onEvent);
  ws.setReconnectInterval(2000);
  if (verbose) Serial.printf("backend: WiFi \"%s\", backend ws://%s:%d\n", WIFI_SSID, BACKEND_HOST, BACKEND_PORT);
}

void loop() {
  static bool wifiReported = false;
  if (WiFi.status() == WL_CONNECTED && !wifiReported) {
    if (verbose) Serial.printf("backend: WiFi up, IP %s\n", WiFi.localIP().toString().c_str());
    wifiReported = true;
  }
  if (WiFi.status() != WL_CONNECTED) return;  // connecting before WiFi is up only logs errors
  ws.loop();
  uint8_t chunk[kChunkSamples * sizeof(int16_t)];
  size_t bytes;
  while (connected && (bytes = xStreamBufferReceive(micBuffer, chunk, sizeof(chunk), 0)) > 0) {
    ws.sendBIN(chunk, bytes);
  }
}

void toggleConversation() {
  if (conversing) {
    ws.sendTXT("{\"t\":\"end\"}");
    endConversation();
  } else if (connected) {
    ws.sendTXT("{\"t\":\"start\"}");
    conversing = true;
    Serial.println("backend: conversation started, talk now");
  } else {
    Serial.println("backend: not connected");
  }
}

bool inConversation() { return conversing; }

void sendText(const char* text) {
  if (!connected) {
    Serial.println("backend: not connected");
    return;
  }
  if (!conversing) toggleConversation();
  JsonDocument msg;
  msg["t"] = "text";
  msg["text"] = text;
  String json;
  serializeJson(msg, json);
  ws.sendTXT(json);
  if (verbose) Serial.printf("backend: sent \"%s\"\n", text);
}
}  // namespace backend

#else  // no secrets.h: link disabled

namespace backend {
void begin(ToolHandler, HelloHandler) { Serial.println("backend: off (copy src/secrets.example.h to src/secrets.h)"); }
void loop() {}
void toggleConversation() { Serial.println("backend: off (no secrets.h)"); }
bool inConversation() { return false; }
void sendText(const char*) { Serial.println("backend: off (no secrets.h)"); }
}  // namespace backend

#endif
