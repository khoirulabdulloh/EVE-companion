// Host-side check: protocol tests + raw frame dump for preview GIFs.
// g++ -O2 -std=c++17 -Isrc tools/host_preview.cpp src/canvas.cpp src/faces.cpp src/protocol.cpp -o preview
// ./preview <outdir>   (writes <face>.raw: 20 frames of 320x240 RGB565 little-endian)
#include <cstdio>
#include <cstring>
#include <cassert>
#include <string>
#include "canvas.h"
#include "faces.h"
#include "protocol.h"

static void tests() {
  using namespace proto;
  Command c;
  assert(parse("PING", &c) && c.kind == Kind::Ping);
  assert(parse("FACE:happy", &c) && c.kind == Kind::Face && c.face == Face::Happy);
  assert(parse("face:Curious", &c) && c.face == Face::Curious);
  assert(!parse("FACE:angry", &c));
  assert(parse("TALK:1", &c) && c.a == 1);
  assert(parse("LOOK:-120,40", &c) && c.a == -100 && c.b == 40);
  assert(!parse("LOOK:5", &c));
  assert(parse("BRIGHT:55", &c) && c.a == 55);
  assert(parse("TEXT:Halo Khoirul", &c) && strcmp(c.text, "Halo Khoirul") == 0);
  assert(parse("TEXT:", &c) && c.text[0] == 0);
  assert(!parse("HELLO", &c));
  LineReader r;
  const char *in = "\xff\x00garb\nFACE:sad\r\n";
  int lines = 0;
  for (size_t i = 0; i < 17; i++) if (r.feed(in[i])) { lines++; if (lines == 2) assert(strcmp(r.line(), "FACE:sad") == 0); }
  assert(lines == 2);
  std::string big(100, 'A'); big += "\nPING\n";
  lines = 0;
  for (char ch : big) if (r.feed(ch)) { lines++; assert(strcmp(r.line(), "PING") == 0); }
  assert(lines == 1);
  printf("protocol tests ok\n");
}

int main(int argc, char **argv) {
  tests();
  if (argc < 2) return 0;
  Canvas8 cv(320, 240);
  uint16_t pal[16];
  struct V { const char *name; proto::Face f; bool talk = false, sleep = false, lost = false; const char *cap = nullptr; };
  V vs[] = {
      {"neutral", proto::Face::Neutral}, {"happy", proto::Face::Happy}, {"sad", proto::Face::Sad},
      {"sleepy", proto::Face::Sleepy}, {"confused", proto::Face::Confused}, {"cool", proto::Face::Cool},
      {"crying", proto::Face::Crying}, {"tasty", proto::Face::Tasty}, {"curious", proto::Face::Curious},
      {"talking", proto::Face::Neutral, true}, {"asleep", proto::Face::Neutral, false, true},
      {"caption", proto::Face::Happy, false, false, true, "Halo! Saya EVE, senang bertemu kamu."},
  };
  for (auto &v : vs) {
    std::string p = std::string(argv[1]) + "/" + v.name + ".raw";
    FILE *f = fopen(p.c_str(), "wb");
    FaceState s;
    s.face = v.f; s.talking = v.talk; s.asleep = v.sleep; s.linkLost = v.lost;
    s.caption = v.cap ? v.cap : "";
    s.faceSinceMs = 0;
    for (int i = 0; i < 40; i++) {
      uint32_t now = 1000 + i * 80;
      drawFace(cv, s, now, pal);
      for (int y = 0; y < 240; y++) {
        const uint8_t *row = cv.row(y);
        for (int x = 0; x < 320; x++) fwrite(&pal[row[x]], 2, 1, f);
      }
    }
    fclose(f);
  }
  return 0;
}
