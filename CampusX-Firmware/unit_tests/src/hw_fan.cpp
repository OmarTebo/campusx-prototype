#include "common.h"

void setup() {
  boardInit();
  Serial.println("FAN test ready: send 'f' to pulse fan for 3 s");
}

void loop() {
  handleFanTimeout();
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'f' || c == 'F') {
      startFanPulse();
    }
  }
}
