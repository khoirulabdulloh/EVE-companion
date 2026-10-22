// Bench firmware (env eve_c5_sensors): I2C sensors, head servos and touch pads; no display, audio or expressions.
// Touch pads (TTP223, active high) print an event on every press and release.
// Prints MPU6050, VL53L0X and INA219 readings twice a second.
// Serial keys: i = rescan I2C, s = sensor printing on/off,
//   e = servo outputs on/off, c = center, a/d = yaw -/+10, w/x = pitch +/-10, v = slow sweep.
#include <Arduino.h>

#include "pins.h"
#include "sensors.h"
#include "servos.h"

bool printSensors = true;
uint32_t nextPrintMs = 0;
const int touchPins[3] = {PIN_TOUCH_1, PIN_TOUCH_2, PIN_TOUCH_3};
bool touchState[3] = {false, false, false};
uint32_t touchSinceMs[3] = {0, 0, 0};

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
    default: return;
  }
  printServos();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EVE I2C bench | chip: %s\n", ESP.getChipModel());
  Serial.println("keys: i rescan, s sensors on/off, e servos on/off, c center, a/d yaw, w/x pitch, v sweep");
  sensors::begin();
  Serial.println(servos::begin() ? "PCA9685: ok, 50 Hz, outputs off (press e)" : "PCA9685: not found at 0x40");
  for (int i = 0; i < 3; i++) {
    if (touchPins[i] >= 0) pinMode(touchPins[i], INPUT_PULLDOWN);  // pull-down: an unplugged pad reads as released
  }
  Serial.printf("touch pads on GPIO %d, %d, %d (-1 = not assigned)\n", PIN_TOUCH_1, PIN_TOUCH_2, PIN_TOUCH_3);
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
