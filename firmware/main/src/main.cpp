// Phase 1: eyes demo. Neutral eyes that blink and glance around at random.
// Voice, emotions and idle behaviors come in later tasks (see PLAN.md).
#include <Arduino.h>

#include "eyes.h"
#include "pins.h"

Eyes eyes;
uint32_t nextBlinkMs = 0;
uint32_t nextLookMs = 0;
uint32_t nextReportMs = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("NOVA Main boot | chip: %s\n", ESP.getChipModel());
  if (!eyes.begin()) {
    Serial.println("Eyes: frame buffer allocation failed");
  }
}

void loop() {
  const uint32_t now = millis();
  if (now >= nextBlinkMs) {
    eyes.blink();
    nextBlinkMs = now + random(2500, 6000);
  }
  if (now >= nextLookMs) {
    eyes.setLookAt(random(-100, 101) / 100.0f, random(-100, 101) / 100.0f);
    nextLookMs = now + random(1200, 3500);
  }
  eyes.update(now);
  if (now >= nextReportMs) {
    Serial.printf("last frame: %.1f ms, free heap: %u\n", eyes.lastFrameMs(), ESP.getFreeHeap());
    nextReportMs = now + 5000;
  }
}
