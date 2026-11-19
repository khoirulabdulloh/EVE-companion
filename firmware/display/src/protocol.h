// EVE display link protocol (Main ESP32-C5 -> display ESP32 WROOM).
//
// Physical: one wire Main TX (GPIO8, software UART) -> WROOM RX2 (GPIO16),
// plus common GND. 115200 baud, 8N1, ASCII, one command per line ('\n';
// '\r' is ignored). Lines longer than kMaxLine are dropped. Unknown or
// malformed lines are ignored, so new commands can be added later without
// breaking an older display.
//
//   PING                 heartbeat, Main sends it every 1 s
//   FACE:<name>          neutral happy sad sleepy confused cool crying tasty,
//                        curious (listening)
//   TALK:1 / TALK:0      EVE is speaking (mouth moves) / stopped
//   TEXT:<text>          caption at the bottom (ASCII, max 60 chars,
//                        clears after 8 s); "TEXT:" alone clears it
//   SLEEP / WAKE         sleep screen (closed eyes, dim) / back to the face
//   LOOK:<x>,<y>         gaze, each -100..100 (0,0 = straight ahead)
//   BRIGHT:<0..100>      backlight percent while awake
//
// The display treats the link as lost after kLinkTimeoutMs without any
// line and then shows a small red dot in the corner (the face keeps going).
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace proto {

constexpr size_t kMaxLine = 80;
constexpr size_t kMaxText = 60;
constexpr uint32_t kLinkTimeoutMs = 5000;

enum class Face : uint8_t { Neutral, Happy, Sad, Sleepy, Confused, Cool, Crying, Tasty, Curious, Count };

const char *faceName(Face f);
bool faceFromName(const char *s, Face *out);

enum class Kind : uint8_t { None, Ping, Face, Talk, Text, Sleep, Wake, Look, Bright };

struct Command {
  Kind kind = Kind::None;
  Face face = Face::Neutral;
  int a = 0, b = 0;           // TALK: a; LOOK: a,b; BRIGHT: a
  char text[kMaxText + 1] = {0};
};

// Parse one complete line (without the newline). Returns false for unknown
// or malformed input.
bool parse(const char *line, Command *out);

// Collects bytes into lines.
class LineReader {
 public:
  // Feed one byte. Returns true when a complete line is ready in line().
  bool feed(char c);
  const char *line() const { return buf_; }
 private:
  char buf_[kMaxLine + 1] = {0};
  size_t len_ = 0;
  bool overflow_ = false;
};

}  // namespace proto
