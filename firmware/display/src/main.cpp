// EVE display board (ESP32-WROOM-32 + Waveshare 2inch ST7789V LCD).
//
// Draws EVE's face and follows the commands Main sends over the serial link
// (protocol.h). The same commands typed into the USB serial monitor
// (115200, newline) work too, so the board can be tested without Main.
// Extra USB-only commands:
//   demo          cycle through every face (any FACE/SLEEP/WAKE stops it)
//   bars          colour bars for 3 s (wiring / colour order check)
//   rot <0..3>    panel orientation (0 normal, 1 = 180 deg, 2/3 mirrored), saved
//   bgr <0|1>     swap red and blue, saved
//   inv <0|1>     colour inversion (INVON), saved
//   spi <MHz>     SPI clock 1..80, saved (default 40)
//   info          status line
#include <Arduino.h>
#include <Preferences.h>

#include "canvas.h"
#include "faces.h"
#include "pins.h"
#include "protocol.h"
#include "st7789.h"
#include "version.h"

namespace {

constexpr uint32_t kFrameMs = 40;          // ~25 fps cap; a full push takes ~35 ms at 40 MHz
constexpr uint32_t kCaptionMs = 8000;
constexpr uint32_t kLookHoldMs = 3000;     // LOOK keeps the gaze this long, then idle wander
constexpr uint32_t kDemoMs = 3500;
constexpr uint8_t kSleepBacklightPct = 12;

St7789 lcd;
Canvas8 *canvas = nullptr;
uint16_t palette[16];
FaceState face;
char captionBuf[proto::kMaxText + 1] = "";
uint32_t captionUntil = 0, lookUntil = 0, lastLinkMs = 0, demoSince = 0;
bool linkEver = false, demo = false;
uint8_t brightPct = 100;
uint32_t linkLines = 0, badLines = 0, frames = 0, pushMsSum = 0;

proto::LineReader linkReader, usbReader;
Preferences prefs;

void setBacklight(uint8_t pct) { ledcWrite(PIN_LCD_BL, (uint32_t)pct * 255 / 100); }

void applyBacklight() { setBacklight(face.asleep ? (brightPct * kSleepBacklightPct + 50) / 100 : brightPct); }

void setFace(proto::Face f) {
  if (f != face.face) {
    face.face = f;
    face.faceSinceMs = millis();
  }
}

void apply(const proto::Command &c) {
  using proto::Kind;
  switch (c.kind) {
    case Kind::Ping: break;
    case Kind::Face: demo = false; setFace(c.face); break;
    case Kind::Talk: face.talking = c.a != 0; break;
    case Kind::Text:
      strncpy(captionBuf, c.text, sizeof captionBuf - 1);
      captionUntil = captionBuf[0] ? millis() + kCaptionMs : 0;
      break;
    case Kind::Sleep:
      demo = false;
      if (!face.asleep) { face.asleep = true; face.talking = false; face.faceSinceMs = millis(); applyBacklight(); }
      break;
    case Kind::Wake:
      demo = false;
      if (face.asleep) { face.asleep = false; face.faceSinceMs = millis(); applyBacklight(); }
      break;
    case Kind::Look:
      face.lookX = c.a / 100.0f;
      face.lookY = c.b / 100.0f;
      face.lookActive = true;
      lookUntil = millis() + kLookHoldMs;
      break;
    case Kind::Bright: brightPct = c.a; applyBacklight(); break;
    default: break;
  }
}

void printInfo() {
  Serial.printf("eve-display %s | link %s (%lu lines, %lu bad) | face %s%s%s | spi %lu MHz | %.1f ms/frame | heap %u\n",
                EVE_DISPLAY_FW_VERSION, face.linkLost ? "LOST" : "ok", (unsigned long)linkLines,
                (unsigned long)badLines, proto::faceName(face.face), face.talking ? " talking" : "",
                face.asleep ? " ASLEEP" : "", (unsigned long)(lcd.speed() / 1000000),
                frames ? (float)pushMsSum / frames : 0.0f, ESP.getFreeHeap());
}

bool usbCommand(const char *line) {
  int v;
  if (strcmp(line, "demo") == 0) { demo = true; demoSince = millis(); face.asleep = false; applyBacklight(); return true; }
  if (strcmp(line, "info") == 0) { printInfo(); return true; }
  if (strcmp(line, "bars") == 0) { lcd.colorBars(); delay(3000); return true; }
  if (sscanf(line, "rot %d", &v) == 1) {
    prefs.putUChar("rot", v & 3); lcd.setRotation(v & 3);
    Serial.printf("rotation %d saved\n", v & 3); return true;
  }
  if (sscanf(line, "bgr %d", &v) == 1 || sscanf(line, "inv %d", &v) == 1) {
    prefs.putBool(line[0] == 'b' ? "bgr" : "inv", v != 0);
    Serial.println("saved, restarting");
    delay(100);
    ESP.restart();
    return true;
  }
  if (sscanf(line, "spi %d", &v) == 1 && v >= 1 && v <= 80) {
    prefs.putUChar("spi", v); lcd.setSpeed(v * 1000000UL);
    Serial.printf("SPI %d MHz saved\n", v); return true;
  }
  return false;
}

void handleLine(const char *line, bool fromLink) {
  proto::Command c;
  if (proto::parse(line, &c)) {
    apply(c);
    if (fromLink) { linkLines++; lastLinkMs = millis(); linkEver = true; }
    else Serial.printf("ok %s\n", line);
    return;
  }
  if (fromLink) {
    badLines++;   // still proves the wire works
    lastLinkMs = millis();
    linkEver = true;
    return;
  }
  if (!usbCommand(line)) Serial.printf("? %s  (FACE:<name> TALK:0/1 TEXT:.. SLEEP WAKE LOOK:x,y BRIGHT:n demo bars rot spi info)\n", line);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);
  delay(200);
  Serial.printf("\nEVE display board %s | LCD SCLK %d MOSI %d CS %d DC %d RST %d BL %d | link RX GPIO%d\n",
                EVE_DISPLAY_FW_VERSION, PIN_LCD_SCLK, PIN_LCD_MOSI, PIN_LCD_CS, PIN_LCD_DC, PIN_LCD_RST,
                PIN_LCD_BL, PIN_LINK_RX);
  Serial2.printf("HELLO eve-display %s\n", EVE_DISPLAY_FW_VERSION);

  prefs.begin("display", false);
  ledcAttach(PIN_LCD_BL, 5000, 8);
  setBacklight(0);
  lcd.begin(prefs.getUChar("spi", 40) * 1000000UL, prefs.getUChar("rot", 0), prefs.getBool("bgr", false),
            prefs.getBool("inv", true));
  canvas = new Canvas8(lcd.width(), lcd.height());
  if (!canvas->ok()) {
    Serial.println("frame buffer allocation failed (76.8 KB)");
    lcd.colorBars();
  }
  face.faceSinceMs = millis();
  applyBacklight();
  Serial.println("type demo, bars or info (USB), or protocol lines like FACE:happy");
}

void loop() {
  while (Serial2.available()) {
    if (linkReader.feed((char)Serial2.read())) handleLine(linkReader.line(), true);
  }
  while (Serial.available()) {
    if (usbReader.feed((char)Serial.read())) handleLine(usbReader.line(), false);
  }
  const uint32_t now = millis();
  face.linkLost = !linkEver || now - lastLinkMs > proto::kLinkTimeoutMs;
  if (face.lookActive && (int32_t)(now - lookUntil) > 0) face.lookActive = false;
  if (captionUntil && (int32_t)(now - captionUntil) > 0) { captionBuf[0] = 0; captionUntil = 0; }
  face.caption = captionBuf;
  if (demo) {
    proto::Face f = (proto::Face)(((now - demoSince) / kDemoMs) % (uint32_t)proto::Face::Count);
    setFace(f);
    face.talking = false;
  }

  static uint32_t nextFrame = 0;
  if (!canvas->ok() || (int32_t)(now - nextFrame) < 0) return;
  nextFrame = now + kFrameMs;
  drawFace(*canvas, face, now, palette);
  const uint32_t t0 = millis();
  lcd.push(*canvas, palette);
  pushMsSum += millis() - t0;
  if (++frames >= 250) { frames = 0; pushMsSum = 0; }
}
