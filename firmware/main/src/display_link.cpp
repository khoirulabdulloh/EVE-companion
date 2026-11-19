#include "display_link.h"

#include <Arduino.h>
#include <string.h>

#include "console.h"
#include "pins.h"

namespace display {
namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint32_t kTickHz = 10000000;  // 10 MHz RMT tick: 86.8 ticks per bit
constexpr uint32_t kHeartbeatMs = 1000;
constexpr size_t kMaxLine = 80;
constexpr uint32_t kRawPauseMs = 10000;

bool ok = false;
uint32_t sent = 0;
uint32_t nextBeatMs = 0;
char lastFace[16] = "";
bool lastAsleep = false, lastTalking = false, haveState = false;
uint32_t pausedUntilMs = 0;  // after a raw line (#lcd): automatic updates wait, so the test is not overwritten

// One byte = start bit, 8 data bits LSB first, stop bit; each bit is one half of an RMT symbol.
// Bit widths alternate 87/87/86... so the average stays at 86.8 ticks.
rmt_data_t symbols[(kMaxLine + 1) * 5];

void sendRaw(const char *s, size_t n) {
  if (!ok || n == 0) return;
  if (n > kMaxLine + 1) n = kMaxLine + 1;
  size_t half = 0;
  uint32_t acc = 0;  // fractional tick accumulator, in 1/kBaud units
  auto put = [&](bool level) {
    acc += kTickHz;
    uint16_t ticks = acc / kBaud;
    acc -= ticks * kBaud;
    rmt_data_t &sym = symbols[half / 2];
    if (half % 2 == 0) {
      sym.level0 = level;
      sym.duration0 = ticks;
    } else {
      sym.level1 = level;
      sym.duration1 = ticks;
    }
    half++;
  };
  for (size_t i = 0; i < n; i++) {
    const uint8_t b = (uint8_t)s[i];
    put(false);
    for (int bit = 0; bit < 8; bit++) put(b & (1 << bit));
    put(true);
  }
  rmtWrite(PIN_DISPLAY_TX, symbols, half / 2, RMT_WAIT_FOR_EVER);
}

void line(const char *s) {
  char buf[kMaxLine + 2];
  size_t n = strnlen(s, kMaxLine);
  memcpy(buf, s, n);
  buf[n++] = '\n';
  sendRaw(buf, n);
  sent++;
}

void sendState(const char *face, bool asleep, bool talking) {
  char buf[32];
  if (asleep) {
    line("SLEEP");
  } else {
    line("WAKE");
    snprintf(buf, sizeof buf, "FACE:%s", face);
    line(buf);
    line(talking ? "TALK:1" : "TALK:0");
  }
}

}  // namespace

void begin() {
  if (PIN_DISPLAY_TX < 0) return;
  ok = rmtInit(PIN_DISPLAY_TX, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, kTickHz);
  if (!ok) {
    Console.printf("display: RMT init failed on GPIO %d\n", PIN_DISPLAY_TX);
    return;
  }
  rmtSetEOT(PIN_DISPLAY_TX, 1);  // UART idles high between bytes and lines
  // The pin may have been low until now: an all-high symbol settles the line, then a newline ends any garbage.
  rmt_data_t idle = {};
  idle.level0 = 1;
  idle.duration0 = 2000;
  idle.level1 = 1;
  idle.duration1 = 2000;
  rmtWrite(PIN_DISPLAY_TX, &idle, 1, RMT_WAIT_FOR_EVER);
  sendRaw("\n", 1);
  Console.printf("display: link on GPIO %d (TX only, %lu baud)\n", PIN_DISPLAY_TX, (unsigned long)kBaud);
}

bool ready() { return ok; }

void update(uint32_t now, const char *face, bool asleep, bool talking) {
  if (!ok) return;
  if (pausedUntilMs != 0) {
    if ((int32_t)(now - pausedUntilMs) < 0) return;
    pausedUntilMs = 0;
    haveState = false;  // send everything again
  }
  if (!face || !face[0]) face = "neutral";
  const bool changed = !haveState || asleep != lastAsleep || talking != lastTalking || strcmp(face, lastFace) != 0;
  if (!changed && (int32_t)(now - nextBeatMs) < 0) return;
  if (changed && haveState) {
    // Only what changed, so a face change is not delayed by the rest.
    if (asleep != lastAsleep) {
      sendState(face, asleep, talking);
    } else if (!asleep) {
      char buf[32];
      if (strcmp(face, lastFace) != 0) {
        snprintf(buf, sizeof buf, "FACE:%s", face);
        line(buf);
      }
      if (talking != lastTalking) line(talking ? "TALK:1" : "TALK:0");
    }
  } else {
    sendState(face, asleep, talking);
  }
  strncpy(lastFace, face, sizeof lastFace - 1);
  lastAsleep = asleep;
  lastTalking = talking;
  haveState = true;
  nextBeatMs = now + kHeartbeatMs;
}

void text(const char *caption) {
  char buf[kMaxLine + 1];
  snprintf(buf, sizeof buf, "TEXT:%s", caption ? caption : "");
  line(buf);
}

void sendLine(const char *s) {
  line(s);
  pausedUntilMs = millis() + kRawPauseMs;
  if (pausedUntilMs == 0) pausedUntilMs = 1;
}

uint32_t linesSent() { return sent; }

}  // namespace display
