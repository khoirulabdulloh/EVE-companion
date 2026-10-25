// WiFi + WebSocket link to the Python backend: streams mic audio up and plays reply audio.
// Protocol: backend/README.md. Credentials come from secrets.h (copy secrets.example.h); without it
// the link stays off and the rest of the firmware runs as before.
#pragma once

namespace backend {
extern bool verbose;  // link status lines (WiFi, connect, reply done); EVE: lines and errors always print
void begin();
void loop();                // call every loop iteration
void toggleConversation();  // start or end a conversation (touch pad 1 or serial key c)
bool inConversation();
void sendText(const char* text);  // typed message to EVE; starts a conversation if needed
}  // namespace backend
