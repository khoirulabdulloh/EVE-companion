#include "backend.h"

#include <Arduino.h>

bool backend::verbose = false;

#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <freertos/stream_buffer.h>

#include "audio.h"
#include "console.h"
#include "netcfg.h"

namespace {
constexpr size_t kChunkSamples = 480;        // 20 ms
constexpr size_t kPlayBufferBytes = 64000;   // about 1.3 s of reply audio
constexpr size_t kMicBufferBytes = 9600;     // 200 ms
// Half duplex: no mic while EVE talks, nor shortly after. 300 ms let the speaker's tail through and
// EVE answered herself (C5 bench 2026-10-25).
constexpr uint32_t kMicMuteAfterPlayMs = 800;
// Reply audio arrives in bursts; EVE counts as speaking until this long after the last block played.
constexpr uint32_t kSpeakingHoldMs = 400;
// A conversation where EVE has said nothing for this long ends by itself, so a forgotten one does not keep
// streaming the mic to the provider.
constexpr uint32_t kIdleEndMs = 60000;

WebSocketsClient ws;
StreamBufferHandle_t playBuffer;
StreamBufferHandle_t micBuffer;
volatile bool connected = false;
volatile bool conversing = false;
volatile bool flushPlayback = false;
volatile uint32_t lastPlayMs = 0;
volatile float playLevel = 0;  // loudness of the last reply block played, 0..1
uint32_t conversationStartMs = 0;
backend::ToolHandler toolHandler = nullptr;
backend::HelloHandler helloHandler = nullptr;
backend::MessageHandler messageHandler = nullptr;
bool wsStarted = false;  // ws.begin() called with a backend address
String wsHost;
uint16_t wsPort = 0;
const char* wsVia = "";  // "mdns" or "saved"
uint32_t nextFindMs = 0;
bool findAgain = false;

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
    const size_t samples = bytes / sizeof(int16_t);
    int peak = 0;
    for (size_t i = 0; i < samples; i++) peak = max(peak, abs(static_cast<int>(block[i])));
    playLevel = min(1.0f, peak / 12000.0f);  // speech peaks sit well below full scale
    audio::write(block, samples);
    lastPlayMs = millis();
  }
}

void endConversation() {
  conversing = false;
  flushPlayback = true;
  Console.println("backend: conversation ended");
}

void onEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED: {
      connected = true;
      if (backend::verbose) Console.println("backend: connected");
      // Keep the address mDNS found as the saved one, so an old network's address does not stay the fallback
      // where mDNS is blocked.
      if (strcmp(wsVia, "mdns") == 0 &&
          (wsHost != netcfg::settings().host || wsPort != netcfg::settings().port)) {
        netcfg::setBackend(wsHost, wsPort);
        Console.printf("backend: saved %s:%u as the backend address\n", wsHost.c_str(), wsPort);
      }
      JsonDocument hello;
      hello["t"] = "hello";
      if (helloHandler) helloHandler(hello.as<JsonObject>());
      String json;
      serializeJson(hello, json);
      ws.sendTXT(json);
      break;
    }
    case WStype_DISCONNECTED:
      if (connected && backend::verbose) Console.println("backend: disconnected");
      connected = false;
      if (conversing) endConversation();
      break;
    case WStype_BIN:
      // Blocks while the buffer is full: TCP back-pressure paces the backend to playback speed.
      if (xStreamBufferSend(playBuffer, payload, length, pdMS_TO_TICKS(3000)) < length) {
        Console.println("backend: playback buffer full, audio dropped");
      }
      break;
    case WStype_TEXT: {
      JsonDocument msg;
      if (deserializeJson(msg, payload, length)) break;
      const char* kind = msg["t"] | "";
      if (strcmp(kind, "say") == 0) {
        Console.printf("EVE: %s\n", msg["text"] | "");
      } else if (strcmp(kind, "call") == 0) {
        // A tool call from the model (set_expression, move_head, read_sensors): run it, send the result.
        JsonDocument reply;
        reply["t"] = "result";
        reply["id"] = msg["id"];
        JsonObject result = reply["result"].to<JsonObject>();
        const char* name = msg["name"] | "";
        if (backend::verbose) Console.printf("backend: tool %s\n", name);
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
        if (backend::verbose) Console.println("backend: reply done");
      } else if (messageHandler) {
        messageHandler(kind, msg.as<JsonObjectConst>());
      }
      break;
    }
    default:
      break;
  }
}
}  // namespace

namespace backend {
void begin(ToolHandler onTool, HelloHandler onHello, MessageHandler onMessage) {
  toolHandler = onTool;
  helloHandler = onHello;
  messageHandler = onMessage;
  playBuffer = xStreamBufferCreate(kPlayBufferBytes, 1);
  micBuffer = xStreamBufferCreate(kMicBufferBytes, 1);
  xTaskCreate(micTask, "mic", 4096, nullptr, 5, nullptr);
  xTaskCreate(playTask, "play", 4096, nullptr, 5, nullptr);
  netcfg::begin();
  if (!netcfg::configured()) {
    Console.println("backend: no WiFi settings yet");
    netcfg::startSetup();
    return;
  }
  netcfg::connectWifi();  // the backend address is looked up once WiFi is up (loop)
  ws.onEvent(onEvent);
  ws.setReconnectInterval(2000);
}

void loop() {
  netcfg::loop();
  if (netcfg::inSetup()) return;
  static bool wifiReported = false;
  if (WiFi.status() == WL_CONNECTED && !wifiReported) {
    if (verbose) Console.printf("backend: WiFi up, IP %s\n", WiFi.localIP().toString().c_str());
    wifiReported = true;
  }
  if (WiFi.status() != WL_CONNECTED) return;  // connecting before WiFi is up only logs errors
  // Find the backend (mDNS, else the saved address) when WiFi comes up, and again every 30 s while
  // not connected, so a backend PC that got a new IP is found without any setting.
  const uint32_t now = millis();
  if (!connected && (findAgain || now >= nextFindMs)) {
    findAgain = false;
    nextFindMs = now + 30000;
    String host;
    uint16_t port;
    bool viaMdns;
    if (netcfg::findBackend(host, port, viaMdns)) {
      if (!wsStarted || host != wsHost || port != wsPort) {
        if (wsStarted) ws.disconnect();
        ws.begin(host.c_str(), port, "/");
        wsStarted = true;
        wsHost = host;
        wsPort = port;
        wsVia = viaMdns ? "mdns" : "saved";
        Console.printf("backend: ws://%s:%u (%s)\n", host.c_str(), port, viaMdns ? "found by mDNS" : "saved address");
      }
    } else if (!wsStarted) {
      Console.println("backend: not found by mDNS yet and no saved address; retrying every 30 s");
    }
  }
  if (!wsStarted) return;
  ws.loop();
  if (conversing && millis() - max(conversationStartMs, static_cast<uint32_t>(lastPlayMs)) > kIdleEndMs) {
    Console.println("backend: no reply for 60 s");
    ws.sendTXT("{\"t\":\"end\"}");
    endConversation();
  }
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
    conversationStartMs = millis();
    Console.println("backend: conversation started, talk now");
  } else {
    Console.println("backend: not connected");
  }
}

bool inConversation() { return conversing; }

bool isSpeaking() { return conversing && millis() - lastPlayMs < kSpeakingHoldMs; }

float speechLevel() { return millis() - lastPlayMs < 100 ? playLevel : 0.0f; }

bool isConnected() { return connected; }

String address() { return wsStarted ? wsHost + ":" + wsPort + " (" + wsVia + ")" : String(); }

void findBackendAgain() { findAgain = true; }

void sendText(const char* text) {
  if (!connected) {
    Console.println("backend: not connected");
    return;
  }
  if (!conversing) toggleConversation();
  JsonDocument msg;
  msg["t"] = "text";
  msg["text"] = text;
  String json;
  serializeJson(msg, json);
  ws.sendTXT(json);
  if (verbose) Console.printf("backend: sent \"%s\"\n", text);
}

bool send(JsonDocument& msg) {
  if (!connected) return false;
  String json;
  serializeJson(msg, json);
  ws.sendTXT(json);
  return true;
}
}  // namespace backend
