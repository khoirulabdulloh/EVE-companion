// Phase 1: eyes demo. Code-drawn eyes blink and glance around; on the 16 MB builds (C5, S3), expression
// images from the `expr` flash partition are played one after another when present.
// Voice, emotions and idle behaviors come in later tasks (see PLAN.md).
#include <Arduino.h>

#include "eyes.h"
#include "pins.h"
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

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("EVE Main boot | chip: %s\n", ESP.getChipModel());
  if (!eyes.begin()) {
    Serial.println("Eyes: frame buffer allocation failed");
  }
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  Serial.printf("Expressions found: %d\n", expressions.begin());
  nextExpressionMs = millis() + 4000;
#endif
}

void loop() {
  const uint32_t now = millis();
#if defined(EVE_BOARD_S3) || defined(EVE_BOARD_C5)
  if (expressions.count() > 0 && now >= nextExpressionMs) {
    const int frames = expressions.frameCount(demoExpression);
    const uint32_t t0 = millis();
    for (int f = 0; f < frames; f++) {
      expressions.drawFrame(eyes.tft(), demoExpression, f);
      delay(150);
    }
    Serial.printf("expression %d: %d frames in %u ms\n", demoExpression, frames, millis() - t0);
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
  if (now >= nextReportMs) {
    Serial.printf("last frame: %.1f ms, free heap: %u\n", eyes.lastFrameMs(), ESP.getFreeHeap());
    nextReportMs = now + 5000;
  }
}
