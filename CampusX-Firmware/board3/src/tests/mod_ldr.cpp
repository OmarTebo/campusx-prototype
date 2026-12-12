#include <Arduino.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_ldr.h"

// ---------------------------------------------------------------------------
// LDR module — GPIO39 (ADC1_CH3), 12mm LDR + 10k pulldown, 5s cadence
// ---------------------------------------------------------------------------
static unsigned long g_last_publish = 0;
static bool g_active = false;

void mod_ldr_init() {
  pinMode(PIN_LDR, INPUT);
  g_last_publish = 0;
  g_active = false;
  Serial.println("[MOD] ldr initialized — GPIO39");
}

void mod_ldr_run() {
  if (!g_active) return;

  unsigned long now = millis();
  if (now - g_last_publish < TELEMETRY_INTERVAL_MS && g_last_publish != 0) return;
  g_last_publish = now;

  int raw = analogRead(PIN_LDR);
  float mv = analogReadMilliVolts(PIN_LDR);
  float pct = mv / 3300.0f * 100.0f;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;

  char payload[256];
  size_t used = 0;
  used = unit_json_open_object(payload, sizeof(payload), used);
  used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
  used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

  char msg_id[64];
  unit_build_message_id(msg_id, sizeof(msg_id));
  used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

  used = unit_json_open_array(payload, sizeof(payload), used);
  used = unit_json_append_reading(payload, sizeof(payload), used, "light_intensity", pct, "%");
  used = unit_json_close_array(payload, sizeof(payload), used);
  used = unit_json_close_object(payload, sizeof(payload), used);
  payload[used] = '\0';

  Serial.print("[LDR] raw="); Serial.print(raw);
  Serial.print(" mV="); Serial.print(mv, 0);
  Serial.print(" pct="); Serial.print(pct, 1);
  Serial.print("% | "); Serial.println(payload);

  if (g_mqtt.connected()) {
    g_mqtt.publish_telemetry(payload);
  }
}

void mod_ldr_set_active(bool active) { g_active = active; }
