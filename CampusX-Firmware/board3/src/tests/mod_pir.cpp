#include <Arduino.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_pir.h"

// ---------------------------------------------------------------------------
// PIR module — GPIO27, HC-SR501 (~60s warm-up), edge + 5s heartbeat
// ---------------------------------------------------------------------------
static unsigned long g_last_publish = 0;
static unsigned long g_boot_ms = 0;
static bool g_active = false;
static int g_last_motion = -1;
static bool g_warmup_done = false;

void mod_pir_init() {
  g_boot_ms = millis();
  pinMode(PIN_PIR, INPUT);
  g_last_publish = 0;
  g_active = false;
  g_warmup_done = false;
  g_last_motion = -1;
  Serial.println("[MOD] pir initialized — GPIO27, ~60s warm-up");
}

void mod_pir_run() {
  if (!g_active) return;

  unsigned long now = millis();
  if (now - g_boot_ms < PIR_WARMUP_MS) {
    if (now - g_last_publish >= 5000) {
      g_last_publish = now;
      Serial.print("[PIR] warmup raw="); Serial.println(digitalRead(PIN_PIR));
    }
    return;
  }
  g_warmup_done = true;

  int motion = digitalRead(PIN_PIR);
  bool publish_now = false;

  if (motion != g_last_motion) {
    g_last_motion = motion;
    publish_now = true;
    Serial.print("[PIR] edge -> ");
    Serial.println(motion ? "MOTION" : "idle");
  }

  if (now - g_last_publish >= TELEMETRY_INTERVAL_MS) {
    publish_now = true;
    g_last_publish = now;
  }

  if (publish_now && g_mqtt.connected()) {
    char payload[256];
    size_t used = 0;
    used = unit_json_open_object(payload, sizeof(payload), used);
    used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
    used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

    char msg_id[64];
    unit_build_message_id(msg_id, sizeof(msg_id));
    used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

    used = unit_json_open_array(payload, sizeof(payload), used);
    used = unit_json_append_reading_bool(payload, sizeof(payload), used, "motion", motion ? true : false);
    used = unit_json_close_array(payload, sizeof(payload), used);
    used = unit_json_close_object(payload, sizeof(payload), used);
    payload[used] = '\0';

    Serial.print("[PIR] motion="); Serial.print(motion ? "true" : "false");
    Serial.print(" | "); Serial.println(payload);
    g_mqtt.publish_telemetry(payload);
  }
}

void mod_pir_set_active(bool active) { g_active = active; }
