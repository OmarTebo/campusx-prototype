#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_pir.h"

void setup() {
  unit_common_init();
  prov_begin();
  mod_pir_init();
  Serial.println("[TEST] telem_pir — PIR GPIO27, ~60s warm-up");
}

void loop() {
  prov_run();
  mod_pir_run();
}