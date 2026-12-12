#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_fan_cmd.h"

void setup() {
  unit_common_init();
  prov_begin();
  mod_fan_cmd_init();

  g_mqtt.set_command_callback([](const char* command_id, const char* type, const char* payload) {
    Serial.print("[CMD] id="); Serial.print(command_id);
    Serial.print(" type="); Serial.print(type);
    Serial.print(" payload="); Serial.println(payload);
    bool on = false;
    if (strcmp(payload, "on") == 0 || strcmp(payload, "true") == 0) on = true;
    else if (strcmp(payload, "1") == 0) on = true;
    mod_fan_cmd_set_state(on);
    char result[64];
    snprintf(result, sizeof(result), "{\"state\":\"%s\"}", on ? "on" : "off");
    g_mqtt.publish_command_response(command_id, true, "completed", result);
  });

  Serial.println("[TEST] telem_fan_cmd — Fan GPIO13, MQTT set_state + response");
}

void loop() {
  prov_run();
  mod_fan_cmd_run();
}