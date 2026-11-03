#include "ota.h"

#include <ArduinoJson.h>
#include <Update.h>

#include "console.h"

namespace ota {
namespace {
bool running = false;
size_t expected = 0;
size_t received = 0;

void answer(JsonDocument& doc) {
  Console.print("@ota ");
  serializeJson(doc, Console);
  Console.println();
}

void fail(const char* why) {
  JsonDocument doc;
  doc["ok"] = false;
  doc["error"] = why;
  answer(doc);
}
}  // namespace

void runCommand(const String& cmd) {
  if (cmd.startsWith("begin")) {
    JsonDocument in;
    deserializeJson(in, cmd.substring(5));
    const size_t size = in["size"] | 0;
    if (running) Update.abort();
    running = false;
    if (size == 0 || !Update.begin(size, U_FLASH)) {
      fail(size == 0 ? "no size" : Update.errorString());
      return;
    }
    running = true;
    expected = size;
    received = 0;
    Console.printf("ota: receiving %u bytes\n", size);
    JsonDocument doc;
    doc["ready"] = true;
    answer(doc);
  } else if (cmd == "end") {
    if (!running) return fail("no update running");
    running = false;
    if (received != expected || !Update.end(true)) {  // end() checks the image before it is used
      fail(received != expected ? "image incomplete" : Update.errorString());
      return;
    }
    JsonDocument doc;
    doc["ok"] = true;
    answer(doc);
    Console.println("ota: done, restarting into the new firmware");
    delay(1000);  // let the answer go out
    ESP.restart();
  } else if (cmd == "abort") {
    abort("aborted");
  } else {
    fail("unknown ota command");
  }
}

void write(const uint8_t* data, size_t size) {
  if (!running) return;
  if (Update.write(const_cast<uint8_t*>(data), size) != size) {
    abort(Update.errorString());
    return;
  }
  received += size;
  JsonDocument doc;
  doc["got"] = received;
  answer(doc);
}

bool active() { return running; }

void abort(const char* why) {
  if (!running) return;
  running = false;
  Update.abort();
  Console.printf("ota: stopped (%s)\n", why);
  fail(why);
}
}  // namespace ota
