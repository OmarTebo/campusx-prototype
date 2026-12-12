#ifndef MQTT_V2_H
#define MQTT_V2_H

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

// ---------------------------------------------------------------------------
// Command callback: fired when a v2 MQTT command arrives
// command_id is echoed verbatim (numeric string) in the response.
// ---------------------------------------------------------------------------
typedef void (*MqttCommandCallback)(const char* command_id,
                                    const char* type,
                                    const char* payload);

class MqttV2 {
 public:
  MqttV2();
  void begin(const char* host, uint16_t port, const char* device_code);
  void setBufferSize(uint16_t size);
  void run();                              // call from loop() — non-blocking
  bool connected();
  void subscribe_commands();               // (re)subscribe on (re)connect
  bool publish_telemetry(const char* json); // QoS 1, retain=false
  bool publish_command_response(const char* command_id, bool success,
                                const char* status, const char* result_json);
  void set_command_callback(MqttCommandCallback cb);

 private:
  WiFiClient _wifi;
  PubSubClient _mqtt;
  uint16_t _bufferSize;
  char _device_code[32];
  char _topic_commands[96];
  char _topic_command_response[96];
  char _topic_telemetry[64];
  MqttCommandCallback _command_cb;
  static MqttV2* s_instance;
  static void _mqtt_callback(char* topic, byte* payload, unsigned int length);
  void _on_message(char* topic, byte* payload, unsigned int length);
  bool _build_topics();
};

extern MqttV2 g_mqtt;

#endif // MQTT_V2_H
