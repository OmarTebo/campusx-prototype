#include "common.h"

// Per-sensor enable flags
bool enDHT = true;
bool enLDR = true;
bool enPIR = true;
bool enMIC = true;
bool enFAN = true;
bool soloMode = false;  // 's' = silence all reporting

void printHelp() {
  Serial.println(F("\n=== CampusX Hardware Diagnostic ==="));
  Serial.println(F(" 1 = toggle DHT22      (GPIO15)"));
  Serial.println(F(" 2 = toggle LDR        (GPIO39)"));
  Serial.println(F(" 3 = toggle PIR        (GPIO27)"));
  Serial.println(F(" 4 = toggle MIC        (INMP441 I2S)"));
  Serial.println(F(" 5 = toggle FAN        (GPIO13 relay)"));
  Serial.println(F(" f = pulse fan 3s      (GPIO13 relay)"));
  Serial.println(F(" a = enable all sensors"));
  Serial.println(F(" s = silence/solo mode (disable all reporting)"));
  Serial.println(F(" h = help"));
  Serial.println(F("----------------------------------------"));
}

void setup() {
  boardInit();
  printHelp();
}

void loop() {
  handleFanTimeout();

  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case '1': enDHT = !enDHT;  Serial.printf("DHT22 %s\n",  enDHT ? "ON"  : "OFF"); break;
      case '2': enLDR = !enLDR;  Serial.printf("LDR   %s\n",  enLDR ? "ON"  : "OFF"); break;
      case '3': enPIR = !enPIR;  Serial.printf("PIR   %s\n",  enPIR ? "ON"  : "OFF"); break;
      case '4': enMIC = !enMIC;  Serial.printf("MIC   %s\n",  enMIC ? "ON"  : "OFF"); break;
      case '5': enFAN = !enFAN;  Serial.printf("FAN   %s\n",  enFAN ? "ON"  : "OFF"); break;
      case 'f': case 'F': startFanPulse(); break;
      case 'a': case 'A':
        enDHT = enLDR = enPIR = enMIC = enFAN = true;
        soloMode = false;
        Serial.println(F("ALL ON"));
        break;
      case 's': case 'S':
        enDHT = enLDR = enPIR = enMIC = enFAN = false;
        soloMode = true;
        Serial.println(F("SILENCE - all sensors off"));
        break;
      case 'h': case 'H': printHelp(); break;
    }
  }

  static unsigned long last = 0;
  if (millis() - last >= REPORT_MS && !soloMode) {
    last = millis();
    Serial.printf("\n--- t = %lu s ---\n", millis() / 1000);

    if (enDHT) {
      float h = dht.readHumidity();
      float t = dht.readTemperature();
      if (isnan(h) || isnan(t)) Serial.println("DHT22 FAIL - no response on GPIO15");
      else Serial.printf("DHT22  %.1f C | %.1f %%RH\n", t, h);
    }

    if (enLDR) {
      uint32_t mv = readMilliVolts(PIN_LDR);
      Serial.printf("LDR    %4lu mV  (higher = brighter)\n", (unsigned long)mv);
    }

    if (enPIR) {
      Serial.printf("PIR    %s%s\n",
                    digitalRead(PIN_PIR) ? "MOTION" : "no motion",
                    millis() < PIR_WARMUP ? "  (warming up, ignore)" : "");
    }

    if (enMIC) {
      if (!micReady) {
        Serial.println("MIC    FAIL - I2S did not start");
      } else {
        static int32_t buf[512];
        size_t bytes = i2s.read((char *)buf, sizeof(buf));
        int n = bytes / sizeof(int32_t);
        if (n == 0) {
          Serial.println("MIC    no samples");
        } else {
          double mean = 0;
          for (int i = 0; i < n; i++) mean += (buf[i] >> 8);
          mean /= n;
          double sq = 0;
          for (int i = 0; i < n; i++) { double v = (buf[i] >> 8) - mean; sq += v * v; }
          double rms = sqrt(sq / n);
          if (rms < 1.0) Serial.println("MIC    flat signal");
          else Serial.printf("MIC    RMS %.0f | %.1f dBFS\n", rms, 20.0 * log10(rms / 8388607.0));
        }
      }
    }
  }
}
