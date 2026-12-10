// WiFi + WebSocket link to the Python backend: streams mic audio up and plays reply audio. Without a backend,
// a saved OpenAI key lets conversations go straight to the OpenAI Realtime API (direct mode).
// Protocol: backend/README.md. WiFi and backend address come from netcfg (setup page, or secrets.h
// defaults); without them the setup page opens and the rest of the firmware runs as before.
#pragma once

#include <ArduinoJson.h>

namespace backend {
extern bool verbose;  // link status lines (WiFi, connect, reply done); EVE: lines and errors always print
// Runs one tool call from the model; fill result with the outcome ({"ok":true,...} or {"error":"..."}).
using ToolHandler = void (*)(const char* name, JsonObjectConst args, JsonObject result);
// Adds what this robot offers to the hello message sent on connect (e.g. its expression names).
using HelloHandler = void (*)(JsonObject hello);
// Any other message from the backend, e.g. {"t":"name"} or {"t":"profile"}; kind is its "t".
using MessageHandler = void (*)(const char* kind, JsonObjectConst msg);

void begin(ToolHandler onTool, HelloHandler onHello, MessageHandler onMessage);
void loop();                // call every loop iteration
void toggleConversation();  // start or end a conversation (touch pad 1 or serial key c)
bool inConversation();
bool isSpeaking();                // EVE's reply audio is playing (in a conversation)
float speechLevel();              // loudness of the reply now playing, 0..1 (0 when silent)
bool isConnected();               // WebSocket link to the backend is up
String address();                 // "host:port (mdns|saved)" in use; empty before the backend was found
void findBackendAgain();          // look the backend up again now (after its saved address changed)
void sendText(const char* text);  // typed message to EVE; starts a conversation if needed
bool send(JsonDocument& msg);     // a JSON message to the backend; false when not connected
// Direct mode (no backend): conversations go straight to OpenAI Realtime with the key saved by #openai.
bool directReady();               // a key is saved and WiFi is up, so a conversation can start without the backend
bool inDirect();                  // the conversation now running is in direct mode
// "#openai" shows the settings, "#openai {key, model}" saves them (empty key = direct mode off).
// Answer: @openai {key_set, key_end, model, mode}; never the key itself.
void openaiCommand(String arg);
}  // namespace backend
