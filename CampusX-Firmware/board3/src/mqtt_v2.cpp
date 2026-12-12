#include "mqtt_v2.h"
#include "unit_common.h"

MqttV2* MqttV2::s_instance = nullptr;

MqttV2::MqttV2() : _mqtt(_wifi), _command_cb(nullptr), _bufferSize(128) {
  _device_code[0] = '\0';
  _topic_commands[0] = '\0';
  _topic_command_response[0] = '\0';
  _topic_telemetry[0] = '\0';
}

void MqttV2::_mqtt_callback(char* topic, byte* payload, unsigned int length) {
  if (s_instance) s_instance->_on_message(topic, payload, length);
}

void MqttV2::_on_message(char* topic, byte* payload, unsigned int length) {
  // Null-terminate payload
  char pbuf[256];
  size_t cpylen = length < sizeof(pbuf) - 1 ? length : sizeof(pbuf) - 1;
  memcpy(pbuf, payload, cpylen);
  pbuf[cpylen] = '\0';

  // Verify topic matches commands topic
  if (strcmp(topic, _topic_commands) != 0) return;

  // Minimal JSON parse: extract command_id, type, payload.state
  char command_id[32] = "";
  char type[32] = "";
  char state[16] = "";

  // Extract command_id
  const char* p = strstr(pbuf, "\"command_id\"");
  if (p) {
    p = strchr(p, ':');
    if (p) {
      ++p;
      while (*p == ' ' || *p == '\t' || *p == '"') ++p;
      size_t i = 0;
      while (*p && *p != '"' && *p != ',' && *p != '}' && i < sizeof(command_id) - 1) {
        command_id[i++] = *p++;
      }
      command_id[i] = '\0';
    }
  }

  // Extract type
  p = strstr(pbuf, "\"type\"");
  if (p) {
    p = strchr(p, ':');
    if (p) {
      ++p;
      while (*p == ' ' || *p == '\t' || *p == '"') ++p;
      size_t i = 0;
      while (*p && *p != '"' && *p != ',' && *p != '}' && i < sizeof(type) - 1) {
        type[i++] = *p++;
      }
      type[i] = '\0';
    }
  }

  // Extract payload.state
  p = strstr(pbuf, "\"state\"");
  if (p) {
    p = strchr(p, ':');
    if (p) {
      ++p;
      while (*p == ' ' || *p == '\t' || *p == '"') ++p;
      size_t i = 0;
      while (*p && *p != '"' && *p != ',' && *p != '}' && i < sizeof(state) - 1) {
        state[i++] = *p++;
      }
      state[i] = '\0';
    }
  }

  if (_command_cb && command_id[0] != '\0') {
    _command_cb(command_id, type, state);
  }
}

bool MqttV2::_build_topics() {
  if (_device_code[0] == '\0') return false;
  snprintf(_topic_telemetry, sizeof(_topic_telemetry), "smart-campus/telemetry");
  snprintf(_topic_commands, sizeof(_topic_commands), "smart-campus/devices/%s/commands", _device_code);
  snprintf(_topic_command_response, sizeof(_topic_command_response),
           "smart-campus/devices/%s/command-response", _device_code);
  return true;
}

void MqttV2::begin(const char* host, uint16_t port, const char* device_code) {
  strncpy(_device_code, device_code, sizeof(_device_code) - 1);
  _device_code[sizeof(_device_code) - 1] = '\0';
  _build_topics();
  _mqtt.setBufferSize(1024);
  _mqtt.setServer(host, port);
  _mqtt.setCallback(MqttV2::_mqtt_callback);
  s_instance = this;
  Serial.print("[MQTT] Broker: "); Serial.print(host); Serial.print(":"); Serial.println(port);
  Serial.print("[MQTT] Commands topic: "); Serial.println(_topic_commands);
  Serial.print("[MQTT] Response topic: "); Serial.println(_topic_command_response);
}

void MqttV2::run() {
  if (!_mqtt.connected()) {
    uint32_t start = millis();
    while (!_mqtt.connected()) {
      char clientId[32];
      snprintf(clientId, sizeof(clientId), "cx-%s-%06X", _device_code, (uint32_t)ESP.getEfuseMac());
      if (_mqtt.connect(clientId)) {
        Serial.println("[MQTT] Connected");
        subscribe_commands();
        break;
      }
      if (millis() - start > 5000) break;
      delay(500);
    }
  }
  _mqtt.loop();
}

bool MqttV2::connected() { return _mqtt.connected(); }

void MqttV2::subscribe_commands() {
  if (_mqtt.subscribe(_topic_commands, 1)) {
    Serial.print("[MQTT] Subscribed: "); Serial.println(_topic_commands);
  } else {
    Serial.println("[MQTT] Subscribe failed");
  }
}

bool MqttV2::publish_telemetry(const char* json) {
  if (!_mqtt.connected()) return false;
  bool ok = _mqtt.publish(_topic_telemetry, json, false); // retain=false
  if (ok) {
    Serial.print("[MQTT] Telemetry published: "); Serial.println(json);
  } else {
    Serial.println("[MQTT] Telemetry publish failed");
  }
  return ok;
}

bool MqttV2::publish_command_response(const char* command_id, bool success,
                                      const char* status, const char* result_json) {
  if (!_mqtt.connected()) return false;

  char payload[256];
  int n = snprintf(payload, sizeof(payload),
    "{\"command_id\":\"%s\",\"success\":%s,\"status\":\"%s\",\"result\":%s}",
    command_id, success ? "true" : "false", status, result_json);
  if (n < 0 || (size_t)n >= sizeof(payload)) return false;

  bool ok = _mqtt.publish(_topic_command_response, payload, false);
  if (ok) {
    Serial.print("[MQTT] Command-response: "); Serial.println(payload);
  } else {
    Serial.println("[MQTT] Command-response publish failed");
  }
  return ok;
}

void MqttV2::set_command_callback(MqttCommandCallback cb) {
  _command_cb = cb;
}

void MqttV2::setBufferSize(uint16_t size) {
  _bufferSize = size;
}

MqttV2 g_mqtt;
