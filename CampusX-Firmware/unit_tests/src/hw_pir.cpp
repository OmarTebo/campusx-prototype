#include "common.h"

void setup() {
  boardInit();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= REPORT_MS) {
    last = millis();
    Serial.printf("PIR    %s%s\n",
                  digitalRead(PIN_PIR) ? "MOTION" : "no motion",
                  millis() < PIR_WARMUP ? "  (warming up, ignore)" : "");
  }
}
