#include "common.h"

void setup() {
  boardInit();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= REPORT_MS) {
    last = millis();
    float h = dht.readHumidity();
    float t = dht.readTemperature();
    if (isnan(h) || isnan(t)) {
      Serial.println("DHT22 FAIL - no response on GPIO15");
    } else {
      Serial.printf("DHT22  %.1f C | %.1f %%RH\n", t, h);
    }
  }
}
