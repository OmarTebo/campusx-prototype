/*
  CampusX prototype - hardware test sketch (ESP32-DevKitC)

  Needs:
    - Arduino-ESP32 core 3.x (for ESP_I2S.h)
    - "DHT sensor library" by Adafruit (+ "Adafruit Unified Sensor")

  Serial Monitor: 115200 baud
    f = pulse fan for 3 s
    h = help
*/

#include <ESP_I2S.h>
#include <DHT.h>
#include <math.h>
#include <Arduino.h>

// Pins, as wired in the schematic
const int PIN_MQ135   = 34;
const int PIN_MQ2     = 35;
const int PIN_MQ7     = 36;
const int PIN_LDR     = 39;
const int PIN_DHT     = 15;
const int PIN_PIR     = 27;
const int PIN_FAN     = 13;   // HIGH = relay on = fan on
const int PIN_I2S_SCK = 26;
const int PIN_I2S_WS  = 25;
const int PIN_I2S_SD  = 14;

const float MQ_DIVIDER = 2.0;               // 10k / 10k
const unsigned long REPORT_MS  = 2500;      // DHT22 needs >= 2 s
const unsigned long FAN_ON_MS  = 3000;
const unsigned long PIR_WARMUP = 60000;

DHT dht(PIN_DHT, DHT22);
I2SClass i2s;

bool micReady = false;
bool fanOn = false;
unsigned long fanStart = 0;
unsigned long lastReport = 0;

void startFanPulse() {
  digitalWrite(PIN_FAN, HIGH);
  fanOn = true;
  fanStart = millis();
  Serial.println("[FAN] ON - relay should click and fan should spin");
}

uint32_t readMilliVolts(int pin) {
  uint32_t sum = 0;
  for (int i = 0; i < 32; i++) sum += analogReadMilliVolts(pin);
  return sum / 32;
}

void reportMQ(const char *name, int pin) {
  uint32_t mv = readMilliVolts(pin);
  float aout = mv * MQ_DIVIDER / 1000.0;
  const char *note = "";
  if (mv < 50)        note = "  <-- near 0 V: check wiring / 5 V / warm-up";
  else if (mv > 2450) note = "  <-- near full scale: warming up, high gas or fault";
  Serial.printf("%-6s ADC %4lu mV | AOUT %.2f V%s\n", name, (unsigned long)mv, aout, note);
}

void reportLight() {
  uint32_t mv = readMilliVolts(PIN_LDR);
  Serial.printf("LDR    %4lu mV  (higher = brighter)\n", (unsigned long)mv);
}

void reportDHT() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (isnan(h) || isnan(t)) Serial.println("DHT22  FAIL - no response on GPIO15");
  else Serial.printf("DHT22  %.1f C | %.1f %%RH\n", t, h);
}

void reportPIR() {
  Serial.printf("PIR    %s%s\n",
                digitalRead(PIN_PIR) ? "MOTION" : "no motion",
                millis() < PIR_WARMUP ? "  (warming up, ignore)" : "");
}

void reportMic() {
  if (!micReady) {
    Serial.println("MIC    FAIL - I2S did not start");
    return;
  }

  static int32_t buf[512];
  size_t bytes = 0;
  // First read flushes old samples, second one is measured
  for (int i = 0; i < 2; i++) bytes = i2s.readBytes((char *)buf, sizeof(buf));
  int n = bytes / sizeof(int32_t);
  if (n == 0) {
    Serial.println("MIC    FAIL - no samples");
    return;
  }

  double mean = 0;
  for (int i = 0; i < n; i++) mean += (buf[i] >> 8);   // 24-bit data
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

void setup() {
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);

  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== CampusX hardware test ===");

  pinMode(PIN_PIR, INPUT);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  dht.begin();

  i2s.setPins(PIN_I2S_SCK, PIN_I2S_WS, -1, PIN_I2S_SD);
  // L/R is tied to GND, so the mic sends on the left slot
  micReady = i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT,
                       I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT);

  startFanPulse();
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'f') startFanPulse();
    else if (c == 'h') Serial.println("f = pulse fan, h = help");
  }

  if (fanOn && millis() - fanStart >= FAN_ON_MS) {
    digitalWrite(PIN_FAN, LOW);
    fanOn = false;
    Serial.println("[FAN] OFF");
  }

  if (millis() - lastReport >= REPORT_MS) {
    lastReport = millis();
    Serial.printf("\n--- t = %lu s ---\n", millis() / 1000);
    reportMQ("MQ135", PIN_MQ135);
    reportMQ("MQ2", PIN_MQ2);
    reportMQ("MQ7", PIN_MQ7);
    reportLight();
    reportDHT();
    reportPIR();
    reportMic();
  }
}