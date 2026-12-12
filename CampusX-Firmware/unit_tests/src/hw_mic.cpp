#include "common.h"

void setup() {
  boardInit();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= REPORT_MS) {
    last = millis();

    if (!micReady) {
      Serial.println("MIC    FAIL - I2S did not start");
      return;
    }

    static int32_t buf[512];
    // Non-blocking read; first call flushes old samples, second one is measured
    // read() has an internal 1 s timeout; returns 0 if no data available
    size_t bytes = 0;
    for (int i = 0; i < 2; i++) {
      bytes = i2s.read((char *)buf, sizeof(buf));
      if (bytes > 0) break;
    }
    int n = bytes / sizeof(int32_t);
    if (n == 0) {
      Serial.println("MIC    FAIL - no samples");
      return;
    }

    double mean = 0;
    for (int i = 0; i < n; i++) mean += (buf[i] >> 8);   // 24-bit data from 32-bit slot
    mean /= n;

    double sq = 0;
    for (int i = 0; i < n; i++) {
      double v = (buf[i] >> 8) - mean;
      sq += v * v;
    }
    double rms = sqrt(sq / n);

    if (rms < 1.0) {
      Serial.println("MIC    FAIL - flat signal: check SD/WS/SCK/VDD");
    } else {
      Serial.printf("MIC    RMS %.0f | %.1f dBFS  (clap: value should rise)\n",
                    rms, 20.0 * log10(rms / 8388607.0));
    }
  }
}
