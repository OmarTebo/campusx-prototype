#include "common.h"

DHT dht(PIN_DHT, DHT22);
I2SClass i2s(0, 0, PIN_MIC_SD, PIN_MIC_SCK, PIN_MIC_WS);  // deviceIndex=0, clockGen=0, sdPin=14(SD), sckPin=26(SCK), fsPin=25(WS)

bool micReady = false;
bool fanOn = false;
unsigned long fanStart = 0;

void boardInit() {
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);

  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== CampusX hardware test ===");

  pinMode(PIN_PIR, INPUT);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  dht.begin();

  // Pins set in constructor: SD=GPIO14, SCK=GPIO26, WS=GPIO25
  // INMP441: standard I2S (PHILIPS mode), 16000 Hz, 32-bit slots (24-bit data)
  micReady = i2s.begin(I2S_PHILIPS_MODE, 16000, 32);
  if (!micReady) {
    Serial.println("[MIC] I2S failed to start");
  }
}

void handleFanTimeout() {
  if (fanOn && millis() - fanStart >= FAN_ON_MS) {
    digitalWrite(PIN_FAN, LOW);
    fanOn = false;
    Serial.println("[FAN] OFF");
  }
}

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
