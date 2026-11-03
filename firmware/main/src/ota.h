#pragma once

#include <Arduino.h>

// Firmware update over WiFi: the dashboard sends "#ota begin {"size":N}", then the app image (firmware.bin)
// as binary WebSocket messages, each answered with @ota {"got":bytes}, then "#ota end". The image goes to
// the other app slot (partitions_s3_16mb.csv); EVE restarts into it, and keeps the old one if it is bad.
namespace ota {
void runCommand(const String& cmd);  // "begin {...}", "end", "abort"
void write(const uint8_t* data, size_t size);
void loop();         // restarts once an update is in and its answer went out
bool active();
const char* slot();  // running app slot: "app0" or "app1"
void abort(const char* why);
}  // namespace ota
