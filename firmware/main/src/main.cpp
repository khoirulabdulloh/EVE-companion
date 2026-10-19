// Phase 1 scaffold: boots and reports the board. Peripherals come next (see PLAN.md).
#include <Arduino.h>

#include "pins.h"

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("NOVA Main boot | chip: %s | I2C SDA=%d SCL=%d\n", ESP.getChipModel(), PIN_I2C_SDA, PIN_I2C_SCL);
}

void loop() {
  delay(1000);
}
