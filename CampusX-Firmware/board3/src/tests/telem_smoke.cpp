#include <Arduino.h>
#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"

// ---------------------------------------------------------------------------
// telem_smoke — SMOKE TEST
// Publishes ALL telemetry metrics every 50 seconds with simulated values.
// No sensors, no vision. Pure pipe-verification: ESP32 -> MQTT -> Backend -> Dashboard.
// ---------------------------------------------------------------------------
static unsigned long g_last_publish = 0;
static bool g_mqtt_ready = false;
static uint32_t g_fake_counter = 0;

// Simulated values that drift slightly so the dashboard shows changes
static float g_fake_temp = 22.0f;
static float g_fake_hum = 45.0f;
static float g_fake_light = 60.0f;
static bool  g_fake_motion = false;
static float g_fake_noise_avg = 40.0f;
static float g_fake_noise_peak = 50.0f;
static bool  g_fake_fan = false;

void setup() {
  unit_common_init();
  prov_begin();
  Serial.println("[TEST] telem_smoke — publishing all metrics every 50s");

  g_mqtt.set_command_callback([](const char* command_id, const char* type, const char* payload) {
    Serial.print("[CMD] id="); Serial.print(command_id);
    Serial.print(" type="); Serial.print(type);
    Serial.print(" payload="); Serial.println(payload);
    if (strcmp(type, "set_state") != 0) {
      g_mqtt.publish_command_response(command_id, false, "failed", "{\"error\":\"unsupported_command_type\"}");
      return;
    }
    if (strcmp(payload, "on") == 0 || strcmp(payload, "true") == 0 || strcmp(payload, "1") == 0) {
      g_fake_fan = true;
    } else if (strcmp(payload, "off") == 0 || strcmp(payload, "false") == 0 || strcmp(payload, "0") == 0) {
      g_fake_fan = false;
    } else {
      g_mqtt.publish_command_response(command_id, false, "failed", "{\"error\":\"invalid_state\"}");
      return;
    }
    char result[64];
    snprintf(result, sizeof(result), "{\"state\":\"%s\"}",
             g_fake_fan ? "on" : "off");
    g_mqtt.publish_command_response(command_id, true, "completed", result);
  });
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

  // Publish all metrics every 50 seconds
  unsigned long now = millis();
  if (now - g_last_publish >= 50000 || g_last_publish == 0) {
    g_last_publish = now;
    g_fake_counter++;

    // Drift the simulated values slightly
    g_fake_temp = 22.0f + (sin(g_fake_counter * 0.1f) * 2.0f);
    g_fake_hum = 45.0f + (cos(g_fake_counter * 0.1f) * 5.0f);
    g_fake_light = 60.0f + (sin(g_fake_counter * 0.05f) * 20.0f);
    if (g_fake_light < 0) g_fake_light = 0;
    if (g_fake_light > 100) g_fake_light = 100;
    g_fake_motion = (g_fake_counter % 10 == 0); // motion every 10th publish
    g_fake_noise_avg = 40.0f + (sin(g_fake_counter * 0.2f) * 10.0f);
    g_fake_noise_peak = g_fake_noise_avg + 10.0f;
    g_fake_fan = (g_fake_counter % 6 == 0); // fan toggle every 6th publish

    char payload[1024];
    size_t used = 0;
    used = unit_json_open_object(payload, sizeof(payload), used);
    used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
    used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

    char msg_id[64];
    unit_build_message_id(msg_id, sizeof(msg_id));
    used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

    used = unit_json_append_array_key(payload, sizeof(payload), used, "readings");
    used = unit_json_open_array(payload, sizeof(payload), used);
    used = unit_json_append_reading(payload, sizeof(payload), used, "temperature", g_fake_temp, "C");
    used = unit_json_append_reading(payload, sizeof(payload), used, "humidity", g_fake_hum, "%");
    used = unit_json_append_reading(payload, sizeof(payload), used, "light_intensity", g_fake_light, "%");
    used = unit_json_append_reading_bool(payload, sizeof(payload), used, "motion", g_fake_motion);
    used = unit_json_append_reading(payload, sizeof(payload), used, "noise_db_avg", g_fake_noise_avg, "dB");
    used = unit_json_append_reading(payload, sizeof(payload), used, "noise_db_peak", g_fake_noise_peak, "dB");
    used = unit_json_append_reading_bool(payload, sizeof(payload), used, "fan_state", g_fake_fan);
    used = unit_json_close_array(payload, sizeof(payload), used);
    used = unit_json_close_object(payload, sizeof(payload), used);

    if (used >= sizeof(payload) - 1) {
      Serial.println("[SMOKE] Payload truncated, skipping publish");
      return;
    }

    Serial.print("[SMOKE] publish #"); Serial.print(g_fake_counter);
    Serial.print(" | "); Serial.println(payload);

    if (g_mqtt.connected()) {
      g_mqtt.publish_telemetry(payload);
    } else {
      Serial.println("[SMOKE] MQTT not connected, skipping publish");
    }
  }
}
