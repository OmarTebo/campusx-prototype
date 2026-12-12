#include "common.h"

void setup() {
  boardInit();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= REPORT_MS) {
    last = millis();
    uint32_t mv = readMilliVolts(PIN_LDR);
    Serial.printf("LDR    %4lu mV  (higher = brighter)\n", (unsigned long)mv);
  }
}
