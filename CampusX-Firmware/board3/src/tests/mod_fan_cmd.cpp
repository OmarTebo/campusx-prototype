#include <Arduino.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "tests/mod_fan_cmd.h"

// ---------------------------------------------------------------------------
// Fan command module — GPIO13 relay, MQTT set_state + command-response
// ---------------------------------------------------------------------------
static bool g_active = false;
static bool g_fan_state = false;
static unsigned long g_last_heartbeat = 0;

static void set_fan(bool on) {
  g_fan_state = on;
  digitalWrite(PIN_FAN_RELAY, on ? HIGH : LOW);
  Serial.print("[FAN] relay ");
  Serial.print(on ? "ON (HIGH)" : "OFF (LOW)");
  Serial.print(" -> state=");
  Serial.println(g_fan_state ? "true" : "false");
}

void mod_fan_cmd_init() {
  pinMode(PIN_FAN_RELAY, OUTPUT);
  digitalWrite(PIN_FAN_RELAY, LOW);
  g_fan_state = false;
  g_last_heartbeat = 0;
  g_active = false;
  Serial.println("[MOD] fan_cmd initialized — GPIO13 (active HIGH)");
}

void mod_fan_cmd_run() {
  if (!g_active) return;

  unsigned long now = millis();
  if (now - g_last_heartbeat < TELEMETRY_INTERVAL_MS && g_last_heartbeat != 0) return;
  g_last_heartbeat = now;

  char payload[256];
  size_t used = 0;
  used = unit_json_open_object(payload, sizeof(payload), used);
  used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
  used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

  char msg_id[64];
  unit_build_message_id(msg_id, sizeof(msg_id));
  used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

  used = unit_json_append_array_key(payload, sizeof(payload), used, "readings");
  used = unit_json_open_array(payload, sizeof(payload), used);
  used = unit_json_append_reading_bool(payload, sizeof(payload), used, "fan_state", g_fan_state);
  used = unit_json_close_array(payload, sizeof(payload), used);
  used = unit_json_close_object(payload, sizeof(payload), used);

  if (used >= sizeof(payload) - 1) {
    Serial.println("[FAN] Payload truncated, skipping publish");
    return;
  }

  Serial.print("[FAN] heartbeat state=");
  Serial.print(g_fan_state ? "true" : "false");
  Serial.print(" | "); Serial.println(payload);

  if (g_mqtt.connected()) {
    g_mqtt.publish_telemetry(payload);
  }
}

void mod_fan_cmd_set_active(bool active) { g_active = active; }

// Exposed for the combined menu + serial single-char control
bool mod_fan_cmd_get_state() { return g_fan_state; }
void mod_fan_cmd_set_state(bool on) { set_fan(on); }

// MQTT command callback registration is handled in main_combined.cpp
