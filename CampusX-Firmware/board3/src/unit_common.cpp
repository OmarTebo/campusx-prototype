#include "unit_common.h"

// ---------------------------------------------------------------------------
// Device / Node codes (mutable — provisioning can overwrite at runtime)
// ---------------------------------------------------------------------------
char g_device_code[32] = "esp32-lab-03";
char g_node_code[32]   = "node-lab-03";

// ---------------------------------------------------------------------------
// MQTT topics (built from device_code in prov_begin / mqtt_v2::begin)
// ---------------------------------------------------------------------------
char g_topic_telemetry[64]        = "smart-campus/telemetry";
char g_topic_commands[96]         = "";
char g_topic_command_response[96] = "";

// ---------------------------------------------------------------------------
// Timing constants
// ---------------------------------------------------------------------------
const unsigned long TELEMETRY_INTERVAL_MS   = 5000;
const unsigned long PIR_WARMUP_MS           = 60000;
const unsigned long FAN_HYSTERESIS_MS       = 15000;

// ---------------------------------------------------------------------------
// message_id builder: "<device_code>-<pad6(counter)>-<millis>"
// Reused on retry of same physical message (backend dedupe key).
// ---------------------------------------------------------------------------
static uint32_t g_msg_counter = 0;

void unit_build_message_id(char* out, size_t outLen) {
  if (!out || outLen == 0) return;
  g_msg_counter++;
  uint32_t now = millis();
  snprintf(out, outLen, "%s-%06lu-%lu", g_device_code, g_msg_counter, now);
  out[outLen - 1] = '\0';
}

// ---------------------------------------------------------------------------
// JSON helpers — static char buffers only, zero Arduino String allocations.
// Always reserves 1 byte for NUL so `used` stays strictly in [0, bufLen - 1].
// If capacity is exhausted, returns `bufLen - 1` (callers check `used >= bufLen - 1`).
// ---------------------------------------------------------------------------
static int append_char(char* buf, size_t bufLen, size_t used, char ch) {
  if (!buf || bufLen == 0) return 0;
  const size_t maxUsed = bufLen - 1;
  if (used >= maxUsed) {
    buf[maxUsed] = '\0';
    return (int)maxUsed;
  }
  buf[used++] = ch;
  buf[used] = '\0';
  return (int)used;
}

static bool append_comma_if_needed(char* buf, size_t bufLen, size_t& used) {
  if (!buf || bufLen == 0) return false;
  const size_t maxUsed = bufLen - 1;
  if (used >= maxUsed) {
    buf[maxUsed] = '\0';
    return false;
  }
  if (used > 0 && buf[used - 1] != '{' && buf[used - 1] != '[') {
    if (used + 1 >= maxUsed) {
      buf[maxUsed] = '\0';
      used = maxUsed;
      return false;
    }
    buf[used++] = ',';
    buf[used] = '\0';
  }
  return true;
}

int unit_json_open_object(char* buf, size_t bufLen, size_t used) {
  return append_char(buf, bufLen, used, '{');
}

int unit_json_close_object(char* buf, size_t bufLen, size_t used) {
  return append_char(buf, bufLen, used, '}');
}

int unit_json_open_array(char* buf, size_t bufLen, size_t used) {
  return append_char(buf, bufLen, used, '[');
}

int unit_json_close_array(char* buf, size_t bufLen, size_t used) {
  return append_char(buf, bufLen, used, ']');
}

int unit_json_append_field(char* buf, size_t bufLen, size_t used,
                           const char* key, const char* value) {
  if (!append_comma_if_needed(buf, bufLen, used)) return (int)used;
  const size_t rem = bufLen - used;
  int n = snprintf(buf + used, rem, "\"%s\":\"%s\"", key, value);
  if (n < 0 || (size_t)n >= rem) {
    buf[bufLen - 1] = '\0';
    return (int)(bufLen - 1);
  }
  return (int)(used + (size_t)n);
}

int unit_json_append_reading(char* buf, size_t bufLen, size_t used,
                             const char* metric, float value, const char* unit) {
  if (!append_comma_if_needed(buf, bufLen, used)) return (int)used;
  char valbuf[32];
  dtostrf(value, 6, 2, valbuf);
  const size_t rem = bufLen - used;
  int n = snprintf(buf + used, rem,
                   "{\"metric\":\"%s\",\"value\":%s,\"unit\":\"%s\"}",
                   metric, valbuf, unit);
  if (n < 0 || (size_t)n >= rem) {
    buf[bufLen - 1] = '\0';
    return (int)(bufLen - 1);
  }
  return (int)(used + (size_t)n);
}

int unit_json_append_reading_bool(char* buf, size_t bufLen, size_t used,
                                  const char* metric, bool value) {
  if (!append_comma_if_needed(buf, bufLen, used)) return (int)used;
  const size_t rem = bufLen - used;
  int n = snprintf(buf + used, rem,
                   "{\"metric\":\"%s\",\"value\":%s}",
                   metric, value ? "true" : "false");
  if (n < 0 || (size_t)n >= rem) {
    buf[bufLen - 1] = '\0';
    return (int)(bufLen - 1);
  }
  return (int)(used + (size_t)n);
}

int unit_json_append_array_key(char* buf, size_t bufLen, size_t used,
                               const char* key) {
  if (!append_comma_if_needed(buf, bufLen, used)) return (int)used;
  const size_t rem = bufLen - used;
  int n = snprintf(buf + used, rem, "\"%s\":", key);
  if (n < 0 || (size_t)n >= rem) {
    buf[bufLen - 1] = '\0';
    return (int)(bufLen - 1);
  }
  return (int)(used + (size_t)n);
}

// ---------------------------------------------------------------------------
// One-time common initialization
// ---------------------------------------------------------------------------
void unit_common_init() {
  Serial.begin(115200);
  while (!Serial && millis() < 2000) { /* wait for Serial */ }
  g_msg_counter = 0;
}
