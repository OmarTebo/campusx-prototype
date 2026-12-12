#pragma once
#include <Arduino.h>
#include <DHT.h>
#include <I2S.h>
#include <math.h>

// Pin definitions (gas sensors MQ135/MQ2/MQ7 removed per instructions)
const int PIN_LDR     = 39;   // SENSOR_VN, LDR(12mm) + R8(10k) divider to 3.3V/GND
const int PIN_DHT     = 15;   // DHT22 data (J1 pin 2)
const int PIN_PIR     = 27;   // HC-SR501 output (J6 pin 2), 5V powered, ~60s warm-up
const int PIN_FAN     = 13;   // BC337 base via 330R + 10k pulldown, relay active HIGH
const int PIN_MIC_SCK = 26;   // INMP441 SCK
const int PIN_MIC_WS  = 25;   // INMP441 WS
const int PIN_MIC_SD  = 14;   // INMP441 SD (L/R tied to GND -> left slot)

// Constants
const unsigned long REPORT_MS  = 2500;   // DHT22 needs >= 2 s between reads
const unsigned long FAN_ON_MS  = 3000;   // fan pulse duration
const unsigned long PIR_WARMUP = 60000;  // HC-SR501 warm-up

// Shared objects (defined in common.cpp)
extern DHT dht;
extern I2SClass i2s;

// Shared state
extern bool micReady;
extern bool fanOn;
extern unsigned long fanStart;

// Shared functions
void boardInit();
void handleFanTimeout();
void startFanPulse();
uint32_t readMilliVolts(int pin);
