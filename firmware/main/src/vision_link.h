// UART link to the Vision board (protocol: firmware/vision/README.md). Phase 3 bench step: prints
// what Vision sends and forwards JSON commands typed on the serial monitor. No behavior yet.
#pragma once

namespace vision {
extern bool verbose;  // print face/lost/heartbeat events (replies, errors and online/offline always print)

void begin();
void loop();                   // call every loop iteration
void send(const char* json);   // one command line, e.g. {"cmd":"ping"}
void printStatus();
}  // namespace vision
