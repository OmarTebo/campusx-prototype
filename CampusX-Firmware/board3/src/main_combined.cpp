#include <Arduino.h>

#include "unit_common.h"
#include "provision.h"
#include "mqtt_v2.h"
#include "serial_cli.h"

#include "tests/mod_dht22.h"
#include "tests/mod_ldr.h"
#include "tests/mod_pir.h"
#include "tests/mod_inmp441.h"
#include "tests/mod_fan_cmd.h"

// ---------------------------------------------------------------------------
// Combined firmware — all 5 telemetry unit tests in one flash
// Select active test via Serial CLI:  test dht22 | ldr | pir | inmp441 | fan | off
// ---------------------------------------------------------------------------
enum TestId {
    TEST_NONE,
    TEST_DHT22,
    TEST_LDR,
    TEST_PIR,
    TEST_INMP441,
    TEST_FAN
};

static TestId g_active_test = TEST_NONE;
static unsigned long g_last_menu = 0;

// ---------------------------------------------------------------------------
// MQTT command callback — shared across all tests when MQTT is up
// ---------------------------------------------------------------------------
static void on_mqtt_command(const char* command_id, const char* type, const char* payload) {
  Serial.print("[CMD] id="); Serial.print(command_id);
  Serial.print(" type="); Serial.print(type);
  Serial.print(" payload="); Serial.println(payload);

  // Fan command handling works regardless of which test is active
  if (strcmp(type, "set_state") == 0) {
    bool on = false;
    if (strcmp(payload, "on") == 0 || strcmp(payload, "true") == 0) on = true;
    else if (strcmp(payload, "1") == 0) on = true;
    mod_fan_cmd_set_state(on);
  }

  char result[64];
  snprintf(result, sizeof(result), "{\"state\":\"%s\"}",
           mod_fan_cmd_get_state() ? "on" : "off");
  g_mqtt.publish_command_response(command_id, true, "completed", result);
}

// ---------------------------------------------------------------------------
// Serial CLI commands
// ---------------------------------------------------------------------------
static void cli_cmd_test(int argc, char* argv[]) {
  if (argc < 2) {
    cli_print("Active test: %s\r\n",
              g_active_test == TEST_NONE ? "none" :
              g_active_test == TEST_DHT22 ? "dht22" :
              g_active_test == TEST_LDR ? "ldr" :
              g_active_test == TEST_PIR ? "pir" :
              g_active_test == TEST_INMP441 ? "inmp441" :
              g_active_test == TEST_FAN ? "fan" : "?");
    cli_print("Usage: test dht22 | ldr | pir | inmp441 | fan | off\r\n");
    return;
  }

  TestId next = TEST_NONE;
  if (strcmp(argv[1], "dht22") == 0) next = TEST_DHT22;
  else if (strcmp(argv[1], "ldr") == 0) next = TEST_LDR;
  else if (strcmp(argv[1], "pir") == 0) next = TEST_PIR;
  else if (strcmp(argv[1], "inmp441") == 0) next = TEST_INMP441;
  else if (strcmp(argv[1], "fan") == 0) next = TEST_FAN;
  else if (strcmp(argv[1], "off") == 0) next = TEST_NONE;
  else {
    cli_print("Unknown test: %s\r\n", argv[1]);
    return;
  }

  // Deactivate current
  switch (g_active_test) {
    case TEST_DHT22:   mod_dht22_set_active(false); break;
    case TEST_LDR:     mod_ldr_set_active(false); break;
    case TEST_PIR:     mod_pir_set_active(false); break;
    case TEST_INMP441: mod_inmp441_set_active(false); break;
    case TEST_FAN:     mod_fan_cmd_set_active(false); break;
    default: break;
  }

  // Activate next
  g_active_test = next;
  switch (g_active_test) {
    case TEST_DHT22:   mod_dht22_set_active(true); break;
    case TEST_LDR:     mod_ldr_set_active(true); break;
    case TEST_PIR:     mod_pir_set_active(true); break;
    case TEST_INMP441: mod_inmp441_set_active(true); break;
    case TEST_FAN:     mod_fan_cmd_set_active(true); break;
    default: break;
  }

  cli_print("Test switched to: %s\r\n",
            g_active_test == TEST_NONE ? "none (idle)" :
            g_active_test == TEST_DHT22 ? "dht22" :
            g_active_test == TEST_LDR ? "ldr" :
            g_active_test == TEST_PIR ? "pir" :
            g_active_test == TEST_INMP441 ? "inmp441" :
            g_active_test == TEST_FAN ? "fan" : "?");
}

static void cli_cmd_status(int argc, char* argv[]) {
  cli_print("=== Combined Telemetry Unit Tests ===\r\n");
  cli_print("Device: %s  Node: %s\r\n", g_device_code, g_node_code);
  cli_print("Wi-Fi: %s  MQTT: %s\r\n",
            prov_wifi_connected() ? "connected" : "disconnected",
            g_mqtt.connected() ? "connected" : "disconnected");
  cli_print("Active test: %s\r\n",
            g_active_test == TEST_NONE ? "none" :
            g_active_test == TEST_DHT22 ? "dht22" :
            g_active_test == TEST_LDR ? "ldr" :
            g_active_test == TEST_PIR ? "pir" :
            g_active_test == TEST_INMP441 ? "inmp441" :
            g_active_test == TEST_FAN ? "fan" : "?");
  cli_print("Fan state: %s\r\n", mod_fan_cmd_get_state() ? "ON" : "OFF");
}

static const CliCmd g_cli_cmds[] = {
    {"test", "Select active test: dht22 | ldr | pir | inmp441 | fan | off", cli_cmd_test},
    {"status", "Show combined firmware status", cli_cmd_status},
};

// ---------------------------------------------------------------------------
// Single-char passthrough for fan control: '1' = ON, '0' = OFF
// ---------------------------------------------------------------------------
static void single_char_handler(char c) {
  if (c == '1') { mod_fan_cmd_set_state(true); }
  else if (c == '0') { mod_fan_cmd_set_state(false); }
}

void setup() {
  unit_common_init();
  cli_begin();
  cli_register(g_cli_cmds, sizeof(g_cli_cmds) / sizeof(g_cli_cmds[0]));
  cli_set_single_char_handler(single_char_handler);
  prov_begin();

  // Initialize all test modules (hardware only, none active yet)
  mod_dht22_init();
  mod_ldr_init();
  mod_pir_init();
  mod_inmp441_init();
  mod_fan_cmd_init();

  // Register shared MQTT command callback
  g_mqtt.set_command_callback(on_mqtt_command);

  Serial.println();
  Serial.println("=== CampusX Board 3 — Combined Telemetry Unit Tests ===");
  Serial.println("Serial CLI: 'test dht22|ldr|pir|inmp441|fan|off' to select");
  Serial.println("            'status' for firmware status");
  Serial.println("            Fan: send '1' = ON, '0' = OFF (any time)");
  Serial.println("========================================================");
}

void loop() {
  prov_run();

  if (prov_wifi_connected()) {
    static bool mqtt_started = false;
    if (!mqtt_started) {
      g_mqtt.begin(prov_get_mqtt_host(), prov_get_mqtt_port(), prov_get_device_code());
      mqtt_started = true;
    }
    g_mqtt.run();
    if (g_mqtt.connected() && g_prov_state == PROV_STA_CONNECTED) {
      g_prov_state = PROV_RUN;
      g_mqtt.subscribe_commands();
    }
  }

  cli_run();

  // Run only the active test module
  switch (g_active_test) {
    case TEST_DHT22:   mod_dht22_run(); break;
    case TEST_LDR:     mod_ldr_run(); break;
    case TEST_PIR:     mod_pir_run(); break;
    case TEST_INMP441: mod_inmp441_run(); break;
    case TEST_FAN:     mod_fan_cmd_run(); break;
    case TEST_NONE:
    default: break;
  }
}
