// Phase 1: eyes demo. Code-drawn eyes blink and glance around; on the 16 MB builds (C5, S3), expression
// images from the `expr` flash partition (LCD build) are shown one after another. The OLED build
// (oled_faces.cpp) shows a curious face while EVE listens, a talking face while she speaks, and the
// demo of every face only on serial key x.
// Bench tests over the serial monitor: d = display colors, b = display colors over software SPI, p = display pin blink, k = SPI activity, x = slow hand-driven display test, y = display speed ladder, q = CLK or DIN check, z = display SPI speed sweep, t = tone, l = mic level, r = record 3 s and play back,
// s = I2C sensor readings on/off (printed every second), f = frame time and free heap on/off (every 5 s),
// v = link status lines on/off, h = list commands, c = start/end a conversation (also touch pad 1),
// u = Vision link status and face events on/off, w = LED ring test, a line starting with { = command to Vision,
// n = WiFi setup page (also touch pad 2 held for 5 s), g = head follows the face on/off,
// e = greet known faces by name on/off, m = head servo test,
// a line starting with # = web dashboard command (#status, #sensors, #scan, #net, #wifi, #backend, #name, #profile, #sleep, #mood),
// answered with one JSON line starting with @ (see runDashboardCommand),
// any longer line = say something to EVE in writing (starts a conversation if needed).
// Each command is a single letter followed by Enter.
// Voice, emotions and idle behaviors come in later tasks (see PLAN.md).
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_task_wdt.h>

#include "audio.h"
#include "backend.h"
#include "console.h"
#include "display_link.h"
#include "eyes.h"
#include "leds.h"
#include "netcfg.h"
#include "ota.h"
#include "pins.h"
#include "sensors.h"
#include "servos.h"
#include "version.h"
#include "vision_link.h"
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
#include "expressions.h"
Expressions expressions;
int demoExpression = 0;
uint32_t nextExpressionMs = 0;
int requestedExpression = -1;      // set by the set_expression tool, drawn by loop()
uint32_t requestedHoldMs = 0;      // how long to hold it (set_expression "seconds", default 6 s)
uint32_t expressionHoldUntil = 0;  // the code-drawn eyes stay hidden until then
constexpr uint32_t kExpressionHoldMs = 6000;
constexpr uint32_t kMaxExpressionHoldMs = 600000;  // 10 min (sleeping is the sleep tool, not a hold)
#if defined(EVE_DISPLAY_OLED)
int heldExpression = 0;     // the set_expression one, shown while expressionHoldUntil is set
int activeExpression = -1;  // the one being animated; -1 = the code-drawn idle eyes
int expressionFrame = 0;
uint32_t nextExpressionFrameMs = 0;
bool expressionDemo = false;  // idle: show every expression in turn (serial key x)
constexpr uint32_t kDemoHoldMs = 3200;  // two loops of the animation
#endif
#endif
// Asleep (the model's sleep tool, the idle timeout or #sleep now): sleeping face, no listening, no greeting,
// no time limit. Wakes on touch pad 1 (or key c), a typed message (dashboard chat), or sustained voice.
bool asleep = false;
uint32_t asleepSinceMs = 0;
bool spokeSinceAsleep = false;  // the good-night reply has started playing
constexpr uint32_t kSleepReplyWaitMs = 8000;  // stop listening by then even if no reply came
// Idle sleep: no conversation, touch, face from Vision or typed message for sleepTimeoutMin minutes. 0 = never.
// Kept in flash (NVS "eve"), set with #sleep (dashboard Control page).
uint16_t sleepTimeoutMin = 5;
constexpr uint16_t kMaxSleepTimeoutMin = 720;
uint32_t lastActivityMs = 0;
// Voice wake while asleep (no wake word engine): mic loudness per 20 ms block above voiceWakeRms, summed
// over about voiceWakeMs of sound (quiet blocks count down at half speed, so pauses between syllables are
// fine and a clap or a door is too short). A quiet room measured rms 150-300 (2026-11-03).
bool voiceWake = true;
uint16_t voiceWakeRms = 1000;
uint16_t voiceWakeMs = 400;
constexpr uint32_t kVoiceWakeQuietMs = 1500;  // after the conversation ends, so the reply's tail is not heard
uint32_t wakeListenFromMs = 0;  // 0 = not listening
int voicedMs = 0;
// Mood lights: the LED rings follow the face and voice (see kMoods). set_lights takes over until it is called
// with "auto" (or #mood {"on":true}); #mood {"on","brightness"} is kept in flash (NVS "eve").
bool moodLights = true;
bool lightsManual = false;  // set_lights is in charge
bool readyLight = false;    // the green ready light owns the rings (see updateReadyLight)
uint8_t moodBrightness = 30;  // percent
// Speaker volume (audio::setVolume), 0..100 %, default 100 = loudest; NVS "eve"/"volume", #volume, set_volume.
constexpr int kVolumeStep = 15;
// Head limits for the model's move_head calls, inside the servo driver's +-60 deg clamp.
constexpr float kYawLimitDeg = 45;
constexpr float kPitchLimitDeg = 25;

Eyes eyes;
uint32_t nextBlinkMs = 0;
uint32_t nextLookMs = 0;
uint32_t nextReportMs = 0;
bool sensorReport = false;  // I2C sensor readings every second, toggled with s
bool frameReport = false;  // "last frame / free heap" every 5 s, toggled with f
uint32_t nextSensorMs = 0;
bool servosFound = false;  // PCA9685 answered at boot
bool touch1Was = false;
uint32_t touch2SinceMs = 0;  // 0 = pad 2 not held
constexpr uint32_t kSetupHoldMs = 5000;

// Faces from the Vision board. Following assumes the camera turns with the head: each face event
// nudges the head toward the face. Off until the direction signs are checked on the real head.
bool followFace = false;  // toggled with g
constexpr float kFollowYawDeg = 30;    // per full image width (about half the camera's view, so steps undershoot)
constexpr float kFollowPitchDeg = 22;  // per full image height
constexpr float kFollowDeadband = 0.08f;
bool greetFaces = true;  // toggled with e
String greetedId;
uint32_t greetedMs = 0;
constexpr uint32_t kGreetAgainMs = 10 * 60 * 1000;

// The robot's name, kept in flash (NVS "eve"/"name") and sent to the backend in the hello, which uses it
// in the persona. A rename by voice (set_robot_name) comes back from the backend as {"t":"name"}.
String robotName = "EVE";
constexpr int kMaxNameChars = 24;

// The tests block the eyes while they run; that is fine for a bench check.
// Speaker test: three beeps (low, mid, high), 0.3 s each at about 1/8 full scale.
void playTone() {
  int16_t block[256];
  for (const float hz : {440.0f, 880.0f, 1320.0f}) {
    uint32_t phase = 0;
    for (uint32_t sent = 0; sent < AUDIO_RATE * 3 / 10; sent += 256) {
      for (int i = 0; i < 256; i++, phase++) block[i] = 4000 * sinf(2 * PI * hz * phase / AUDIO_RATE);
      audio::write(block, 256);
    }
    memset(block, 0, sizeof(block));
    for (int i = 0; i < 12; i++) audio::write(block, 256);  // short gap
  }
  Console.println("tone: 3 beeps done (440, 880, 1320 Hz)");
}

// Head sweep: center, left, right, up, down, center, one line per step.
bool servoTest() {
  if (!servosFound) {
    Console.println("servo: PCA9685 not found at 0x40 (check I2C wiring and power)");
    return false;
  }
  const struct { const char* name; float yaw, pitch; } steps[] = {
      {"center", 0, 0}, {"left", 30, 0}, {"right", -30, 0}, {"up", 0, 15}, {"down", 0, -15}, {"center", 0, 0}};
  servos::enable(true);
  for (const auto& s : steps) {
    servos::setAngle(kServoYaw, s.yaw);
    servos::setAngle(kServoPitch, s.pitch);
    Console.printf("servo: %s (yaw %.0f, pitch %.0f)\n", s.name, s.yaw, s.pitch);
    delay(700);
  }
  Console.println("servo: done (no movement? check the 5 V servo rail)");
  return true;
}

// Rough loudness classes for the mic test; a quiet room measured rms 150-300 (2026-11-03).
const char* micLevelName(float rms) { return rms < 600 ? "quiet" : rms < 5000 ? "speech" : "loud"; }

// Mic test: `blocks` x 100 ms, each block printed when `perBlock`, then one result line.
// Returns false when the mic gave no samples.
bool measureMic(int blocks, bool perBlock, float& rms, int& peak) {
  int16_t block[1600];  // 100 ms
  float sum = 0;
  size_t total = 0;
  peak = 0;
  for (int n = 0; n < blocks; n++) {
    const size_t got = audio::read(block, 1600);
    int blockPeak = 0;
    float blockSum = 0;
    for (size_t i = 0; i < got; i++) {
      blockPeak = max(blockPeak, abs(block[i]));
      blockSum += float(block[i]) * block[i];
    }
    if (perBlock) Console.printf("mic: %u samples, rms %.0f, peak %d\n", got, got ? sqrtf(blockSum / got) : 0.0f, blockPeak);
    peak = max(peak, blockPeak);
    sum += blockSum;
    total += got;
  }
  rms = total ? sqrtf(sum / total) : 0;
  if (total == 0) {
    Console.println("mic: no samples (I2S read failed)");
    return false;
  }
  Console.printf("mic: result rms %.0f, peak %d (%s)\n", rms, peak, micLevelName(rms));
  return true;
}

void printMicLevel() {
  float rms;
  int peak;
  measureMic(30, true, rms, peak);
}

void recordAndPlay() {
  const size_t count = AUDIO_RATE * 3;
  int16_t* rec = static_cast<int16_t*>(malloc(count * sizeof(int16_t)));
  if (!rec) {
    Console.println("record: out of memory");
    return;
  }
  Console.println("record: speak now (3 s)");
  const size_t got = audio::read(rec, count);
  Console.printf("record: %u samples, playing back\n", got);
  audio::write(rec, got);
  free(rec);
  Console.println("record: done");
}

#if defined(EVE_DISPLAY_OLED)
// OLED check: all pixels on, all off, a border with the screen size and a checkerboard (1.5 s each).
// The OLED has its own software I2C on the old LCD DIN/CLK wires (pins.h), not on the sensor bus.
void displayTest() {
  Screen& s = eyes.screen();
  if (!eyes.found()) {
    Console.println("display: OLED not found at 0x3C/0x3D on GPIO6/7 (check VCC 3.3 V, GND, wires; `o` scans)");
    return;
  }
  Console.println("display: all on");
  s.fillScreen(OLED_WHITE);
  s.display();
  delay(1500);
  Console.println("display: all off");
  s.clearDisplay();
  s.display();
  delay(1500);
  Console.println("display: border and text");
  s.drawRect(0, 0, s.width(), s.height(), OLED_WHITE);
  s.setTextColor(OLED_WHITE);
  s.setTextSize(1);
  s.setCursor(6, 6);
  s.printf("EVE OLED %dx%d", s.width(), s.height());
  s.setCursor(6, 20);
  s.print("firmware " EVE_FW_VERSION);
  s.display();
  delay(1500);
  Console.println("display: checkerboard");
  s.clearDisplay();
  for (int y = 0; y < s.height(); y += 8) {
    for (int x = 0; x < s.width(); x += 8) {
      if (((x + y) / 8) & 1) s.fillRect(x, y, 8, 8, OLED_WHITE);
    }
  }
  s.display();
  delay(1500);
  Console.println("display: hello world");
  s.clearDisplay();
  s.setTextSize(2);
  s.setCursor(4, 16);
  s.print("Hello");
  s.setCursor(4, 36);
  s.print("World!");
  s.display();
  delay(5000);
  Console.println("display: done");
}

// Hello World check (`i`): shows "Hello World" with the SH1106 init for 5 s, then with the SSD1306
// init for 5 s, so the controller type shows by which one appears. Keeps the last one; restart for SH1106.
void oledHelloWorld() {
  Screen& s = eyes.screen();
  if (!eyes.found()) {
    Console.println("hello: OLED not found (`o` scans the bus)");
    return;
  }
  for (const bool ssd : {false, true}) {
    const char* name = ssd ? "SSD1306" : "SH1106";
    const bool initOk = s.initPanel(ssd);
    s.clearDisplay();
    s.drawRect(0, 0, s.width(), s.height(), OLED_WHITE);
    s.setTextColor(OLED_WHITE);
    s.setTextSize(2);
    s.setCursor(4, 8);
    s.print("Hello");
    s.setCursor(4, 28);
    s.print("World");
    s.setTextSize(1);
    s.setCursor(4, 50);
    s.print(name);
    const bool sendOk = s.sendFrame();
    Console.printf("hello: %s init %s, frame %s; look at the screen for 5 s\n", name, initOk ? "ACK" : "NO ACK",
                  sendOk ? "ACK" : "NO ACK");
    delay(5000);
  }
  Console.println("hello: done. Tell which one showed: SH1106, SSD1306, both or none");
}

// OLED bus check (`o`): for both pin orders, the line levels while released and every address that
// answers. Expected: both lines 1 (the module's pull-ups) and 0x3C or 0x3D in one of the two orders.
void oledScan() {
  const int pairs[2][2] = {{PIN_OLED_SDA, PIN_OLED_SCL}, {PIN_OLED_SCL, PIN_OLED_SDA}};
  for (const auto& p : pairs) {
    bool sdaHigh = false, sclHigh = false;
    uint8_t found[8];
    const int n = eyes.screen().scan(p[0], p[1], sdaHigh, sclHigh, found, 8);
    Console.printf("oled scan: SDA GPIO%d, SCL GPIO%d | idle SDA=%d SCL=%d | %d answered:", p[0], p[1], sdaHigh,
                  sclHigh, n);
    for (int i = 0; i < n && i < 8; i++) Console.printf(" 0x%02X", found[i]);
    Console.println();
  }
  Console.println("oled scan: idle 0 = no pull-up or line held low (wire, VCC); restart to use the screen again");
}
#else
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
    Console.printf("display: %s\n", names[i]);
    tft.fillScreen(colors[i]);
    delay(1500);
  }
  Console.println("display: done (SPI stays at 4 MHz until reset)");
}

// Wiring check: each display signal pin blinks slowly (1 s high, 1 s low, 4 times) so it can be
// followed with a multimeter at the display module. Restarts afterwards to give the pins back to SPI.
void displayPinTest() {
  const int pins[] = {PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST};
  const char* names[] = {"SCLK", "MOSI/DIN", "CS", "DC", "RST"};
  for (int i = 0; i < 5; i++) {
    if (pins[i] < 0) continue;
    Console.printf("pin test: %s (GPIO %d) blinking, measure at the display module\n", names[i], pins[i]);
    pinMode(pins[i], OUTPUT);
    for (int n = 0; n < 4; n++) {
      digitalWrite(pins[i], HIGH);
      delay(1000);
      digitalWrite(pins[i], LOW);
      delay(1000);
    }
  }
  Console.println("pin test: done, restarting");
  delay(100);
  ESP.restart();
}

// SPI activity check: sends full-screen fills nonstop for 10 s. A multimeter on SCLK at the display
// should read about half the supply (~1.5 V) while it runs, CS close to 0 V; 0 V or 3.3 V on SCLK
// means the SPI peripheral is not driving the pin.
void displaySpiActivityTest() {
  Console.println("spi test: sending frames for 10 s, measure SCLK and CS at the display module");
  const uint32_t end = millis() + 10000;
  uint32_t frames = 0;
  while (millis() < end) {
    eyes.tft().fillScreen((frames++ & 1) ? ST77XX_RED : ST77XX_BLUE);
  }
  Console.printf("spi test: done, %u frames\n", frames);
}

// Software SPI check: bit-bangs the same pins instead of using the SPI peripheral, then fills colors.
// An image here but not with `d` points at the SPI peripheral setup; nothing here either points at the
// module (RST, power, controller). Restarts afterwards to give the pins back to the SPI peripheral.
void displaySoftSpiTest() {
  SPI.end();
  Adafruit_ST7789 soft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_MOSI, PIN_TFT_SCLK, PIN_TFT_RST);
  Console.println("soft spi: init");
  soft.init(240, 320);
  soft.setRotation(1);
  const uint16_t colors[] = {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE, ST77XX_WHITE};
  const char* names[] = {"red", "green", "blue", "white"};
  for (int i = 0; i < 4; i++) {
    Console.printf("soft spi: %s\n", names[i]);
    soft.fillScreen(colors[i]);
    delay(1500);
  }
  Console.println("soft spi: done, restarting");
  delay(100);
  ESP.restart();
}

// Slow bit-bang check: drives the display pins by hand at about 50 kHz with no display library.
// After DISPON the screen shows random RAM content (noise), then squares sent three different ways
// (see below), which separates the wiring, the SPI peripheral and the display library. Restarts afterwards.
void slowSpiByte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_TFT_MOSI, (b >> i) & 1);
    delayMicroseconds(10);
    digitalWrite(PIN_TFT_SCLK, HIGH);
    delayMicroseconds(10);
    digitalWrite(PIN_TFT_SCLK, LOW);
  }
}

void slowSpiCommand(uint8_t cmd, const uint8_t* data = nullptr, int len = 0) {
  digitalWrite(PIN_TFT_CS, LOW);
  digitalWrite(PIN_TFT_DC, LOW);
  slowSpiByte(cmd);
  digitalWrite(PIN_TFT_DC, HIGH);
  for (int i = 0; i < len; i++) slowSpiByte(data[i]);
  digitalWrite(PIN_TFT_CS, HIGH);
}

void displaySlowTest() {
  SPI.end();
  const int pins[] = {PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC};
  for (int pin : pins) pinMode(pin, OUTPUT);
  digitalWrite(PIN_TFT_SCLK, LOW);
  digitalWrite(PIN_TFT_CS, HIGH);
  if (PIN_TFT_RST >= 0) {
    Console.println("slow spi: hardware reset");
    pinMode(PIN_TFT_RST, OUTPUT);
    digitalWrite(PIN_TFT_RST, LOW);
    delay(50);
    digitalWrite(PIN_TFT_RST, HIGH);
    delay(150);
  }
  Console.println("slow spi: SWRESET, SLPOUT, COLMOD, DISPON");
  slowSpiCommand(0x01);  // SWRESET
  delay(150);
  slowSpiCommand(0x11);  // SLPOUT
  delay(500);
  const uint8_t colmod = 0x55;
  slowSpiCommand(0x3A, &colmod, 1);
  const uint8_t madctl = 0x00;
  slowSpiCommand(0x36, &madctl, 1);
  slowSpiCommand(0x29);  // DISPON
  Console.println("slow spi: display on, the screen should show noise now");
  delay(3000);
  // 60x60 squares, one per way of sending. Top row left to right: 1 hand-driven slow, 2 SPI peripheral
  // raw, 3 Adafruit driver. Second row: 4 hand-driven fast, 5 and 6 SPI peripheral with other settings.
  Console.println("slow spi: square 1, hand-driven (about 2 s)");
  const uint8_t caset[] = {0, 0, 0, 59};
  const uint8_t raset[] = {0, 0, 0, 59};
  slowSpiCommand(0x2A, caset, 4);
  slowSpiCommand(0x2B, raset, 4);
  digitalWrite(PIN_TFT_CS, LOW);
  digitalWrite(PIN_TFT_DC, LOW);
  slowSpiByte(0x2C);  // RAMWR
  digitalWrite(PIN_TFT_DC, HIGH);
  for (int i = 0; i < 60 * 60; i++) {
    slowSpiByte(0xF8);  // red in RGB565, high byte first
    slowSpiByte(0x00);
  }
  digitalWrite(PIN_TFT_CS, HIGH);

  // Hand-driven at full speed (no delays): tells a speed limit on the wires from an SPI setup problem.
  Console.println("slow spi: square 4 (second row, left), hand-driven at full speed");
  const auto fastByte = [](uint8_t b) {
    for (int i = 7; i >= 0; i--) {
      digitalWrite(PIN_TFT_MOSI, (b >> i) & 1);
      digitalWrite(PIN_TFT_SCLK, HIGH);
      digitalWrite(PIN_TFT_SCLK, LOW);
    }
  };
  const auto fastCommand = [&](uint8_t cmd, const uint8_t* data, int len) {
    digitalWrite(PIN_TFT_CS, LOW);
    digitalWrite(PIN_TFT_DC, LOW);
    fastByte(cmd);
    digitalWrite(PIN_TFT_DC, HIGH);
    for (int i = 0; i < len; i++) fastByte(data[i]);
  };
  const uint8_t caset4[] = {0, 0, 0, 59};
  const uint8_t raset2[] = {0, 80, 0, 139};
  fastCommand(0x2A, caset4, 4);
  digitalWrite(PIN_TFT_CS, HIGH);
  fastCommand(0x2B, raset2, 4);
  digitalWrite(PIN_TFT_CS, HIGH);
  fastCommand(0x2C, nullptr, 0);
  for (int i = 0; i < 60 * 60; i++) {
    fastByte(0xFF);  // yellow
    fastByte(0xE0);
  }
  digitalWrite(PIN_TFT_CS, HIGH);

  // SPI peripheral with raw transfers, three settings: square 2 (top row) mode 0 at 1 MHz,
  // square 5 (second row, middle) mode 3 at 1 MHz, square 6 (second row, right) mode 0 at 100 kHz.
  SPI.begin(PIN_TFT_SCLK, -1, PIN_TFT_MOSI, -1);
  const auto rawCommand = [](uint8_t cmd, const uint8_t* data, int len) {
    digitalWrite(PIN_TFT_CS, LOW);
    digitalWrite(PIN_TFT_DC, LOW);
    SPI.transfer(cmd);
    digitalWrite(PIN_TFT_DC, HIGH);
    for (int i = 0; i < len; i++) SPI.transfer(data[i]);
  };
  const auto rawSquare = [&](uint32_t hz, uint8_t mode, uint8_t x, uint8_t y, uint16_t color) {
    SPI.beginTransaction(SPISettings(hz, MSBFIRST, mode));
    const uint8_t cas[] = {0, x, 0, (uint8_t)(x + 59)};
    const uint8_t ras[] = {0, y, 0, (uint8_t)(y + 59)};
    rawCommand(0x2A, cas, 4);
    digitalWrite(PIN_TFT_CS, HIGH);
    rawCommand(0x2B, ras, 4);
    digitalWrite(PIN_TFT_CS, HIGH);
    rawCommand(0x2C, nullptr, 0);
    for (int i = 0; i < 60 * 60; i++) {
      SPI.transfer(color >> 8);
      SPI.transfer(color & 0xFF);
    }
    digitalWrite(PIN_TFT_CS, HIGH);
    SPI.endTransaction();
  };
  Console.println("slow spi: square 2, SPI peripheral mode 0 at 1 MHz");
  rawSquare(1000000, SPI_MODE0, 80, 0, ST77XX_GREEN);
  Console.println("slow spi: square 5, SPI peripheral mode 3 at 1 MHz");
  rawSquare(1000000, SPI_MODE3, 80, 80, ST77XX_MAGENTA);
  Console.println("slow spi: square 6, SPI peripheral mode 0 at 100 kHz");
  rawSquare(100000, SPI_MODE0, 160, 80, ST77XX_WHITE);

  Console.println("slow spi: square 3, Adafruit driver at 1 MHz");
  Adafruit_ST7789& tft = eyes.tft();
  tft.setSPISpeed(1000000);
  tft.fillRect(160, 0, 60, 60, ST77XX_BLUE);  // MADCTL is 0 here, so these are panel coordinates

  Console.println("slow spi: done, holding 20 s, then restarting");
  disableLoopWDT();  // this hold is longer than the loop watchdog
  delay(20000);
  ESP.restart();
}

// Speed ladder: like `x`, but every square's window and RAMWR are sent slowly by hand and only the pixel
// data runs at the speed under test, so a corrupted square cannot break the squares after it. INVON is
// sent, so colors are true. Top row: hand-driven pixel data with 10, 2, 1 and 0 us half-periods (red).
// Second row: SPI peripheral mode 0 at 100 kHz, 1, 4 and 10 MHz (green). Holds 20 s, restarts.
void bbByte(uint8_t b, int us) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_TFT_MOSI, (b >> i) & 1);
    if (us) delayMicroseconds(us);
    digitalWrite(PIN_TFT_SCLK, HIGH);
    if (us) delayMicroseconds(us);
    digitalWrite(PIN_TFT_SCLK, LOW);
  }
}

void ladderWindow(int x, int y) {
  const int pins[] = {PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC};
  for (int pin : pins) pinMode(pin, OUTPUT);
  digitalWrite(PIN_TFT_SCLK, LOW);
  const uint8_t cas[] = {0, (uint8_t)x, 0, (uint8_t)(x + 49)};
  const uint8_t ras[] = {0, (uint8_t)y, 0, (uint8_t)(y + 49)};
  slowSpiCommand(0x2A, cas, 4);
  slowSpiCommand(0x2B, ras, 4);
  digitalWrite(PIN_TFT_CS, LOW);  // stays low through the pixel data
  digitalWrite(PIN_TFT_DC, LOW);
  slowSpiByte(0x2C);  // RAMWR
  digitalWrite(PIN_TFT_DC, HIGH);
}

void displaySpeedLadderInit() {
  SPI.end();
  const int pins[] = {PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_CS, PIN_TFT_DC};
  for (int pin : pins) pinMode(pin, OUTPUT);
  digitalWrite(PIN_TFT_SCLK, LOW);
  digitalWrite(PIN_TFT_CS, HIGH);
  if (PIN_TFT_RST >= 0) {
    pinMode(PIN_TFT_RST, OUTPUT);
    digitalWrite(PIN_TFT_RST, LOW);
    delay(50);
    digitalWrite(PIN_TFT_RST, HIGH);
    delay(150);
  }
  Console.println("ladder: slow init (SWRESET, SLPOUT, COLMOD, MADCTL, INVON, DISPON)");
  slowSpiCommand(0x01);
  delay(150);
  slowSpiCommand(0x11);
  delay(500);
  const uint8_t colmod = 0x55;
  slowSpiCommand(0x3A, &colmod, 1);
  const uint8_t madctl = 0x00;
  slowSpiCommand(0x36, &madctl, 1);
  slowSpiCommand(0x21);  // INVON
  slowSpiCommand(0x29);  // DISPON
  delay(100);
}

void displaySpeedLadder() {
  displaySpeedLadderInit();
  const int delaysUs[] = {10, 2, 1, 0};
  for (int i = 0; i < 4; i++) {
    ladderWindow(i * 60, 0);
    const uint32_t start = micros();
    for (int n = 0; n < 50 * 50; n++) {
      bbByte(0xF8, delaysUs[i]);  // red
      bbByte(0x00, delaysUs[i]);
    }
    const uint32_t us = micros() - start;
    digitalWrite(PIN_TFT_CS, HIGH);
    Console.printf("ladder: top %d, hand-driven %d us, about %u kHz\n", i + 1, delaysUs[i],
                  (unsigned)(50UL * 50 * 16 * 1000 / (us ? us : 1)));
  }

  const uint32_t speeds[] = {100000, 1000000, 4000000, 10000000};
  for (int i = 0; i < 4; i++) {
    ladderWindow(i * 60, 80);
    SPI.begin(PIN_TFT_SCLK, -1, PIN_TFT_MOSI, -1);
    SPI.beginTransaction(SPISettings(speeds[i], MSBFIRST, SPI_MODE0));
    for (int n = 0; n < 50 * 50; n++) {
      SPI.transfer(0x07);  // green
      SPI.transfer(0xE0);
    }
    SPI.endTransaction();
    digitalWrite(PIN_TFT_CS, HIGH);
    SPI.end();
    Console.printf("ladder: second row %d, SPI peripheral %u kHz\n", i + 1, (unsigned)(speeds[i] / 1000));
  }
  Console.println("ladder: done, holding 20 s, then restarting");
  disableLoopWDT();  // this hold is longer than the loop watchdog
  delay(20000);
  ESP.restart();
}

// CLK or DIN check: like `y`, but each top-row square stretches only one part of every bit by 10 us:
// 1 = DIN settles before the clock rises, 2 = clock stays high, 3 = clock stays low before DIN changes,
// 4 = all three (reference). The part that makes a square draw points at the slow wire: 1 alone means
// DIN, 2 or 3 means CLK. Holds 20 s, restarts.
void timedByte(uint8_t b, int setupUs, int highUs, int lowUs) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_TFT_MOSI, (b >> i) & 1);
    if (setupUs) delayMicroseconds(setupUs);
    digitalWrite(PIN_TFT_SCLK, HIGH);
    if (highUs) delayMicroseconds(highUs);
    digitalWrite(PIN_TFT_SCLK, LOW);
    if (lowUs) delayMicroseconds(lowUs);
  }
}

void displayClkDinTest() {
  displaySpeedLadderInit();
  const int timing[4][3] = {{10, 0, 0}, {0, 10, 0}, {0, 0, 10}, {10, 10, 10}};
  for (int i = 0; i < 4; i++) {
    ladderWindow(i * 60, 0);
    for (int n = 0; n < 50 * 50; n++) {
      timedByte(0xF8, timing[i][0], timing[i][1], timing[i][2]);  // red
      timedByte(0x00, timing[i][0], timing[i][1], timing[i][2]);
    }
    digitalWrite(PIN_TFT_CS, HIGH);
    Console.printf("clk/din: square %d, setup %d us, high %d us, low %d us\n", i + 1, timing[i][0],
                  timing[i][1], timing[i][2]);
  }
  Console.println("clk/din: done, holding 20 s, then restarting");
  disableLoopWDT();  // this hold is longer than the loop watchdog
  delay(20000);
  ESP.restart();
}

// SPI speed sweep: re-initializes the display at each speed over the hardware SPI peripheral and draws
// one square per speed, left to right 0.25, 1, 4, 10, 20, 40 MHz (red, green, blue, yellow, magenta,
// white; the panel shows them inverted). Top row: normal pin drive; bottom row: weakest pin drive,
// which softens edges on long wires. Squares that appear mark speeds that work. Holds 30 s, restarts.
void displaySpeedSweep() {
  Adafruit_ST7789& tft = eyes.tft();
  const uint32_t speeds[] = {250000, 1000000, 4000000, 10000000, 20000000, 40000000};
  const uint16_t colors[] = {ST77XX_RED,    ST77XX_GREEN,   ST77XX_BLUE,
                             ST77XX_YELLOW, ST77XX_MAGENTA, ST77XX_WHITE};
  const gpio_drive_cap_t drives[] = {GPIO_DRIVE_CAP_DEFAULT, GPIO_DRIVE_CAP_0};
  for (int row = 0; row < 2; row++) {
    gpio_set_drive_capability((gpio_num_t)PIN_TFT_SCLK, drives[row]);
    gpio_set_drive_capability((gpio_num_t)PIN_TFT_MOSI, drives[row]);
    for (int i = 0; i < 6; i++) {
      Console.printf("speed sweep: %s drive, %u kHz\n", row ? "weak" : "normal", speeds[i] / 1000);
      tft.setSPISpeed(speeds[i]);
      tft.sendCommand(ST77XX_SLPOUT);
      delay(10);
      const uint8_t colmod = 0x55;
      tft.sendCommand(ST77XX_COLMOD, &colmod, 1);
      tft.sendCommand(ST77XX_DISPON);
      tft.setRotation(0);  // portrait 240x320, origin top left as in the `x` test
      tft.fillRect(5 + i * 38, 10 + row * 50, 35, 35, colors[i]);
    }
  }
  Console.println("speed sweep: done, holding 30 s, then restarting");
  disableLoopWDT();  // this hold is longer than the loop watchdog
  delay(30000);
  ESP.restart();
}
#endif  // EVE_DISPLAY_OLED

// Serial input is line based: a single letter + Enter runs a bench test, any longer line is a
// message to EVE (a leading > is optional). The serial monitor sends either the whole line at once
// (Arduino IDE; set the line ending to Newline) or one character per key press (pio device monitor).
String serialLine;

void runTool(const char* name, JsonObjectConst args, JsonObject result);

void printJsonLine(const char* tag, JsonDocument& doc) {
  Console.print(tag);
  serializeJson(doc, Console);
  Console.println();
}

// Sends one saved network to Vision so both boards join the same WiFi. Vision only does WPA2/WPA3-Personal.
// Not echoed on the serial monitor, because the line holds the password.
void sendWifiToVision(const netcfg::Network& net) {
  if (!net.username.isEmpty()) return;
  JsonDocument doc;
  doc["cmd"] = "wifi_add";
  doc["ssid"] = net.ssid;
  doc["pass"] = net.password;
  String json;
  serializeJson(doc, json);
  vision::send(json.c_str(), false);
}

// "#wifi add {ssid, pass, user, identity}"  saves a network (also sent to Vision) and joins the saved
//                                           networks again (restart), "#wifi remove {ssid}",
// "#wifi sync"                              sends every saved network to Vision,
// "#backend {host, port}"                   fallback backend address (empty host = mDNS only).
void runNetworkCommand(const String& cmd) {
  const int space = cmd.indexOf(' ', cmd.startsWith("wifi ") ? 5 : 0);
  const String verb = cmd.startsWith("backend ") ? "backend" : cmd.substring(5, space < 0 ? cmd.length() : space);
  JsonDocument in;
  if (space > 0 && deserializeJson(in, cmd.substring(space + 1))) {
    Console.println("@net {\"error\":\"bad JSON\"}");
    return;
  }
  if (verb == "add") {
    netcfg::Network net;
    net.ssid = in["ssid"] | "";
    net.password = in["pass"] | "";
    net.username = in["user"] | "";
    net.identity = in["identity"] | "";
    if (!netcfg::addNetwork(net)) {
      Console.println("@net {\"error\":\"check the fields: SSID 1-32 characters, password up to 63\"}");
      return;
    }
    sendWifiToVision(netcfg::settings().networks[0]);
    Console.printf("@net {\"saved\":\"%s\"}\n", netcfg::settings().networks[0].ssid.c_str());
    Console.println("wifi: saved, restarting to join");
    delay(1000);  // let the Vision line go out
    ESP.restart();
  } else if (verb == "remove") {
    const String ssid = in["ssid"] | "";
    const bool ok = netcfg::removeNetwork(ssid);
    if (ok) {
      JsonDocument out;
      out["cmd"] = "wifi_remove";
      out["ssid"] = ssid;
      String json;
      serializeJson(out, json);
      vision::send(json.c_str());
    }
    Console.println(ok ? "@net {\"removed\":true}" : "@net {\"error\":\"not saved\"}");
  } else if (verb == "sync") {
    for (int i = netcfg::settings().count - 1; i >= 0; i--) {  // oldest first, so Vision keeps the same order
      sendWifiToVision(netcfg::settings().networks[i]);
      delay(300);
    }
    Console.printf("@net {\"synced\":%d}\n", netcfg::settings().count);
  } else if (verb == "backend") {
    const String host = in["host"] | "";
    if (!netcfg::setBackend(host, in["port"] | 8765)) {
      Console.println("@net {\"error\":\"bad backend address\"}");
      return;
    }
    backend::findBackendAgain();
    Console.println("@net {\"backend_saved\":true}");
  } else {
    Console.println("@net {\"error\":\"use #wifi add|remove|sync or #backend\"}");
  }
}

// Hardware tests ("#test <name>", dashboard Control page). Each answers one line:
// @test {"name", "ok", "detail": short text, measured values}. "all" runs every test, the servo last.
const char* const kTests[] = {"i2c", "tof", "power", "imu", "touch", "wifi", "backend", "vision",
                              "mic", "speaker", "leds", "display", "servo"};

bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool testOne(const String& name, JsonObject r) {
  r["name"] = name;
  bool ok = false;
  String detail;
  const bool audioBusy = backend::inConversation();
  if (name == "i2c") {
    JsonArray found = r["found"].to<JsonArray>();
    for (uint8_t a = 1; a < 127; a++) {
      if (i2cPresent(a)) found.add(String("0x") + String(a, HEX));
    }
    const uint8_t expected[] = {0x29, 0x40, 0x41, 0x68};  // the OLED is on its own pins, see "display"
    JsonArray missing = r["missing"].to<JsonArray>();
    for (const uint8_t a : expected) {
      if (!i2cPresent(a)) missing.add(String("0x") + String(a, HEX));
    }
    ok = missing.size() == 0;
    detail = ok ? String(found.size()) + " devices, all expected found" : "missing devices (see list)";
  } else if (name == "tof") {
    const sensors::Readings s = sensors::read();
    ok = s.tof;
    if (ok) r["distance_mm"] = s.distanceMm;
    detail = !ok ? "VL53L0X not found at 0x29" : s.distanceMm < 0 ? "nothing in range" : String(s.distanceMm) + " mm";
  } else if (name == "power") {
    const sensors::Readings s = sensors::read();
    ok = s.power;
    if (ok) {
      r["volts"] = roundf(s.busVolts * 100) / 100;
      r["current_ma"] = lroundf(s.currentMa);
    }
    detail = ok ? String(s.busVolts, 2) + " V, " + String(lroundf(s.currentMa)) + " mA" : "INA219 not found at 0x41";
  } else if (name == "imu") {
    const sensors::Readings s = sensors::read();
    if (s.imu) {
      const float g = sqrtf(s.accG[0] * s.accG[0] + s.accG[1] * s.accG[1] + s.accG[2] * s.accG[2]);
      JsonArray acc = r["accel_g"].to<JsonArray>();
      JsonArray gyro = r["gyro_dps"].to<JsonArray>();
      for (int i = 0; i < 3; i++) {
        acc.add(roundf(s.accG[i] * 100) / 100);
        gyro.add(roundf(s.gyroDps[i] * 10) / 10);
      }
      ok = g > 0.8f && g < 1.2f;  // at rest the accelerometer reads 1 g
      detail = String("|accel| ") + String(g, 2) + " g" + (ok ? "" : ", expected about 1 g at rest");
    } else {
      detail = "MPU6050 not found at 0x68";
    }
  } else if (name == "touch") {
    r["pad_1"] = digitalRead(PIN_TOUCH_1) == HIGH;
    if (PIN_TOUCH_2 >= 0) r["pad_2"] = digitalRead(PIN_TOUCH_2) == HIGH;
    ok = true;
    detail = String("pad 1 ") + (r["pad_1"] ? "touched" : "not touched") + "; touch it and run again";
  } else if (name == "wifi") {
    ok = WiFi.status() == WL_CONNECTED;
    if (ok) {
      r["ssid"] = WiFi.SSID();
      r["ip"] = WiFi.localIP().toString();
      r["rssi"] = WiFi.RSSI();
    }
    detail = ok ? WiFi.SSID() + ", " + WiFi.localIP().toString() + ", " + WiFi.RSSI() + " dBm"
                : netcfg::inSetup() ? "EVE-Setup page open" : "not connected";
  } else if (name == "backend") {
    ok = backend::isConnected();
    r["address"] = backend::address();
    detail = ok ? "connected to " + backend::address() : backend::address().isEmpty() ? "not found yet" : "connecting to " + backend::address();
  } else if (name == "vision") {
    String answer;
    JsonDocument v;
    ok = vision::request("{\"cmd\":\"status\"}", "status", answer, 2000) && !deserializeJson(v, answer);
    r["link"] = vision::linkVia();
    if (ok) {
      r["version"] = v["version"] | "";
      r["slot"] = v["slot"] | "";
    }
    const bool viaTcp = strcmp(vision::linkVia(), "tcp") == 0;
    detail = ok ? String("answered over ") + (viaTcp ? "the TCP link (no UART heartbeat)" : "UART") + ", firmware " +
                      (v["version"] | "without version")
                : vision::isOnline() ? "online but no status answer in 2 s"
                                     : "no answer (offline: check the UART wiring, or that Vision is on the same WiFi)";
  } else if (name == "mic" && !audioBusy) {
    float rms;
    int peak;
    ok = measureMic(20, false, rms, peak);
    if (ok) {
      r["rms"] = lroundf(rms);
      r["peak"] = peak;
      r["level"] = micLevelName(rms);
    }
    detail = ok ? String("rms ") + lroundf(rms) + ", peak " + peak + " (" + micLevelName(rms) + ")" : "no samples from the mic (I2S)";
  } else if (name == "speaker" && !audioBusy) {
    playTone();
    ok = true;
    detail = "3 beeps played (low, mid, high); listen";
  } else if (name == "mic" || name == "speaker") {
    detail = "end the conversation first";
  } else if (name == "leds") {
    const uint8_t colors[][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
    for (const auto& c : colors) {
      leds::set(true, c[0], c[1], c[2], 30);
      delay(400);
    }
    leds::set(false, 0, 0, 0, 0);
    ok = true;
    detail = "red, green, blue; watch the ring";
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  } else if (name == "display") {
#if defined(EVE_DISPLAY_OLED)
    ok = eyes.found();
    if (ok) {
      for (int i = 0; i < 3; i++) {
        eyes.screen().fillScreen((i & 1) ? OLED_BLACK : OLED_WHITE);
        eyes.screen().display();
        delay(400);
      }
    }
    detail = ok ? "OLED at 0x3C: on, off, on; watch the screen" : "OLED not found at 0x3C";
#else
    for (const uint16_t c : {ST77XX_RED, ST77XX_GREEN, ST77XX_BLUE}) {
      eyes.tft().fillScreen(c);
      delay(400);
    }
    ok = true;
    detail = "red, green, blue; watch the screen";
#endif
    eyes.invalidate();
#endif
  } else if (name == "servo") {
    ok = servoTest();
    detail = ok ? "center, left, right, up, down, center; watch the head (needs the 5 V servo rail)"
                : "PCA9685 not found at 0x40";
  } else {
    detail = "unknown test";
  }
  r["ok"] = ok;
  r["detail"] = detail;
  return ok;
}

void runTest(const String& name) {
  if (name != "all") {
    JsonDocument doc;
    testOne(name, doc.to<JsonObject>());
    printJsonLine("@test ", doc);
    return;
  }
  int passed = 0, failed = 0;
  for (const char* t : kTests) {
    JsonDocument doc;
    (testOne(t, doc.to<JsonObject>()) ? passed : failed)++;
    printJsonLine("@test ", doc);
  }
  Console.printf("@test {\"name\":\"all\",\"ok\":%s,\"passed\":%d,\"failed\":%d}\n", failed ? "false" : "true", passed,
                failed);
}

// Drops control characters, trims, keeps at most kMaxNameChars characters (UTF-8 aware).
String cleanName(const String& in) {
  String out;
  int chars = 0;
  for (size_t i = 0; i < in.length(); i++) {
    const uint8_t c = in[i];
    if (c < 0x20 || c == 0x7F) continue;
    if ((c & 0xC0) != 0x80 && ++chars > kMaxNameChars) break;  // count only the first byte of each character
    out += char(c);
  }
  out.trim();
  return out;
}

void loadName() {
  Preferences prefs;
  if (prefs.begin("eve", true)) {  // read-only; fails when nothing was ever saved
    const String saved = cleanName(prefs.getString("name", ""));
    if (!saved.isEmpty()) robotName = saved;
    prefs.end();
  }
}

// Saves a new name; false when nothing is left after cleaning.
bool saveName(const String& name) {
  const String cleaned = cleanName(name);
  if (cleaned.isEmpty()) return false;
  if (cleaned != robotName) {
    robotName = cleaned;
    Preferences prefs;
    prefs.begin("eve", false);
    prefs.putString("name", robotName);
    prefs.end();
  }
  return true;
}

void printName() {
  JsonDocument doc;
  doc["name"] = robotName;
  printJsonLine("@name ", doc);
}

// "#name" shows the name, "#name <text>" changes it here and on the backend (if connected).
void runNameCommand(String arg) {
  arg.trim();
  if (!arg.isEmpty()) {
    if (!saveName(arg)) {
      Console.println("@name {\"error\":\"the name is empty\"}");
      return;
    }
    JsonDocument msg;
    msg["t"] = "name";
    msg["name"] = robotName;
    backend::send(msg);  // when offline, the next hello carries it
  }
  printName();
}

// "#profile", "#profile clear", "#profile set <field> <value>" (empty value = forget that field). The profile
// lives on the backend only (personal health data, not kept on the robot); its answer prints as "@profile {...}".
void runProfileCommand(String arg) {
  arg.trim();
  JsonDocument msg;
  msg["t"] = "profile";
  if (arg.isEmpty()) {
    msg["op"] = "get";
  } else if (arg == "clear") {
    msg["op"] = "clear";
  } else if (arg.startsWith("set ")) {
    String rest = arg.substring(4);
    rest.trim();
    const int space = rest.indexOf(' ');
    msg["op"] = "set";
    msg["field"] = space < 0 ? rest : rest.substring(0, space);
    String value = space < 0 ? String() : rest.substring(space + 1);
    value.trim();
    msg["value"] = value;
  } else {
    Console.println("@profile {\"error\":\"use #profile, #profile clear or #profile set <field> <value>\"}");
    return;
  }
  if (!backend::send(msg)) Console.println("@profile {\"error\":\"backend not connected\"}");
}

// Messages from the backend other than audio and tool calls.
void onBackendMessage(const char* kind, JsonObjectConst msg) {
  if (strcmp(kind, "name") == 0) {
    const String old = robotName;
    if (saveName(msg["name"] | "") && robotName != old) Console.printf("name: now %s\n", robotName.c_str());
    printName();
  } else if (strcmp(kind, "profile") == 0) {
    JsonDocument doc;
    doc.set(msg);
    doc.remove("t");
    printJsonLine("@profile ", doc);
  }
}

// "#vision ip [addr|clear]": the address Vision connects to for the TCP link, for networks that block mDNS.
// No address = this board's own IP; "clear" = back to mDNS. Goes over the link in use (UART or TCP); with no
// link, send {"cmd":"main_ip","ip":"..."} to Vision over its USB port instead (firmware/vision/README.md).
void runVisionIpCommand(String arg) {
  arg.trim();
  if (arg.isEmpty()) arg = WiFi.localIP().toString();
  if (arg == "clear") arg = "";
  if (!vision::isOnline()) {
    Console.println("@vision {\"error\":\"Vision offline: send main_ip over the Vision USB port\"}");
    return;
  }
  JsonDocument doc;
  doc["cmd"] = "main_ip";
  doc["ip"] = arg;
  String json;
  serializeJson(doc, json);
  vision::send(json.c_str());  // Vision answers {"t":"ack","cmd":"main_ip","ok":...}
  Console.printf("@vision {\"main_ip\":\"%s\"}\n", arg.c_str());
}

// --- Mood lights: one color per mood; sleepy breathes slowly, talking follows the reply's loudness. ---
struct Mood {
  const char* name;
  uint32_t color;
  float level;  // of moodBrightness
};
const Mood kMoods[] = {
    {"neutral", 0x40A0FF, 0.6f},  // calm light blue while idle
    {"curious", 0x00E0FF, 1.0f},  // listening: brighter cyan
    {"talking", 0x30FF90, 1.0f},  // speaking: mint, brightness follows the voice
    {"happy", 0xFFC020, 1.0f},    {"sad", 0x2040FF, 0.5f},     {"crying", 0x1030FF, 0.6f},
    {"confused", 0xB040FF, 0.9f}, {"cool", 0x00FFD0, 1.0f},    {"tasty", 0xFF7010, 1.0f},
    {"sleepy", 0x5020B0, 0.4f},   // asleep: dim violet, slow breathing
};

const Mood& moodFor(const char* name) {
  for (const Mood& m : kMoods) {
    if (strcmp(m.name, name) == 0) return m;
  }
  return kMoods[0];
}

// What EVE's face shows now, by name (also without a display).
const char* currentMood() {
  if (asleep) return "sleepy";
#if defined(EVE_DISPLAY_OLED)
  if (expressionHoldUntil != 0) return expressions.name(heldExpression);
#endif
  if (backend::inConversation()) return backend::isSpeaking() ? "talking" : "curious";
  return "neutral";
}

// Ready light: the first time after power-up that WiFi and the backend are both connected (or WiFi is up and an
// OpenAI key is saved for direct mode), the rings turn
// green and stay green, so it is easy to see that EVE is ready to talk. A set_lights call (asked for in a
// conversation) or a "#mood" change takes the rings over again. Returns true while the ready light owns them.
bool updateReadyLight() {
  static bool shown = false;
  if (!shown && (backend::isConnected() || backend::directReady())) {
    shown = true;
    readyLight = true;
    leds::set(true, 0, 255, 0, 40);
    Console.printf("ready: WiFi and %s (LED rings green until set_lights or #mood)\n",
                   backend::isConnected() ? "backend connected" : "OpenAI key saved, direct mode");
  }
  return readyLight;
}

// Every loop; writes the rings at most every 40 ms, and only on a change (or once a second, after a test).
void updateMoodLights(uint32_t now) {
  static uint32_t nextMs = 0, lastWriteMs = 0;
  static uint32_t lastValue = 0xFFFFFFFF;
  if (!moodLights || lightsManual || now < nextMs) return;
  nextMs = now + 40;
  const Mood& m = moodFor(currentMood());
  float level = m.level;
  if (strcmp(m.name, "sleepy") == 0) level *= 0.25f + 0.75f * (0.5f + 0.5f * sinf(now * (2 * PI / 6000.0f)));
  if (strcmp(m.name, "talking") == 0) level *= 0.35f + 0.65f * backend::speechLevel();
  const float pct = moodBrightness * level;
  const uint32_t value = (m.color & 0xFFFFFF) | (uint32_t(lroundf(pct * 2)) << 24);
  if (value == lastValue && now - lastWriteMs < 1000) return;
  lastValue = value;
  lastWriteMs = now;
  leds::set(moodBrightness > 0, m.color >> 16, (m.color >> 8) & 0xFF, m.color & 0xFF, pct);
}

// Display board (LCD on the ESP32-WROOM): the same face as the mood lights; while EVE speaks, TALK:1 moves the
// mouth of the current face.
void updateDisplay(uint32_t now) {
  const char* face = currentMood();
  if (strcmp(face, "talking") == 0) face = "neutral";
  display::update(now, face, asleep, !asleep && backend::inConversation() && backend::isSpeaking());
}

// "#lcd" shows the link, "#lcd <line>" sends one protocol line (FACE:happy, TEXT:hello, SLEEP, ...; see
// firmware/display/src/protocol.h). Automatic updates then pause for 10 s.
void runLcdCommand(String arg) {
  arg.trim();
  if (!arg.isEmpty()) display::sendLine(arg.c_str());
  Console.printf("@lcd {\"pin\":%d,\"ready\":%s,\"lines\":%lu}\n", PIN_DISPLAY_TX, display::ready() ? "true" : "false",
                (unsigned long)display::linesSent());
}

void fillMoodStatus(JsonObject o) {
  o["on"] = moodLights;
  o["manual"] = lightsManual;
  o["brightness"] = moodBrightness;
  o["mood"] = currentMood();
}

// "#mood" shows, "#mood {on, brightness}" changes and saves (on = true also ends a set_lights override).
void runMoodCommand(String arg) {
  arg.trim();
  if (!arg.isEmpty()) {
    JsonDocument in;
    if (deserializeJson(in, arg)) {
      Console.println("@mood {\"error\":\"bad JSON\"}");
      return;
    }
    if (!in["on"].isNull()) {
      readyLight = false;
      moodLights = in["on"].as<bool>();
      if (moodLights) lightsManual = false;
      if (!moodLights) leds::set(false, 0, 0, 0, 0);
    }
    if (!in["brightness"].isNull()) moodBrightness = constrain(in["brightness"].as<int>(), 0, 100);
    Preferences prefs;
    prefs.begin("eve", false);
    prefs.putBool("mood_on", moodLights);
    prefs.putUChar("mood_pct", moodBrightness);
    prefs.end();
  }
  JsonDocument doc;
  fillMoodStatus(doc.to<JsonObject>());
  printJsonLine("@mood ", doc);
}

void saveVolume(int pct) {
  audio::setVolume(pct);
  Preferences prefs;
  prefs.begin("eve", false);
  prefs.putUChar("volume", audio::volume());
  prefs.end();
}

// --- Sleep: idle timeout, wake sources (touch, typed message, voice), settings in NVS "eve". ---
const char* const kTouchWakeNote = "(The person just woke you up by touching you. Say a short, sleepy good morning.)";
const char* const kVoiceWakeNote =
    "(The person just woke you up by calling you. Say a short, sleepy good morning, then listen to them.)";

void noteActivity() { lastActivityMs = millis(); }

void fallAsleep(const char* why) {
  asleep = true;
  asleepSinceMs = millis();
  spokeSinceAsleep = false;
  wakeListenFromMs = 0;
  Console.printf("asleep (%s): touch pad 1, a typed message or calling EVE wakes her\n", why);
}

// note: what EVE is told (starts a conversation), or nullptr when the caller sends its own text.
void wakeUp(const char* how, const char* note) {
  asleep = false;
  wakeListenFromMs = 0;
  noteActivity();
  Console.printf("woken up by %s\n", how);
  if (note) backend::sendText(note);
}

// Called every loop while asleep with no conversation (the mic is free then); reads 20 ms of mic audio.
void listenForWake(uint32_t now) {
  if (wakeListenFromMs == 0) {
    wakeListenFromMs = now + kVoiceWakeQuietMs;
    voicedMs = 0;
  }
  if (now < wakeListenFromMs) return;
  int16_t block[AUDIO_RATE / 50];  // 20 ms
  const size_t got = audio::read(block, AUDIO_RATE / 50);
  if (got == 0) return;
  float sum = 0;
  for (size_t i = 0; i < got; i++) sum += float(block[i]) * block[i];
  voicedMs = sqrtf(sum / got) > voiceWakeRms ? voicedMs + 20 : max(0, voicedMs - 10);
  if (voicedMs >= voiceWakeMs) wakeUp("voice", kVoiceWakeNote);
}

void loadSleepSettings() {
  Preferences prefs;
  if (prefs.begin("eve", true)) {  // read-only; fails when nothing was ever saved
    sleepTimeoutMin = min<uint16_t>(prefs.getUShort("sleep_min", sleepTimeoutMin), kMaxSleepTimeoutMin);
    voiceWake = prefs.getBool("vw_on", voiceWake);
    voiceWakeRms = prefs.getUShort("vw_rms", voiceWakeRms);
    voiceWakeMs = prefs.getUShort("vw_ms", voiceWakeMs);
    moodLights = prefs.getBool("mood_on", moodLights);
    moodBrightness = min<uint8_t>(prefs.getUChar("mood_pct", moodBrightness), 100);
    audio::setVolume(prefs.getUChar("volume", 100));
    prefs.end();
  }
}

void fillSleepStatus(JsonObject o) {
  o["asleep"] = asleep;
  o["timeout_min"] = sleepTimeoutMin;
  o["idle_s"] = (millis() - lastActivityMs) / 1000;
  o["voice_wake"] = voiceWake;
  o["voice_rms"] = voiceWakeRms;
  o["voice_ms"] = voiceWakeMs;
}

// "#sleep" shows the settings, "#sleep {timeout_min, voice_wake, voice_rms, voice_ms}" changes and saves the
// ones given, "#sleep now" puts EVE to sleep, "#sleep wake" wakes her (as touch pad 1). Answer: @sleep {...}.
void runSleepCommand(String arg) {
  arg.trim();
  if (arg == "now") {
    if (backend::inConversation()) backend::toggleConversation();
    fallAsleep("dashboard");
  } else if (arg == "wake") {
    if (asleep) wakeUp("dashboard", kTouchWakeNote);
    noteActivity();
  } else if (!arg.isEmpty()) {
    JsonDocument in;
    if (deserializeJson(in, arg)) {
      Console.println("@sleep {\"error\":\"bad JSON\"}");
      return;
    }
    if (!in["timeout_min"].isNull()) sleepTimeoutMin = constrain(in["timeout_min"].as<int>(), 0, (int)kMaxSleepTimeoutMin);
    if (!in["voice_wake"].isNull()) voiceWake = in["voice_wake"].as<bool>();
    if (!in["voice_rms"].isNull()) voiceWakeRms = constrain(in["voice_rms"].as<int>(), 200, 20000);
    if (!in["voice_ms"].isNull()) voiceWakeMs = constrain(in["voice_ms"].as<int>(), 100, 3000);
    Preferences prefs;
    prefs.begin("eve", false);
    prefs.putUShort("sleep_min", sleepTimeoutMin);
    prefs.putBool("vw_on", voiceWake);
    prefs.putUShort("vw_rms", voiceWakeRms);
    prefs.putUShort("vw_ms", voiceWakeMs);
    prefs.end();
    noteActivity();  // a new timeout counts from now
  }
  JsonDocument doc;
  fillSleepStatus(doc.to<JsonObject>());
  printJsonLine("@sleep ", doc);
}

// Commands from the web dashboard (dashboard/): "#status", "#sensors", "#scan", "#net", "#head", "#test", "#name",
// "#profile", "#vision ip", "#sleep", "#mood", "#volume", "#openai", plus the network commands above. Each answer is one line: "@tag " + JSON.
void runDashboardCommand(String cmd) {
  cmd.trim();
  if (cmd == "status") {
    JsonDocument doc;
    doc["version"] = EVE_FW_VERSION;
    doc["name"] = robotName;
    doc["fw"] = __DATE__ " " __TIME__;
    doc["chip"] = ESP.getChipModel();
    doc["uptime_s"] = millis() / 1000;
    doc["reset_reason"] = (int)esp_reset_reason();  // esp_reset_reason_t: 1 power on, 3 software, 4 panic, 5-7 watchdog, 9 brownout
    doc["heap"] = ESP.getFreeHeap();
    doc["backend"] = backend::isConnected();
    doc["conversation"] = backend::inConversation();
    doc["vision"] = vision::isOnline();
    doc["vision_link"] = vision::linkVia();
    doc["vision_ip"] = vision::ip();
    doc["vision_sessions"] = vision::tcpSessions();
    doc["vision_last_drop"] = vision::lastDrop();
    doc["backend_addr"] = backend::address();
    doc["direct"] = backend::directReady();
    doc["direct_now"] = backend::inDirect();
    if (WiFi.status() == WL_CONNECTED) doc["ip"] = WiFi.localIP().toString();
    doc["wifi_clients"] = console::clients();
    doc["slot"] = ota::slot();
    doc["setup"] = netcfg::inSetup();
    JsonObject toggles = doc["toggles"].to<JsonObject>();
    toggles["s"] = sensorReport;
    toggles["f"] = frameReport;
    toggles["v"] = backend::verbose;
    toggles["u"] = vision::verbose;
    toggles["g"] = followFace;
    toggles["e"] = greetFaces;
    fillSleepStatus(doc["sleep"].to<JsonObject>());
    fillMoodStatus(doc["mood"].to<JsonObject>());
    doc["volume"] = audio::volume();
    printJsonLine("@status ", doc);
  } else if (cmd == "sensors") {
    JsonDocument args;
    JsonDocument doc;
    runTool("read_sensors", args.as<JsonObjectConst>(), doc.to<JsonObject>());
    printJsonLine("@sensors ", doc);
  } else if (cmd == "scan") {
    netcfg::printScan();
  } else if (cmd == "net") {
    netcfg::printStatus();
  } else if (cmd.startsWith("test ")) {
    String name = cmd.substring(5);
    name.trim();
    runTest(name);
  } else if (cmd == "head center" || cmd.startsWith("head ")) {
    // "#head {yaw, pitch}" in degrees (left out = keep), "#head center"; same limits as move_head.
    JsonDocument in;
    JsonDocument args;
    if (cmd == "head center") {
      args["yaw_deg"] = 0;
      args["pitch_deg"] = 0;
    } else if (deserializeJson(in, cmd.substring(5))) {
      Console.println("@head {\"ok\":false,\"error\":\"bad JSON\"}");
      return;
    } else {
      if (!in["yaw"].isNull()) args["yaw_deg"] = in["yaw"].as<float>();
      if (!in["pitch"].isNull()) args["pitch_deg"] = in["pitch"].as<float>();
    }
    JsonDocument doc;
    if (servosFound) {
      runTool("move_head", args.as<JsonObjectConst>(), doc.to<JsonObject>());
    } else {
      doc["ok"] = false;
      doc["error"] = "PCA9685 not found at 0x40 (check I2C wiring and power)";
    }
    printJsonLine("@head ", doc);
  } else if (cmd.startsWith("ota ")) {
    ota::runCommand(cmd.substring(4));
  } else if (cmd.startsWith("wifi ") || cmd.startsWith("backend ")) {
    runNetworkCommand(cmd);
  } else if (cmd == "name" || cmd.startsWith("name ")) {
    runNameCommand(cmd.substring(4));
  } else if (cmd == "profile" || cmd.startsWith("profile ")) {
    runProfileCommand(cmd.substring(7));
  } else if (cmd == "vision ip" || cmd.startsWith("vision ip ")) {
    runVisionIpCommand(cmd.substring(9));
  } else if (cmd == "sleep" || cmd.startsWith("sleep ")) {
    runSleepCommand(cmd.substring(5));
  } else if (cmd == "mood" || cmd.startsWith("mood ")) {
    runMoodCommand(cmd.substring(4));
  } else if (cmd == "openai" || cmd.startsWith("openai ")) {
    backend::openaiCommand(cmd.substring(6));
  } else if (cmd == "lcd" || cmd.startsWith("lcd ")) {
    runLcdCommand(cmd.substring(3));
  } else if (cmd == "volume" || cmd.startsWith("volume ")) {
    String arg = cmd.substring(6);
    arg.trim();
    if (!arg.isEmpty()) saveVolume(arg.toInt());
    Console.printf("@volume {\"volume\":%d}\n", audio::volume());
  } else {
    Console.printf("@error {\"unknown\":\"#%s\"}\n", cmd.c_str());
  }
}

void printHelp() {
  const auto onOff = [](bool on) { return on ? "on" : "off"; };
  Console.println("EVE Main firmware " EVE_FW_VERSION " (" __DATE__ " " __TIME__ ")");
  Console.printf("Robot name: %s\n", robotName.c_str());
  Console.println("Commands (letter + Enter); any longer line is a message to EVE:");
  Console.println("  c  start/end a conversation (also touch pad 1)");
  Console.printf("  s  sensor readings every second (%s)\n", onOff(sensorReport));
  Console.printf("  f  frame time, free heap, expression timing (%s)\n", onOff(frameReport));
  Console.printf("  v  link status: WiFi, connect, reply done (%s)\n", onOff(backend::verbose));
  Console.printf("  u  Vision link status; face/lost/heartbeat events (%s)\n", onOff(vision::verbose));
  Console.println("  {...}  send a JSON command to Vision, e.g. {\"cmd\":\"enroll\",\"id\":\"ahmed\"}");
  Console.println("  w  LED ring test (red, green, blue, white, chase)");
  Console.println("  n  WiFi setup page on the EVE-Setup network (also touch pad 2 held 5 s)");
  Console.println("  #status #sensors #scan #net #wifi add|remove|sync #backend #head  web dashboard commands (JSON answers start with @)");
  Console.println("  #test all|i2c|tof|power|imu|touch|wifi|backend|vision|mic|speaker|leds|display|servo  hardware test, one @test line each");
  Console.println("  #name [new name]  show or change the robot's name (up to 24 characters; also by voice)");
  Console.println("  #openai | #openai {\"key\":\"sk-...\",\"model\":\"gpt-realtime-mini\"}  direct mode: talk to OpenAI without the backend (key \"\" = off)");
  Console.println("  #profile | #profile clear | #profile set <field> <value>  user profile, kept on the backend PC only");
  Console.println("     fields: name, age, health_notes, mood (cheerful gloomy anxious tired neutral other), mood_note");
  Console.println("  #sleep | #sleep now | #sleep wake | #sleep {\"timeout_min\":5,\"voice_wake\":true,\"voice_rms\":1000,\"voice_ms\":400}");
  Console.printf("     idle sleep after %u min (0 = never), voice wake %s; now %s\n", sleepTimeoutMin, onOff(voiceWake),
                asleep ? "asleep" : "awake");
  Console.printf("  #volume [0-100]  speaker volume (%d %%, 100 = loudest; also by voice)\n", audio::volume());
  Console.printf("  #mood | #mood {\"on\":true,\"brightness\":30}  LED rings follow the face and voice (%s, %u %%%s)\n",
                onOff(moodLights), moodBrightness, lightsManual ? ", set_lights in charge" : "");
  Console.printf("  g  head follows the face Vision sees (%s)\n", onOff(followFace));
  Console.printf("  e  greet known faces by name (%s)\n", onOff(greetFaces));
  Console.println("  t speaker test (3 beeps), l mic level, r record and play back (not during a conversation)");
  Console.println("  m head servo test: center, left, right, up, down, center");
#if defined(EVE_DISPLAY_OLED)
  Console.println("  d display test (OLED: all on, all off, border and text, checkerboard), i OLED Hello World, o OLED bus scan");
  Console.printf("  x  idle expression demo: every face in turn (%s)\n", onOff(expressionDemo));
#else
  Console.println("  d display test, b software SPI display test, p display pin blink, k SPI activity");
  Console.println("  x slow hand-driven display test (no library), y display speed ladder, q CLK or DIN check, z display SPI speed sweep");
#endif
}

void runCommand(char key) {
  // The conversation tasks own the mic and speaker; a second reader breaks the I2S RX channel.
  if (backend::inConversation() && strchr("tlr", key)) {
    Console.println("end the conversation first (c)");
    return;
  }
  switch (key) {
#if !defined(EVE_DISPLAY_OLED)
    case 'b': displaySoftSpiTest(); break;
    case 'k': displaySpiActivityTest(); break;
    case 'p': displayPinTest(); break;
    case 'x': displaySlowTest(); break;
    case 'z': displaySpeedSweep(); break;
    case 'y': displaySpeedLadder(); break;
    case 'q': displayClkDinTest(); break;
#endif
#if defined(EVE_DISPLAY_OLED)
    case 'o': oledScan(); break;
    case 'i': oledHelloWorld(); break;
    case 'x':
      expressionDemo = !expressionDemo;
      Console.printf("expression demo: %s\n", expressionDemo ? "on" : "off");
      return;
#endif
    case 'c':  // like touch pad 1
      noteActivity();
      if (asleep) {
        wakeUp("key c", kTouchWakeNote);
      } else {
        backend::toggleConversation();
      }
      return;
    case 'd': displayTest(); break;
    case 's': sensorReport = !sensorReport; return;
    case 'f': frameReport = !frameReport; return;
    case 'v': backend::verbose = !backend::verbose; return;
    case 'h': printHelp(); return;
    case 'u':
      vision::verbose = !vision::verbose;
      vision::printStatus();
      return;
    case 'w': leds::test(); break;
    case 'n': netcfg::startSetup(); return;
    case 'g':
      followFace = !followFace;
      Console.printf("follow face: %s\n", followFace ? "on" : "off");
      return;
    case 'e':
      greetFaces = !greetFaces;
      Console.printf("greet faces: %s\n", greetFaces ? "on" : "off");
      return;
    case 't': playTone(); break;
    case 'l': printMicLevel(); break;
    case 'm': servoTest(); break;
    case 'r': recordAndPlay(); break;
    default: Console.printf("unknown command '%c'\n", key); return;
  }
  eyes.invalidate();
}

// One input line, from the serial port or from the dashboard over WiFi (console.cpp).
void handleLine(String line) {
  line.trim();
  if (line.startsWith(">")) line.remove(0, 1);
  line.trim();
  if (line.startsWith("{")) {
    vision::send(line.c_str());
  } else if (line.startsWith("#")) {
    runDashboardCommand(line.substring(1));
  } else if (line.length() == 1) {
    runCommand(line[0]);
  } else if (line.length() > 1) {
    noteActivity();
    if (asleep) {
      wakeUp("a typed message", nullptr);
      backend::sendText(("(This typed message just woke you up; you are awake now.) " + line).c_str());
    } else {
      backend::sendText(line.c_str());
    }
  }
}

void handleSerial() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c != '\r' && c != '\n') {
      serialLine += c;
      continue;
    }
    handleLine(serialLine);
    serialLine = "";
  }
}

// Tools the model can call (declared in backend/eve_backend/providers.py). Runs in the WebSocket
// callback, so it must return quickly: expressions are only queued here and drawn by loop().
void runTool(const char* name, JsonObjectConst args, JsonObject result) {
  if (strcmp(name, "read_sensors") == 0) {
    const sensors::Readings r = sensors::read();
    if (r.tof) result["distance_mm"] = r.distanceMm;  // -1 = nothing in range
    if (r.imu) {
      JsonArray acc = result["accel_g"].to<JsonArray>();
      JsonArray gyro = result["gyro_dps"].to<JsonArray>();
      for (int i = 0; i < 3; i++) {
        acc.add(roundf(r.accG[i] * 100) / 100);
        gyro.add(roundf(r.gyroDps[i] * 10) / 10);
      }
    }
    if (r.power) {
      result["supply_volts"] = roundf(r.busVolts * 100) / 100;
      result["current_ma"] = lroundf(r.currentMa);
    }
    result["touch_pad_1"] = digitalRead(PIN_TOUCH_1) == HIGH;
    if (PIN_TOUCH_2 >= 0) result["touch_pad_2"] = digitalRead(PIN_TOUCH_2) == HIGH;
    result["head_yaw_deg"] = servos::angle(kServoYaw);
    result["head_pitch_deg"] = servos::angle(kServoPitch);
  } else if (strcmp(name, "move_head") == 0) {
    const float yaw = constrain(args["yaw_deg"] | servos::angle(kServoYaw), -kYawLimitDeg, kYawLimitDeg);
    const float pitch = constrain(args["pitch_deg"] | servos::angle(kServoPitch), -kPitchLimitDeg, kPitchLimitDeg);
    servos::enable(true);
    servos::setAngle(kServoYaw, yaw);
    servos::setAngle(kServoPitch, pitch);
    result["ok"] = true;
    result["yaw_deg"] = yaw;
    result["pitch_deg"] = pitch;
  } else if (strcmp(name, "set_lights") == 0) {
    readyLight = false;
    // Arguments left out keep the current setting. Default when first turned on: warm white, 50 %.
    // Takes the rings over from the mood lights until a call with "auto": true.
    if (args["auto"] | false) {
      lightsManual = false;
      result["ok"] = true;
      result["auto"] = true;
      result["note"] = "your lights follow your face and voice again";
      return;
    }
    lightsManual = true;
    static bool on = false;
    static uint32_t color = 0xFFB060;
    static float brightness = 50;
    on = args["on"] | (args["color"].is<const char*>() || args["brightness"].is<float>() ? true : on);
    const char* hex = args["color"] | "";
    if (strlen(hex) == 7 && hex[0] == '#') color = strtoul(hex + 1, nullptr, 16);
    brightness = constrain(args["brightness"] | brightness, 0.0f, 100.0f);
    leds::set(on, color >> 16, (color >> 8) & 0xFF, color & 0xFF, brightness);
    char current[8];
    snprintf(current, sizeof(current), "#%06lX", static_cast<unsigned long>(color));
    result["ok"] = true;
    result["on"] = on;
    result["color"] = current;
    result["brightness"] = brightness;
  } else if (strcmp(name, "set_volume") == 0) {
    const char* step = args["step"] | "";
    int pct = args["percent"] | audio::volume();
    if (strcmp(step, "up") == 0) pct = audio::volume() + kVolumeStep;
    if (strcmp(step, "down") == 0) pct = audio::volume() - kVolumeStep;
    saveVolume(pct);
    result["ok"] = true;
    result["percent"] = audio::volume();
    if (audio::volume() == 100 && strcmp(step, "up") == 0) result["note"] = "already at the loudest";
  } else if (strcmp(name, "sleep") == 0) {
    fallAsleep("sleep tool");
    result["ok"] = true;
    result["note"] = "you fall asleep once your reply ends; a touch, a typed message or calling you wakes you";
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  } else if (strcmp(name, "set_expression") == 0) {
    const int index = expressions.find(args["name"] | "");
    if (index < 0) {
      result["error"] = "unknown expression";
    } else {
      const float seconds = args["seconds"] | kExpressionHoldMs / 1000.0f;
      requestedHoldMs = constrain(lroundf(seconds * 1000), 1000L, static_cast<long>(kMaxExpressionHoldMs));
      requestedExpression = index;
      result["ok"] = true;
    }
#endif
  } else {
    result["error"] = "unknown tool";
  }
}

// Called for every face event from Vision (about every 200 ms while a face is in view).
void onFace(const vision::Face& face) {
  noteActivity();  // any face, known or not; while asleep it does not wake her
  if (followFace) {
    // x = 0 is the image's left edge, taken to be the robot's left; negative yaw turns the head left.
    // Not yet checked on the real head: if the head turns away from the face, flip the sign here.
    const float dx = face.x - 0.5f;
    const float dy = face.y - 0.5f;
    if (fabsf(dx) > kFollowDeadband || fabsf(dy) > kFollowDeadband) {
      servos::enable(true);
      if (fabsf(dx) > kFollowDeadband) {
        servos::setAngle(kServoYaw, constrain(servos::angle(kServoYaw) + dx * kFollowYawDeg, -kYawLimitDeg, kYawLimitDeg));
      }
      if (fabsf(dy) > kFollowDeadband) {  // y = 0 is the top of the image; positive pitch looks up
        servos::setAngle(kServoPitch, constrain(servos::angle(kServoPitch) - dy * kFollowPitchDeg, -kPitchLimitDeg, kPitchLimitDeg));
      }
    }
  }
  if (greetFaces && !asleep && face.id != "unknown" && backend::isConnected() && !backend::inConversation() &&
      (face.id != greetedId || millis() - greetedMs > kGreetAgainMs)) {
    greetedId = face.id;
    greetedMs = millis();
    Console.printf("vision: %s in view, greeting\n", face.id.c_str());
    const String note = "(" + face.id + " has just come into view in front of you. Greet them briefly by name.)";
    backend::sendText(note.c_str());
  }
}

void describeRobot(JsonObject hello) {
  hello["name"] = robotName;
  JsonArray names = hello["expressions"].to<JsonArray>();
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  for (int i = 0; i < expressions.count(); i++) names.add(expressions.name(i));
#endif
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Console.printf("EVE Main boot | firmware " EVE_FW_VERSION " | chip: %s\n", ESP.getChipModel());
  if (eyes.begin()) {
#if defined(EVE_DISPLAY_OLED)
    if (eyes.screen().onHardwareBus()) {
      Console.printf("Eyes: OLED at 0x%02X on the sensor I2C bus (SDA GPIO%d, SCL GPIO%d)\n", eyes.screen().address(),
                    PIN_I2C_SDA, PIN_I2C_SCL);
    } else {
      Console.printf("Eyes: OLED at 0x%02X on software I2C (SDA GPIO%d, SCL GPIO%d)\n", eyes.screen().address(),
                    eyes.screen().sdaPin(), eyes.screen().sclPin());
    }
#endif
  } else {
#if defined(EVE_DISPLAY_OLED)
    Console.println("Eyes: OLED not found at 0x3C/0x3D on GPIO6/7, both orders tried (check VCC 3.3 V, GND, wires)");
#else
    Console.println("Eyes: frame buffer allocation failed");
#endif
  }
  Console.printf("Audio: %s | type h + Enter for commands\n",
                audio::begin() ? "ok" : "I2S init failed");
  sensors::begin();
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  // Without the OLED its frame buffer is never allocated, so drawing an expression would crash.
  Console.printf("Expressions found: %d\n", eyes.found() ? expressions.begin() : 0);
  nextExpressionMs = millis() + 4000;
#endif
  servosFound = servos::begin();
  if (!servosFound) Console.println("Servos: PCA9685 not found at 0x40");  // outputs stay off until move_head
  pinMode(PIN_TOUCH_1, INPUT);  // TTP223, active high
  if (PIN_TOUCH_2 >= 0) pinMode(PIN_TOUCH_2, INPUT);
  leds::fill(0, 0, 0);  // rings can power up lit
  display::begin();
  vision::begin();
  loadName();
  loadSleepSettings();
  backend::begin(runTool, describeRobot, onBackendMessage);
  // Loop watchdog: loop() stuck for 15 s (longest normal step: the 11 s display test) restarts the board;
  // #status then shows reset_reason 5-7. The LCD bench tests switch it off for their long holds.
  esp_task_wdt_config_t wdt = {};
  wdt.timeout_ms = 15000;
  wdt.trigger_panic = true;
  esp_task_wdt_reconfigure(&wdt);
  enableLoopWDT();
  Console.printf("Reset reason: %d (1 power on, 3 software, 4 panic, 5-7 watchdog, 9 brownout)\n", (int)esp_reset_reason());
}

void loop() {
  if (Serial.available()) handleSerial();
  console::loop(handleLine, ota::write);
  if (ota::active() && console::clients() == 0) ota::abort("dashboard disconnected");
  ota::loop();
  backend::loop();
  vision::loop();
  if (vision::faceIsNew()) onFace(vision::face());
  const bool touch1 = digitalRead(PIN_TOUCH_1) == HIGH;
  if (touch1 && !touch1Was) {
    noteActivity();
    if (asleep) {
      wakeUp("touch", kTouchWakeNote);
    } else {
      backend::toggleConversation();
    }
  }
  touch1Was = touch1;
  const uint32_t now = millis();
  if (asleep && backend::inConversation()) {
    // Let the good-night reply finish, then stop listening.
    if (backend::isSpeaking()) {
      spokeSinceAsleep = true;
    } else if (spokeSinceAsleep || now - asleepSinceMs > kSleepReplyWaitMs) {
      backend::toggleConversation();
      Console.println("asleep: touch pad 1, a typed message or calling EVE wakes her");
    }
  }
  if (backend::inConversation()) noteActivity();
  // millis(), not now: noteActivity() above may have set lastActivityMs after now, and now - lastActivityMs
  // would then wrap to a huge value and put EVE to sleep at once (0.8.6 bug: she fell asleep right after waking).
  if (!asleep && sleepTimeoutMin > 0 && !ota::active() && millis() - lastActivityMs > sleepTimeoutMin * 60000UL) {
    fallAsleep("idle");
  }
  if (!updateReadyLight()) updateMoodLights(now);
  updateDisplay(now);
  if (asleep && voiceWake && !backend::inConversation() && !ota::active()) {
    listenForWake(now);
  } else {
    wakeListenFromMs = 0;
  }
  if (PIN_TOUCH_2 >= 0 && digitalRead(PIN_TOUCH_2) == HIGH) {
    if (touch2SinceMs == 0) touch2SinceMs = now;
    if (now - touch2SinceMs > kSetupHoldMs && !netcfg::inSetup()) netcfg::startSetup();
  } else {
    touch2SinceMs = 0;
  }
  if (sensorReport && now >= nextSensorMs) {
    sensors::print();
    nextSensorMs = now + 1000;
  }
#if defined(EVE_DISPLAY_OLED)
  // Code-drawn expressions (oled_faces.cpp), each an animation loop played without blocking. Which one:
  // asleep first, then a set_expression hold ("neutral" ends a hold), then the conversation (talking while EVE's
  // reply plays, curious while she listens), else the code-drawn idle eyes, or the demo (key x).
  if (requestedExpression >= 0) {
    const bool neutral = requestedExpression == expressions.find("neutral");
    heldExpression = requestedExpression;
    expressionHoldUntil = neutral ? 0 : now + requestedHoldMs;
    requestedExpression = -1;
  }
  if (expressionHoldUntil != 0 && now >= expressionHoldUntil) expressionHoldUntil = 0;
  static bool wasConversing = false;
  if (backend::inConversation() && !wasConversing) expressionHoldUntil = 0;  // a new conversation wakes her
  wasConversing = backend::inConversation();
  int face = -1;
  if (!eyes.found()) {
    // no OLED: nothing to draw
  } else if (asleep) {
    face = expressions.find("sleepy");
  } else if (expressionHoldUntil != 0) {
    face = heldExpression;
  } else if (backend::inConversation()) {
    face = backend::isSpeaking() ? expressions.talking() : expressions.curious();
  } else if (expressionDemo) {
    face = (now / kDemoHoldMs) % expressions.count();
  }
  if (face != activeExpression) {
    activeExpression = face;
    expressionFrame = 0;
    nextExpressionFrameMs = 0;
    if (face < 0) eyes.invalidate();  // back to the code-drawn idle eyes
  }
  if (face >= 0) {
    if (now >= nextExpressionFrameMs) {
      if (face == expressions.talking()) expressions.setMouth(backend::speechLevel());
      expressions.drawFrame(eyes.screen(), face, expressionFrame);
      expressionFrame = (expressionFrame + 1) % expressions.frameCount(face);
      nextExpressionFrameMs = now + Expressions::kFrameMs;
    }
    return;
  }
#elif defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  if (requestedExpression >= 0) {
    const int index = requestedExpression;
    requestedExpression = -1;
    for (int f = 0; f < expressions.frameCount(index); f++) {
      if (f > 0) delay(150);
      expressions.drawFrame(eyes.screen(), index, f);
    }
    expressionHoldUntil = millis() + requestedHoldMs;
    nextExpressionMs = expressionHoldUntil + 4000;
  }
  if (now < expressionHoldUntil) return;
  if (expressionHoldUntil != 0) {
    expressionHoldUntil = 0;
    eyes.invalidate();  // redraw the code-drawn eyes over the expression
  }
  // The expression demo blocks for about a second, too long while a conversation streams audio.
  if (expressions.count() > 0 && now >= nextExpressionMs && !backend::inConversation()) {
    const int frames = expressions.frameCount(demoExpression);
    const uint32_t t0 = millis();
    for (int f = 0; f < frames; f++) {
      expressions.drawFrame(eyes.screen(), demoExpression, f);
      delay(150);
    }
    if (frameReport) Console.printf("expression %d: %d frames in %u ms\n", demoExpression, frames, millis() - t0);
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
    Console.printf("last frame: %.1f ms, free heap: %u\n", eyes.lastFrameMs(), ESP.getFreeHeap());
    nextReportMs = now + 5000;
  }
}
