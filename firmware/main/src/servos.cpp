#include "servos.h"

#include <Arduino.h>
#include <Wire.h>

#include "pins.h"

namespace {
constexpr uint8_t kAddr = 0x40;
constexpr uint8_t kMode1 = 0x00, kPrescale = 0xFE, kLed0OnL = 0x06;
constexpr uint8_t kPrescale50Hz = 121;  // round(25 MHz / (4096 * 50 Hz)) - 1
constexpr float kPeriodUs = 20000;
constexpr float kCenterUs = 1500, kUsPerDeg = 1000.0f / 90;  // 500..2500 us over +-90 deg
float angles[2] = {0, 0};
bool outputsOn = false;

bool write8(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(kAddr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

void setPulseUs(int channel, float us) {
  const uint16_t off = uint16_t(us * 4096 / kPeriodUs);
  Wire.beginTransmission(kAddr);
  Wire.write(kLed0OnL + 4 * channel);
  Wire.write(0);  // ON at count 0
  Wire.write(0);
  Wire.write(off & 0xFF);
  Wire.write(off >> 8);
  Wire.endTransmission();
}
}  // namespace

namespace servos {

bool begin() {
  pinMode(PIN_SERVO_OE, OUTPUT);
  digitalWrite(PIN_SERVO_OE, HIGH);  // outputs off until enable()
  outputsOn = false;
  // Prescale can only be written while asleep; then wake with auto-increment and restart.
  if (!write8(kMode1, 0x10)) return false;
  write8(kPrescale, kPrescale50Hz);
  write8(kMode1, 0x20);
  delay(5);
  write8(kMode1, 0xA0);
  for (int ch = 0; ch < 2; ch++) setAngle(ch, 0);
  return true;
}

void enable(bool on) {
  outputsOn = on;
  digitalWrite(PIN_SERVO_OE, on ? LOW : HIGH);
}

bool enabled() { return outputsOn; }

void setAngle(int channel, float deg) {
  if (channel < 0 || channel > 1) return;
  deg = constrain(deg, -kServoLimitDeg, kServoLimitDeg);
  angles[channel] = deg;
  setPulseUs(channel, kCenterUs + deg * kUsPerDeg);
}

float angle(int channel) { return (channel == 0 || channel == 1) ? angles[channel] : 0; }

}  // namespace servos
