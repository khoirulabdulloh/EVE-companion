// Phase 1: eyes demo. Code-drawn eyes blink and glance around; on the 16 MB builds (C5, S3), expression
// images from the `expr` flash partition are played one after another when present.
// Bench tests over the serial monitor: d = display colors, b = display colors over software SPI, p = display pin blink, k = SPI activity, t = tone, l = mic level, r = record 3 s and play back,
// s = I2C sensor readings on/off (printed every second), f = frame time and free heap on/off (every 5 s),
// v = link status lines on/off, h = list commands, c = start/end a conversation (also touch pad 1),
// any longer line = say something to EVE in writing (starts a conversation if needed).
// Each command is a single letter followed by Enter.
// Voice, emotions and idle behaviors come in later tasks (see PLAN.md).
#include <Arduino.h>

#include "audio.h"
#include "backend.h"
#include "eyes.h"
#include "pins.h"
#include "sensors.h"
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
#include "expressions.h"
Expressions expressions;
int demoExpression = 0;
uint32_t nextExpressionMs = 0;
#endif

Eyes eyes;
uint32_t nextBlinkMs = 0;
uint32_t nextLookMs = 0;
uint32_t nextReportMs = 0;
bool sensorReport = false;  // I2C sensor readings every second, toggled with s
bool frameReport = false;  // "last frame / free heap" every 5 s, toggled with f
uint32_t nextSensorMs = 0;
bool touch1Was = false;

// The tests block the eyes while they run; that is fine for a bench check.
void playTone() {
  int16_t block[256];
  uint32_t phase = 0;
  for (uint32_t sent = 0; sent < AUDIO_RATE / 2; sent += 256) {  // 0.5 s at 440 Hz, about 1/8 full scale
    for (int i = 0; i < 256; i++, phase++) block[i] = 4000 * sinf(2 * PI * 440 * phase / AUDIO_RATE);
    audio::write(block, 256);
  }
  Serial.println("tone: done");
}

void printMicLevel() {
  int16_t block[1600];  // 100 ms
  for (int n = 0; n < 30; n++) {
    const size_t got = audio::read(block, 1600);
    int peak = 0;
    float sum = 0;
    for (size_t i = 0; i < got; i++) {
      peak = max(peak, abs(block[i]));
      sum += float(block[i]) * block[i];
    }
    Serial.printf("mic: %u samples, rms %.0f, peak %d\n", got, got ? sqrtf(sum / got) : 0.0f, peak);
  }
}

void recordAndPlay() {
  const size_t count = AUDIO_RATE * 3;
  int16_t* rec = static_cast<int16_t*>(malloc(count * sizeof(int16_t)));
  if (!rec) {
    Serial.println("record: out of memory");
    return;
  }
  Serial.println("record: speak now (3 s)");
  const size_t got = audio::read(rec, count);
  Serial.printf("record: %u samples, playing back\n", got);
  audio::write(rec, got);
  free(rec);
  Serial.println("record: done");
}

// Re-initializes the display at a slow 4 MHz (rules out long wires) and fills solid colors.
// Stays at 4 MHz until reset.
void displayTest() {
  Adafruit_ST7789& tft = eyes.tft();
  tft.setSPISpeed(4000000);
  tft.sendCommand(ST77XX_SWRESET);
  delay(150);
  tft.sendCommand(ST77XX_SLPOUT);
  delay(500);
  const uint8_t colmod = 0x55;  // 16-bit color
  tft.sendCommand(ST77XX_COLMOD, &colmod, 1);
  tft.sendCommand(ST77XX_INVON);
  tft.sendCommand(ST77XX_NORON);
  tft.sendCommand(ST77XX_DISPON);
  delay(100);
  tft.setRotation(1);
  const uint16_t colors[] = {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE, ST77XX_WHITE};
  const char* names[] = {"red", "green", "blue", "white"};
  for (int i = 0; i < 4; i++) {
    Serial.printf("display: %s\n", names[i]);
    tft.fillScreen(colors[i]);
    delay(1500);
  }
  Serial.println("display: done (SPI stays at 4 MHz until reset)");
}

// Wiring check: each display signal pin blinks slowly (1 s high, 1 s low, 4 times) so it can be
// followed with a multimeter at the display module. Restarts afterwards to give the pins back to SPI.
void displayPinTest() {
  const int pins[] = {PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC};
  const char* names[] = {"SCLK", "MOSI/DIN", "CS", "DC"};
  for (int i = 0; i < 4; i++) {
    Serial.printf("pin test: %s (GPIO %d) blinking, measure at the display module\n", names[i], pins[i]);
    pinMode(pins[i], OUTPUT);
    for (int n = 0; n < 4; n++) {
      digitalWrite(pins[i], HIGH);
      delay(1000);
      digitalWrite(pins[i], LOW);
      delay(1000);
    }
  }
  Serial.println("pin test: done, restarting");
  delay(100);
  ESP.restart();
}

// SPI activity check: sends full-screen fills nonstop for 10 s. A multimeter on SCLK at the display
// should read about half the supply (~1.5 V) while it runs, CS close to 0 V; 0 V or 3.3 V on SCLK
// means the SPI peripheral is not driving the pin.
void displaySpiActivityTest() {
  Serial.println("spi test: sending frames for 10 s, measure SCLK and CS at the display module");
  const uint32_t end = millis() + 10000;
  uint32_t frames = 0;
  while (millis() < end) {
    eyes.tft().fillScreen((frames++ & 1) ? ST77XX_RED : ST77XX_BLUE);
  }
  Serial.printf("spi test: done, %u frames\n", frames);
}

// Software SPI check: bit-bangs the same pins instead of using the SPI peripheral, then fills colors.
// An image here but not with `d` points at the SPI peripheral setup; nothing here either points at the
// module (RST, power, controller). Restarts afterwards to give the pins back to the SPI peripheral.
void displaySoftSpiTest() {
  SPI.end();
  Adafruit_ST7789 soft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_MOSI, PIN_TFT_SCLK, PIN_TFT_RST);
  Serial.println("soft spi: init");
  soft.init(240, 320);
  soft.setRotation(1);
  const uint16_t colors[] = {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE, ST77XX_WHITE};
  const char* names[] = {"red", "green", "blue", "white"};
  for (int i = 0; i < 4; i++) {
    Serial.printf("soft spi: %s\n", names[i]);
    soft.fillScreen(colors[i]);
    delay(1500);
  }
  Serial.println("soft spi: done, restarting");
  delay(100);
  ESP.restart();
}

// Serial input is line based: a single letter + Enter runs a bench test, any longer line is a
// message to EVE (a leading > is optional). The serial monitor sends either the whole line at once
// (Arduino IDE; set the line ending to Newline) or one character per key press (pio device monitor).
String serialLine;

void printHelp() {
  const auto onOff = [](bool on) { return on ? "on" : "off"; };
  Serial.println("Commands (letter + Enter); any longer line is a message to EVE:");
  Serial.println("  c  start/end a conversation (also touch pad 1)");
  Serial.printf("  s  sensor readings every second (%s)\n", onOff(sensorReport));
  Serial.printf("  f  frame time, free heap, expression timing (%s)\n", onOff(frameReport));
  Serial.printf("  v  link status: WiFi, connect, reply done (%s)\n", onOff(backend::verbose));
  Serial.println("  t tone, l mic level, r record and play back (not during a conversation)");
  Serial.println("  d display test, b software SPI display test, p display pin blink, k SPI activity");
}

void runCommand(char key) {
  // The conversation tasks own the mic and speaker; a second reader breaks the I2S RX channel.
  if (backend::inConversation() && strchr("tlr", key)) {
    Serial.println("end the conversation first (c)");
    return;
  }
  switch (key) {
    case 'b': displaySoftSpiTest(); break;
    case 'c': backend::toggleConversation(); return;
    case 'd': displayTest(); break;
    case 'k': displaySpiActivityTest(); break;
    case 'p': displayPinTest(); break;
    case 's': sensorReport = !sensorReport; return;
    case 'f': frameReport = !frameReport; return;
    case 'v': backend::verbose = !backend::verbose; return;
    case 'h': printHelp(); return;
    case 't': playTone(); break;
    case 'l': printMicLevel(); break;
    case 'r': recordAndPlay(); break;
    default: Serial.printf("unknown command '%c'\n", key); return;
  }
  eyes.invalidate();
}

void handleSerial() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\r' && c != '\n') {
      serialLine += c;
      continue;
    }
    serialLine.trim();
    if (serialLine.startsWith(">")) serialLine.remove(0, 1);
    serialLine.trim();
    if (serialLine.length() == 1) {
      runCommand(serialLine[0]);
    } else if (serialLine.length() > 1) {
      backend::sendText(serialLine.c_str());
    }
    serialLine = "";
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EVE Main boot | chip: %s\n", ESP.getChipModel());
  if (!eyes.begin()) {
    Serial.println("Eyes: frame buffer allocation failed");
  }
  Serial.printf("Audio: %s | type h + Enter for commands\n",
                audio::begin() ? "ok" : "I2S init failed");
  sensors::begin();
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  Serial.printf("Expressions found: %d\n", expressions.begin());
  nextExpressionMs = millis() + 4000;
#endif
  pinMode(PIN_TOUCH_1, INPUT);  // TTP223, active high
  backend::begin();
}

void loop() {
  if (Serial.available()) handleSerial();
  backend::loop();
  const bool touch1 = digitalRead(PIN_TOUCH_1) == HIGH;
  if (touch1 && !touch1Was) backend::toggleConversation();
  touch1Was = touch1;
  const uint32_t now = millis();
  if (sensorReport && now >= nextSensorMs) {
    sensors::print();
    nextSensorMs = now + 1000;
  }
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  // The expression demo blocks for about a second, too long while a conversation streams audio.
  if (expressions.count() > 0 && now >= nextExpressionMs && !backend::inConversation()) {
    const int frames = expressions.frameCount(demoExpression);
    const uint32_t t0 = millis();
    for (int f = 0; f < frames; f++) {
      expressions.drawFrame(eyes.tft(), demoExpression, f);
      delay(150);
    }
    if (frameReport) Serial.printf("expression %d: %d frames in %u ms\n", demoExpression, frames, millis() - t0);
    demoExpression = (demoExpression + 1) % expressions.count();
    eyes.invalidate();
    nextExpressionMs = millis() + 4000;
    return;
  }
#endif
  if (now >= nextBlinkMs) {
    eyes.blink();
    nextBlinkMs = now + random(2500, 6000);
  }
  if (now >= nextLookMs) {
    eyes.setLookAt(random(-100, 101) / 100.0f, random(-100, 101) / 100.0f);
    nextLookMs = now + random(1200, 3500);
  }
  eyes.update(now);
  if (frameReport && now >= nextReportMs) {
    Serial.printf("last frame: %.1f ms, free heap: %u\n", eyes.lastFrameMs(), ESP.getFreeHeap());
    nextReportMs = now + 5000;
  }
}
