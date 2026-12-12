#include <Arduino.h>
#include <DHT.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "mod_dht22.h"

// ---------------------------------------------------------------------------
// DHT22 module — GPIO15, temp + humidity, 5s cadence
// ---------------------------------------------------------------------------
static DHT dht(PIN_DHT, DHT22);
static unsigned long g_last_publish = 0;
static bool g_active = false;

void mod_dht22_init() {
  dht.begin();
  pinMode(PIN_DHT, INPUT);
  g_last_publish = 0;
  g_active = false;
  Serial.println("[MOD] dht22 initialized — GPIO15");
}

void mod_dht22_run() {
  if (!g_active) return;

  unsigned long now = millis();
  if (now - g_last_publish < TELEMETRY_INTERVAL_MS && g_last_publish != 0) return;
  g_last_publish = now;

  float t = dht.readTemperature();
  float h = dht.readHumidity();

  if (isnan(t) || isnan(h)) {
    Serial.println("[DHT] Failed to read from DHT22 sensor");
    return;
  }

  char payload[256];
  size_t used = 0;
  used = unit_json_open_object(payload, sizeof(payload), used);
  used = unit_json_append_field(payload, sizeof(payload), used, "device_id", g_device_code);
  used = unit_json_append_field(payload, sizeof(payload), used, "node_code", g_node_code);

  char msg_id[64];
  unit_build_message_id(msg_id, sizeof(msg_id));
  used = unit_json_append_field(payload, sizeof(payload), used, "message_id", msg_id);

  used = unit_json_open_array(payload, sizeof(payload), used);
  used = unit_json_append_reading(payload, sizeof(payload), used, "temperature", t, "C");
  used = unit_json_append_reading(payload, sizeof(payload), used, "humidity", h, "%");
  used = unit_json_close_array(payload, sizeof(payload), used);
  used = unit_json_close_object(payload, sizeof(payload), used);
  payload[used] = '\0';

  Serial.print("[DHT] T:"); Serial.print(t, 1);
  Serial.print("C H:"); Serial.print(h, 1);
  Serial.print("% | "); Serial.println(payload);

  if (g_mqtt.connected()) {
    g_mqtt.publish_telemetry(payload);
  }
}

void mod_dht22_set_active(bool active) { g_active = active; }
