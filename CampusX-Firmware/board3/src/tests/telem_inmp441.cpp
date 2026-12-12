#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_inmp441.h"

void setup() {
  unit_common_init();
  prov_begin();
  mod_inmp441_init();
  Serial.println("[TEST] telem_inmp441 — INMP441 SD14/SCK26/WS25, 5s cadence");
}

void loop() {
  prov_run();
  mod_inmp441_run();
}