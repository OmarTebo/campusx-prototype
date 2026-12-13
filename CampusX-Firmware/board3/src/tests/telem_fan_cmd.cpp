#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "tests/mod_fan_cmd.h"

static bool g_mqtt_ready = false;

void setup() {
  unit_common_init();
  prov_begin();
  mod_fan_cmd_init();
  mod_fan_cmd_set_active(true);

  g_mqtt.set_command_callback([](const char* command_id, const char* type, const char* payload) {
    Serial.print("[CMD] id="); Serial.print(command_id);
    Serial.print(" type="); Serial.print(type);
    Serial.print(" payload="); Serial.println(payload);

    if (strcmp(type, "set_state") != 0) {
      g_mqtt.publish_command_response(command_id, false, "failed", "{\"error\":\"unsupported_command_type\"}");
      return;
    }

    bool on = false;
    if (strcmp(payload, "on") == 0 || strcmp(payload, "true") == 0 || strcmp(payload, "1") == 0) {
      on = true;
    } else if (strcmp(payload, "off") == 0 || strcmp(payload, "false") == 0 || strcmp(payload, "0") == 0) {
      on = false;
    } else {
      g_mqtt.publish_command_response(command_id, false, "failed", "{\"error\":\"invalid_state\"}");
      return;
    }

    mod_fan_cmd_set_state(on);
    char result[64];
    snprintf(result, sizeof(result), "{\"state\":\"%s\"}", on ? "on" : "off");
    g_mqtt.publish_command_response(command_id, true, "completed", result);
  });

  Serial.println("[TEST] telem_fan_cmd — Fan GPIO13, MQTT set_state + response");
}

void loop() {
  prov_run();

  if (prov_wifi_connected() && !g_mqtt_ready) {
    g_mqtt.begin(prov_get_mqtt_host(), prov_get_mqtt_port(), prov_get_device_code());
    g_mqtt_ready = true;
  }
  if (g_mqtt_ready) {
    g_mqtt.run();
  }

  mod_fan_cmd_run();
}
