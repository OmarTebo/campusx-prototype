#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_dht22.h"

void setup() {
  unit_common_init();
  prov_begin();
  mod_dht22_init();
  Serial.println("[TEST] telem_dht22 — DHT22 GPIO15, 5s cadence");
}

void loop() {
  prov_run();
  mod_dht22_run();
}