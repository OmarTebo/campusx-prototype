#ifndef UNIT_COMMON_H
#define UNIT_COMMON_H

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Pin definitions (verified against KiCad netlist campusx_proto_kicad_sheet_01)
// ---------------------------------------------------------------------------
#ifndef PIN_DHT
#define PIN_DHT 15          // J1 DHT22 module data
#endif
#ifndef PIN_LDR
#define PIN_LDR 39          // R1+R8 divider, SENSOR_VN (ADC1_CH3)
#endif
#ifndef PIN_PIR
#define PIN_PIR 27          // J6 HC-SR501 output
#endif
#ifndef PIN_I2S_SD
#define PIN_I2S_SD 14       // M1 INMP441 SD
#endif
#ifndef PIN_I2S_SCK
#define PIN_I2S_SCK 26      // M1 INMP441 SCK
#endif
#ifndef PIN_I2S_WS
#define PIN_I2S_WS 25       // M1 INMP441 WS
#endif
#ifndef PIN_FAN_RELAY
#define PIN_FAN_RELAY 13    // Q1 BC337 base -> K1 RELAY_3V coil, active HIGH
#endif

// ---------------------------------------------------------------------------
// Device / Node codes (defaults; overridable via NVS provisioning)
// ---------------------------------------------------------------------------
extern char g_device_code[32];
extern char g_node_code[32];

// ---------------------------------------------------------------------------
// MQTT v2 contract topics (built from g_device_code)
// ---------------------------------------------------------------------------
extern char g_topic_telemetry[64];        // smart-campus/telemetry
extern char g_topic_commands[96];         // smart-campus/devices/<code>/commands
extern char g_topic_command_response[96]; // smart-campus/devices/<code>/command-response

// ---------------------------------------------------------------------------
// Timing constants
// ---------------------------------------------------------------------------
extern const unsigned long TELEMETRY_INTERVAL_MS;   // 5000
extern const unsigned long PIR_WARMUP_MS;           // 60000
extern const unsigned long FAN_HYSTERESIS_MS;       // 15000

// ---------------------------------------------------------------------------
// message_id builder: "<device_code>-<pad6(counter)>-<millis>"
// Reused on retry of same physical message (backend dedupe key).
// ---------------------------------------------------------------------------
void unit_build_message_id(char* out, size_t outLen);

// ---------------------------------------------------------------------------
// JSON helpers — static char buffers only, zero Arduino String allocations
// ---------------------------------------------------------------------------
int unit_json_open_object(char* buf, size_t bufLen, size_t used);
int unit_json_close_object(char* buf, size_t bufLen, size_t used);
int unit_json_open_array(char* buf, size_t bufLen, size_t used);
int unit_json_close_array(char* buf, size_t bufLen, size_t used);
int unit_json_append_field(char* buf, size_t bufLen, size_t used,
                           const char* key, const char* value);
int unit_json_append_reading(char* buf, size_t bufLen, size_t used,
                             const char* metric, float value, const char* unit);
int unit_json_append_reading_bool(char* buf, size_t bufLen, size_t used,
                                  const char* metric, bool value);

// Append a key followed by an array open:  ,"key":[  or  "key":[  at start
int unit_json_append_array_key(char* buf, size_t bufLen, size_t used,
                               const char* key);

// ---------------------------------------------------------------------------
// One-time common initialization (pin modes, defaults)
// ---------------------------------------------------------------------------
void unit_common_init();

#endif // UNIT_COMMON_H
