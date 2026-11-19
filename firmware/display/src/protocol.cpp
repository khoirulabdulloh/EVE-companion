#include "protocol.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

namespace proto {

static const char *const kNames[] = {"neutral", "happy", "sad", "sleepy",
                                     "confused", "cool", "crying", "tasty",
                                     "curious"};

const char *faceName(Face f) {
  return (uint8_t)f < (uint8_t)Face::Count ? kNames[(uint8_t)f] : "?";
}

static bool eqNoCase(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

bool faceFromName(const char *s, Face *out) {
  for (uint8_t i = 0; i < (uint8_t)Face::Count; i++)
    if (eqNoCase(s, kNames[i])) { *out = (Face)i; return true; }
  return false;
}

static bool parseInt(const char *s, int lo, int hi, int *out, const char **end) {
  char *e;
  long v = strtol(s, &e, 10);
  if (e == s) return false;
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  *out = (int)v;
  if (end) *end = e;
  return true;
}

// "KEY:" prefix match (case-insensitive key). Returns argument start or null.
static const char *arg(const char *line, const char *key) {
  size_t n = strlen(key);
  for (size_t i = 0; i < n; i++)
    if (toupper((unsigned char)line[i]) != key[i]) return nullptr;
  return line[n] == ':' ? line + n + 1 : nullptr;
}

bool parse(const char *line, Command *out) {
  *out = Command();
  if (eqNoCase(line, "PING")) { out->kind = Kind::Ping; return true; }
  if (eqNoCase(line, "SLEEP")) { out->kind = Kind::Sleep; return true; }
  if (eqNoCase(line, "WAKE")) { out->kind = Kind::Wake; return true; }
  const char *a;
  if ((a = arg(line, "FACE"))) {
    if (!faceFromName(a, &out->face)) return false;
    out->kind = Kind::Face;
    return true;
  }
  if ((a = arg(line, "TALK"))) {
    if (!parseInt(a, 0, 1, &out->a, nullptr)) return false;
    out->kind = Kind::Talk;
    return true;
  }
  if ((a = arg(line, "TEXT"))) {
    size_t j = 0;
    for (; *a && j < kMaxText; a++)
      out->text[j++] = (*a >= 32 && *a < 127) ? *a : '?';
    out->text[j] = 0;
    out->kind = Kind::Text;
    return true;
  }
  if ((a = arg(line, "LOOK"))) {
    const char *e;
    if (!parseInt(a, -100, 100, &out->a, &e) || *e != ',') return false;
    if (!parseInt(e + 1, -100, 100, &out->b, nullptr)) return false;
    out->kind = Kind::Look;
    return true;
  }
  if ((a = arg(line, "BRIGHT"))) {
    if (!parseInt(a, 0, 100, &out->a, nullptr)) return false;
    out->kind = Kind::Bright;
    return true;
  }
  return false;
}

bool LineReader::feed(char c) {
  if (c == '\r') return false;
  if (c == '\n') {
    bool ok = !overflow_ && len_ > 0;
    buf_[len_] = 0;
    len_ = 0;
    overflow_ = false;
    return ok;
  }
  if ((unsigned char)c < 32 || (unsigned char)c > 126) return false;  // line noise
  if (len_ >= kMaxLine) { overflow_ = true; return false; }
  buf_[len_++] = c;
  return false;
}

}  // namespace proto
