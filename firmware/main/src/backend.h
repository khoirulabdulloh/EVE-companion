// WiFi + WebSocket link to the Python backend: streams mic audio up and plays reply audio.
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

void begin(ToolHandler onTool, HelloHandler onHello);
void loop();                // call every loop iteration
void toggleConversation();  // start or end a conversation (touch pad 1 or serial key c)
bool inConversation();
bool isConnected();               // WebSocket link to the backend is up
String address();                 // "host:port (mdns|saved)" in use; empty before the backend was found
void findBackendAgain();          // look the backend up again now (after its saved address changed)
void sendText(const char* text);  // typed message to EVE; starts a conversation if needed
}  // namespace backend
