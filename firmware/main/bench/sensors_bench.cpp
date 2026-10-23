// Bench firmware (env eve_c5_sensors): I2C sensors, head servos, touch pads and speaker; no display or expressions.
// Touch pads (TTP223, active high) print an event on every press and release.
// Prints MPU6050, VL53L0X and INA219 readings twice a second.
// Serial keys: i = rescan I2C, s = sensor printing on/off,
//   e = servo outputs on/off, c = center, a/d = yaw -/+10, w/x = pitch +/-10, v = slow sweep,
//   t = speaker test tones (MAX98357A), + / - = tone volume, l = mic level, r = record 3 s and play back.
#include <Arduino.h>

#include "audio.h"
#include "pins.h"
#include "sensors.h"
#include "servos.h"

bool printSensors = true;
uint32_t nextPrintMs = 0;
const int touchPins[3] = {PIN_TOUCH_1, PIN_TOUCH_2, PIN_TOUCH_3};
bool touchState[3] = {false, false, false};
uint32_t touchSinceMs[3] = {0, 0, 0};
int toneAmp = 4000;  // of 32767; starts at about 1/8 full scale

// 440, 880 and 1320 Hz for 0.5 s each, so a missing or distorted tone is easy to notice.
void playTones() {
  Serial.printf("speaker: tones 440/880/1320 Hz, amplitude %d\n", toneAmp);
  int16_t block[256];
  for (int f : {440, 880, 1320}) {
    uint32_t phase = 0;
    for (uint32_t sent = 0; sent < AUDIO_RATE / 2; sent += 256) {
      for (int i = 0; i < 256; i++, phase++) block[i] = toneAmp * sinf(2 * PI * f * phase / AUDIO_RATE);
      audio::write(block, 256);
    }
  }
  int16_t silence[256] = {};
  for (int n = 0; n < 8; n++) audio::write(silence, 256);  // flush so the last tone does not repeat from the DMA buffers
  Serial.println("speaker: done");
}

// Mic level every 100 ms for 3 s. Quiet room vs. talking should differ clearly; all zeros or a
// constant value means no data from the INMP441.
void printMicLevel() {
  int16_t block[AUDIO_RATE / 10];  // 100 ms
  audio::read(block, AUDIO_RATE / 10);  // drop stale samples queued while nobody was reading
  for (int n = 0; n < 30; n++) {
    const size_t got = audio::read(block, AUDIO_RATE / 10);
    int peak = 0;
    float sum = 0;
    for (size_t i = 0; i < got; i++) {
      peak = max(peak, abs(block[i]));
      sum += float(block[i]) * block[i];
    }
    Serial.printf("mic: rms %5.0f  peak %5d  first %6d\n", got ? sqrtf(sum / got) : 0.0f, peak, got ? block[0] : 0);
  }
}

void recordAndPlay() {
  const size_t count = AUDIO_RATE * 3;
  int16_t* rec = static_cast<int16_t*>(malloc(count * sizeof(int16_t)));
  if (!rec) {
    Serial.println("record: out of memory");
    return;
  }
  audio::read(rec, 1600);  // drop stale samples
  Serial.println("record: speak now (3 s)");
  const size_t got = audio::read(rec, count);
  // Noise gate for the playback only: 10 ms blocks quieter than the background hiss are turned
  // down to 1/10, so the pauses between words play back nearly silent.
  constexpr size_t kGateBlock = AUDIO_RATE / 100;
  constexpr float kGateRms = 1500;
  for (size_t b = 0; b + kGateBlock <= got; b += kGateBlock) {
    float sum = 0;
    for (size_t i = b; i < b + kGateBlock; i++) sum += float(rec[i]) * rec[i];
    if (sqrtf(sum / kGateBlock) < kGateRms) {
      for (size_t i = b; i < b + kGateBlock; i++) rec[i] /= 10;
    }
  }
  Serial.printf("record: %u samples, playing back\n", got);
  audio::write(rec, got);
  int16_t silence[256] = {};
  for (int n = 0; n < 8; n++) audio::write(silence, 256);
  free(rec);
  Serial.println("record: done");
}

void pollTouch() {
  for (int i = 0; i < 3; i++) {
    if (touchPins[i] < 0) continue;
    const bool on = digitalRead(touchPins[i]) == HIGH;
    if (on == touchState[i]) continue;
    const uint32_t now = millis();
    touchState[i] = on;
    if (on) {
      Serial.printf("touch %d (GPIO %d): pressed\n", i + 1, touchPins[i]);
    } else {
      Serial.printf("touch %d (GPIO %d): released after %u ms\n", i + 1, touchPins[i], now - touchSinceMs[i]);
    }
    touchSinceMs[i] = now;
  }
}

void printServos() {
  Serial.printf("servos: %s, yaw %.0f, pitch %.0f\n", servos::enabled() ? "ON" : "off", servos::angle(kServoYaw),
                servos::angle(kServoPitch));
}

void sweep(int channel) {
  for (int d = 0; d >= -45; d--) { servos::setAngle(channel, d); delay(20); }
  for (int d = -45; d <= 45; d++) { servos::setAngle(channel, d); delay(20); }
  for (int d = 45; d >= 0; d--) { servos::setAngle(channel, d); delay(20); }
}

void handleKey(char k) {
  switch (k) {
    case 'i': sensors::begin(); servos::begin(); break;  // rescan also re-inits the PCA9685 (outputs off)
    case 's': printSensors = !printSensors; return;
    case 'e': servos::enable(!servos::enabled()); break;
    case 'c': servos::setAngle(kServoYaw, 0); servos::setAngle(kServoPitch, 0); break;
    case 'a': servos::setAngle(kServoYaw, servos::angle(kServoYaw) - 10); break;
    case 'd': servos::setAngle(kServoYaw, servos::angle(kServoYaw) + 10); break;
    case 'w': servos::setAngle(kServoPitch, servos::angle(kServoPitch) + 10); break;
    case 'x': servos::setAngle(kServoPitch, servos::angle(kServoPitch) - 10); break;
    case 'v':
      if (!servos::enabled()) Serial.println("servos: outputs are off, press e first");
      Serial.println("servos: sweeping yaw, then pitch (+-45 deg)");
      sweep(kServoYaw);
      sweep(kServoPitch);
      break;
    case 't': playTones(); return;
    case 'l': printMicLevel(); return;
    case 'r': recordAndPlay(); return;
    case '+': toneAmp = min(toneAmp * 2, 32000); Serial.printf("speaker: amplitude %d\n", toneAmp); return;
    case '-': toneAmp = max(toneAmp / 2, 250); Serial.printf("speaker: amplitude %d\n", toneAmp); return;
    default: return;
  }
  printServos();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EVE I2C bench | chip: %s\n", ESP.getChipModel());
  Serial.println("keys: i rescan, s sensors on/off, e servos on/off, c center, a/d yaw, w/x pitch, v sweep, t tones, +/- volume, l mic level, r record");
  sensors::begin();
  Serial.println(servos::begin() ? "PCA9685: ok, 50 Hz, outputs off (press e)" : "PCA9685: not found at 0x40");
  for (int i = 0; i < 3; i++) {
    if (touchPins[i] >= 0) pinMode(touchPins[i], INPUT_PULLDOWN);  // pull-down: an unplugged pad reads as released
  }
  Serial.printf("touch pads on GPIO %d, %d, %d (-1 = not assigned)\n", PIN_TOUCH_1, PIN_TOUCH_2, PIN_TOUCH_3);
  Serial.printf("I2S audio: %s (BCLK %d, LRC %d, DIN %d)\n", audio::begin() ? "ok" : "init failed", PIN_AMP_BCLK,
                PIN_AMP_LRC, PIN_AMP_DIN);
}

void loop() {
  while (Serial.available()) handleKey(Serial.read());
  pollTouch();
  if (printSensors && millis() >= nextPrintMs) {
    sensors::print();
    nextPrintMs = millis() + 500;
  }
  delay(10);
}
