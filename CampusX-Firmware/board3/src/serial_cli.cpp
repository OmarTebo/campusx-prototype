#include "serial_cli.h"

static char g_cli_buf[CLI_MAX_CMD_LEN + 1] = "";
static uint8_t g_cli_len = 0;
static const CliCmd* g_cli_cmds = nullptr;
static size_t g_cli_count = 0;
static CliSingleCharFn g_cli_single_char_fn = nullptr;

static void cli_exec(char* cmd) {
  // Tokenize
  char* argv[CLI_MAX_ARGS];
  int argc = 0;
  char* p = cmd;
  while (*p == ' ' || *p == '\t') ++p;
  while (*p && argc < CLI_MAX_ARGS) {
    argv[argc++] = p;
    while (*p && *p != ' ' && *p != '\t') ++p;
    if (*p) { *p = '\0'; ++p; }
    while (*p == ' ' || *p == '\t') ++p;
  }

  // Find command
  for (size_t i = 0; i < g_cli_count; i++) {
    if (strcmp(g_cli_cmds[i].name, argv[0]) == 0) {
      g_cli_cmds[i].fn(argc, argv);
      return;
    }
  }
  cli_print("Unknown command: %s. Type 'help'\r\n", argv[0]);
}

void cli_begin() {
  Serial.println();
  Serial.println("=== CampusX Serial CLI ===");
  Serial.println("Type 'help' for commands.");
}

void cli_run() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r' || c == '\n') {
      if (g_cli_len > 0) {
        g_cli_buf[g_cli_len] = '\0';
        // Single-character passthrough (e.g. '1' or '0' for fan control)
        if (g_cli_len == 1 && g_cli_single_char_fn) {
          g_cli_single_char_fn(g_cli_buf[0]);
        } else {
          cli_exec(g_cli_buf);
        }
        g_cli_len = 0;
      }
      Serial.print("> ");
    } else if (c == '\b' || c == 0x7F) {
      if (g_cli_len > 0) {
        g_cli_len--;
        Serial.print("\b \b");
      }
    } else if (g_cli_len < CLI_MAX_CMD_LEN) {
      g_cli_buf[g_cli_len++] = c;
      Serial.write(c);
    }
  }
}

void cli_register(const CliCmd* cmds, size_t count) {
  g_cli_cmds = cmds;
  g_cli_count = count;
}

void cli_set_single_char_handler(CliSingleCharFn fn) {
  g_cli_single_char_fn = fn;
}

void cli_print(const char* fmt, ...) {
  char buf[128];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  Serial.print(buf);
}
