#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_ldr.h"

void setup() {
  unit_common_init();
  prov_begin();
  mod_ldr_init();
  Serial.println("[TEST] telem_ldr — LDR GPIO39, 5s cadence");
}

void loop() {
  prov_run();
  mod_ldr_run();
}