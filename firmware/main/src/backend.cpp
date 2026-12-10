#include "backend.h"

#include <Arduino.h>

bool backend::verbose = false;

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <freertos/stream_buffer.h>
#include <mbedtls/base64.h>
#include <time.h>

#include "audio.h"
#include "console.h"
#include "direct_persona.h"
#include "netcfg.h"
#include "openai_ca.h"
#include "tls_ws.h"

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

// Direct mode: with no backend connected and an OpenAI API key saved (#openai), a conversation goes straight
// to the OpenAI Realtime API over TLS. Persona and robot tools come from the firmware (direct_persona.h); no
// memory of people. The key is kept in flash (NVS "oai"), never in code, and is only sent to api.openai.com
// (certificate checked against openai_ca.h).
constexpr const char* kOpenAiHost = "api.openai.com";
constexpr const char* kDefaultModel = "gpt-realtime-mini";
// Local time for the persona, POSIX TZ: UTC+4 (UAE). Synced by NTP once WiFi is up.
constexpr const char* kTimeZone = "<+04>-4";
constexpr size_t kDirectSendBytes = 4800;  // mic audio per message: 100 ms
constexpr uint32_t kOpenTimeoutMs = 10000;

TlsWebSocket oai;
String oaiKey;
String oaiModel = kDefaultModel;
bool direct = false;           // the current conversation runs in direct mode
bool oaiResponding = false;    // a response is in progress (a tool result then waits for response.done)
bool oaiReplyPending = false;  // send response.create once the current response is done
bool timeStarted = false;

// Tools the robot runs itself (runTool in main.cpp); same as robot_tools() in backend/eve_backend/providers.py.
const char kDirectTools[] = R"([
{"type":"function","name":"move_head","description":"Turn your head. yaw_deg: -45 (your left) to 45 (your right), 0 = straight ahead. pitch_deg: -25 (down) to 25 (up). A value you leave out keeps its current angle.","parameters":{"type":"object","properties":{"yaw_deg":{"type":"number"},"pitch_deg":{"type":"number"}}}},
{"type":"function","name":"read_sensors","description":"Read your body sensors: distance to the nearest object in front of you in mm (-1 = nothing within about 2 m), accelerometer (g) and gyro (deg/s) of your body, supply voltage and current, your touch pads, and your current head angles.","parameters":{"type":"object","properties":{}}},
{"type":"function","name":"set_lights","description":"Control your LED rings. By themselves they follow your face and voice. Only call this when the person asks for a light: turn them on or off, set a color, dim or brighten them; your lights then stay that way until you call it with auto true, which hands them back to your moods. color: '#RRGGBB'. brightness: 0 to 100 percent. A value you leave out keeps its current setting.","parameters":{"type":"object","properties":{"auto":{"type":"boolean"},"on":{"type":"boolean"},"color":{"type":"string","pattern":"^#[0-9a-fA-F]{6}$"},"brightness":{"type":"number","minimum":0,"maximum":100}}}},
{"type":"function","name":"set_volume","description":"Change your speaker volume when the person asks you to speak louder or quieter, or for a level. step 'up' or 'down' changes it by a notch; percent sets it, 0 to 100 (100 = your loudest). Answer at the new volume.","parameters":{"type":"object","properties":{"step":{"type":"string","enum":["up","down"]},"percent":{"type":"number","minimum":0,"maximum":100}}}}
])";

void endConversation();

// A buffer in PSRAM (internal RAM when there is none).
uint8_t* psramBytes(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = malloc(n);
  return static_cast<uint8_t*>(p);
}

void sendOai(JsonDocument& doc) {
  String json;
  serializeJson(doc, json);
  oai.sendText(json.c_str(), json.length());
}

String directInstructions(JsonObjectConst hello) {
  String text = kDirectPersona;
  text.replace("{robot_name}", hello["name"] | "EVE");
  struct tm now;
  if (getLocalTime(&now, 0)) {
    char buf[64];
    strftime(buf, sizeof(buf), "%A %d %B %Y, %H:%M", &now);
    text += String("\n\nLocal time now: ") + buf + ".";
  }
  return text;
}

// Opens the Realtime session: persona, tools, audio format and turn detection (as the backend's defaults).
bool startDirect() {
  Console.printf("direct: connecting to OpenAI (%s)...\n", oaiModel.c_str());
  const String headers = "Authorization: Bearer " + oaiKey + "\r\n";
  if (!oai.connect(kOpenAiHost, "/v1/realtime?model=" + oaiModel, headers, kOpenAiRootCA, kOpenTimeoutMs)) {
    Console.printf("direct: %s\n", oai.error().c_str());
    return false;
  }
  JsonDocument hello;
  if (helloHandler) helloHandler(hello.to<JsonObject>());
  JsonDocument doc;
  doc["type"] = "session.update";
  JsonObject session = doc["session"].to<JsonObject>();
  session["type"] = "realtime";
  session["instructions"] = directInstructions(hello.as<JsonObjectConst>());
  JsonDocument tools;
  deserializeJson(tools, kDirectTools);
  JsonArray list = session["tools"].to<JsonArray>();
  for (JsonVariantConst t : tools.as<JsonArrayConst>()) list.add(t);
  JsonArrayConst expressions = hello["expressions"].as<JsonArrayConst>();
  bool sleepy = false;
  for (JsonVariantConst e : expressions) sleepy = sleepy || strcmp(e | "", "sleepy") == 0;
  if (sleepy) {
    JsonObject t = list.add<JsonObject>();
    t["type"] = "function";
    t["name"] = "sleep";
    t["description"] = "Go to sleep. Call it every time the person tells you to sleep, rest or take a nap, or says good "
                       "night. You stop listening once your reply ends, until a touch on your touch pad or the person "
                       "calling you wakes you. Say good night in a few words.";
    t["parameters"]["type"] = "object";
    t["parameters"]["properties"].to<JsonObject>();
  }
  if (expressions.size() > 0) {
    JsonObject t = list.add<JsonObject>();
    t["type"] = "function";
    t["name"] = "set_expression";
    t["description"] = "Show a facial expression on your face screen, to match your mood or because the person asked "
                       "for one. 'neutral' ends it at once. seconds: how long to hold it, default 6, up to 600.";
    JsonObject params = t["parameters"].to<JsonObject>();
    params["type"] = "object";
    JsonObject props = params["properties"].to<JsonObject>();
    JsonArray names = props["name"]["enum"].to<JsonArray>();
    props["name"]["type"] = "string";
    for (JsonVariantConst e : expressions) names.add(e);
    props["seconds"]["type"] = "number";
    params["required"].add("name");
  }
  session["tool_choice"] = "auto";
  JsonObject audioCfg = session["audio"].to<JsonObject>();
  for (const char* dir : {"input", "output"}) {
    audioCfg[dir]["format"]["type"] = "audio/pcm";
    audioCfg[dir]["format"]["rate"] = AUDIO_RATE;
  }
  JsonObject turn = audioCfg["input"]["turn_detection"].to<JsonObject>();
  turn["type"] = "server_vad";
  turn["threshold"] = 0.6;
  turn["silence_duration_ms"] = 1200;
  turn["prefix_padding_ms"] = 300;
  sendOai(doc);
  oaiResponding = false;
  oaiReplyPending = false;
  Console.println("direct: connected");
  return true;
}

// Reply audio: base64 in "delta", decoded in slices straight into the playback buffer (no JSON parse, as a
// message can hold several seconds of audio).
void playDelta(const char* msg) {
  const char* p = strstr(msg, "\"delta\"");
  if (!p) return;
  p = strchr(p + 7, '"');
  if (!p) return;
  p++;
  const char* end = strchr(p, '"');
  if (!end) return;
  static uint8_t* pcm = psramBytes(3072);
  while (p < end) {
    const size_t chars = min<size_t>(end - p, 4096);  // a multiple of 4
    size_t bytes = 0;
    if (mbedtls_base64_decode(pcm, 3072, &bytes, reinterpret_cast<const unsigned char*>(p), chars) != 0) return;
    if (xStreamBufferSend(playBuffer, pcm, bytes, pdMS_TO_TICKS(3000)) < bytes) {
      Console.println("direct: playback buffer full, audio dropped");
    }
    p += chars;
  }
}

void handleOaiMessage(const char* msg, size_t len) {
  if (strstr(msg, "\"response.output_audio.delta\"")) {
    playDelta(msg);
    return;
  }
  JsonDocument filter;
  filter["type"] = true;
  filter["transcript"] = true;
  filter["call_id"] = true;
  filter["name"] = true;
  filter["arguments"] = true;
  filter["error"] = true;
  JsonDocument ev;
  if (deserializeJson(ev, msg, len, DeserializationOption::Filter(filter))) return;
  const char* type = ev["type"] | "";
  if (strcmp(type, "response.output_audio_transcript.done") == 0) {
    Console.printf("EVE: %s\n", ev["transcript"] | "");
  } else if (strcmp(type, "input_audio_buffer.speech_started") == 0) {
    flushPlayback = true;
  } else if (strcmp(type, "response.created") == 0) {
    oaiResponding = true;
  } else if (strcmp(type, "response.done") == 0) {
    oaiResponding = false;
    if (oaiReplyPending) {
      oaiReplyPending = false;
      JsonDocument create;
      create["type"] = "response.create";
      sendOai(create);
    }
  } else if (strcmp(type, "response.function_call_arguments.done") == 0) {
    JsonDocument args;
    deserializeJson(args, ev["arguments"] | "{}");
    JsonDocument result;
    const char* name = ev["name"] | "";
    if (backend::verbose) Console.printf("direct: tool %s\n", name);
    if (toolHandler) {
      toolHandler(name, args.as<JsonObjectConst>(), result.to<JsonObject>());
    } else {
      result["error"] = "no tools on this robot";
    }
    String output;
    serializeJson(result, output);
    JsonDocument item;
    item["type"] = "conversation.item.create";
    item["item"]["type"] = "function_call_output";
    item["item"]["call_id"] = ev["call_id"];
    item["item"]["output"] = output;
    sendOai(item);
    if (oaiResponding) {
      oaiReplyPending = true;
    } else {
      JsonDocument create;
      create["type"] = "response.create";
      sendOai(create);
    }
  } else if (strcmp(type, "error") == 0) {
    String err;
    serializeJson(ev["error"], err);
    Console.printf("direct: OpenAI error %s\n", err.c_str());
  }
}

void directLoop() {
  size_t len;
  const char* msg;
  int handled = 0;
  while (handled++ < 8 && (msg = oai.poll(len)) != nullptr) handleOaiMessage(msg, len);
  if (!oai.connected()) {
    Console.printf("direct: link closed (%s)\n", oai.error().c_str());
    endConversation();
    return;
  }
  // Mic audio, 100 ms per message, base64 in JSON.
  constexpr size_t kJsonBytes = 64 + kDirectSendBytes * 4 / 3 + 8;
  static uint8_t* pcm = psramBytes(kDirectSendBytes);
  static char* json = reinterpret_cast<char*>(psramBytes(kJsonBytes));
  while (xStreamBufferBytesAvailable(micBuffer) >= kDirectSendBytes) {
    const size_t bytes = xStreamBufferReceive(micBuffer, pcm, kDirectSendBytes, 0);
    const int head = snprintf(json, kJsonBytes, "{\"type\":\"input_audio_buffer.append\",\"audio\":\"");
    size_t b64 = 0;
    mbedtls_base64_encode(reinterpret_cast<unsigned char*>(json + head), kJsonBytes - head - 3, &b64, pcm, bytes);
    size_t n = head + b64;
    json[n++] = '"';
    json[n++] = '}';
    oai.sendText(json, n);
  }
}

void loadOpenAiSettings() {
  Preferences prefs;
  if (prefs.begin("oai", true)) {
    oaiKey = prefs.getString("key", "");
    oaiModel = prefs.getString("model", kDefaultModel);
    prefs.end();
  }
  if (oaiModel.isEmpty()) oaiModel = kDefaultModel;
}

void endConversation() {
  conversing = false;
  flushPlayback = true;
  if (direct) {
    direct = false;
    oai.close();
  }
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
  // Audio buffers in PSRAM: internal RAM is needed by TLS (mbedTLS allocates only internal memory), and the
  // direct mode did not get a TLS session with these 74 KB in internal RAM (2026-12-10).
  static StaticStreamBuffer_t playState, micState;
  playBuffer = xStreamBufferCreateStatic(kPlayBufferBytes, 1, psramBytes(kPlayBufferBytes + 1), &playState);
  micBuffer = xStreamBufferCreateStatic(kMicBufferBytes, 1, psramBytes(kMicBufferBytes + 1), &micState);
  xTaskCreate(micTask, "mic", 4096, nullptr, 5, nullptr);
  xTaskCreate(playTask, "play", 4096, nullptr, 5, nullptr);
  loadOpenAiSettings();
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
  if (!timeStarted) {
    configTzTime(kTimeZone, "pool.ntp.org", "time.google.com");
    timeStarted = true;
  }
  if (direct) {
    directLoop();
    if (direct && millis() - max(conversationStartMs, static_cast<uint32_t>(lastPlayMs)) > kIdleEndMs) {
      Console.println("direct: no reply for 60 s");
      endConversation();
    }
    return;  // the backend search would block the audio while it tries an address
  }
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
    if (!direct) ws.sendTXT("{\"t\":\"end\"}");
    endConversation();
  } else if (!connected && directReady()) {
    xStreamBufferReset(micBuffer);
    if (!startDirect()) return;
    direct = true;
    conversing = true;
    conversationStartMs = millis();
    Console.println("backend: conversation started (direct to OpenAI), talk now");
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
  if (!conversing) toggleConversation();
  if (direct) {
    JsonDocument item;
    item["type"] = "conversation.item.create";
    item["item"]["type"] = "message";
    item["item"]["role"] = "user";
    JsonObject part = item["item"]["content"].add<JsonObject>();
    part["type"] = "input_text";
    part["text"] = text;
    sendOai(item);
    JsonDocument create;
    create["type"] = "response.create";
    sendOai(create);
    return;
  }
  if (!connected) {
    Console.println("backend: not connected");
    return;
  }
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
bool directReady() { return !oaiKey.isEmpty() && WiFi.status() == WL_CONNECTED && !netcfg::inSetup(); }

bool inDirect() { return direct; }

void openaiCommand(String arg) {
  arg.trim();
  if (!arg.isEmpty()) {
    JsonDocument in;
    if (deserializeJson(in, arg)) {
      Console.println("@openai {\"error\":\"bad JSON\"}");
      return;
    }
    Preferences prefs;
    prefs.begin("oai", false);
    if (in["key"].is<const char*>()) {
      String key = in["key"].as<const char*>();
      key.trim();
      oaiKey = key;
      prefs.putString("key", oaiKey);
    }
    if (in["model"].is<const char*>()) {
      String model = in["model"].as<const char*>();
      model.trim();
      oaiModel = model.isEmpty() ? String(kDefaultModel) : model;
      prefs.putString("model", oaiModel);
    }
    prefs.end();
  }
  // Never the key itself: only whether one is saved and its last 4 characters.
  JsonDocument out;
  out["key_set"] = !oaiKey.isEmpty();
  if (oaiKey.length() > 8) out["key_end"] = oaiKey.substring(oaiKey.length() - 4);
  out["model"] = oaiModel;
  out["mode"] = connected ? "backend" : (directReady() ? "direct" : "none");
  Console.print("@openai ");
  serializeJson(out, Console);
  Console.println();
}
}  // namespace backend
