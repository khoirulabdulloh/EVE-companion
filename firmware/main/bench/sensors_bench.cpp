// I2C sensor bench firmware (env eve_c5_sensors): no display, audio or expressions.
// Prints MPU6050, VL53L0X and INA219 readings twice a second. Serial key i = rescan the bus.
#include <Arduino.h>

#include "sensors.h"

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EVE sensor bench | chip: %s | serial key: i = rescan I2C\n", ESP.getChipModel());
  sensors::begin();
}

void loop() {
  if (Serial.available() && Serial.read() == 'i') sensors::begin();
  sensors::print();
  delay(500);
}
