#ifndef SERIAL_CLI_H
#define SERIAL_CLI_H

#include <Arduino.h>

#define CLI_MAX_CMD_LEN 64
#define CLI_MAX_ARGS 8

typedef void (*CliCmdFn)(int argc, char* argv[]);

struct CliCmd {
    const char* name;
    const char* help;
    CliCmdFn fn;
};

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------
void cli_begin();                    // call from setup()
void cli_run();                      // call from loop() — non-blocking
void cli_register(const CliCmd* cmds, size_t count);
void cli_print(const char* fmt, ...); // printf-style to Serial

// Single-character handler (e.g. '1'=fan ON, '0'=fan OFF) for tests that want
// instant serial control without typing full commands.
typedef void (*CliSingleCharFn)(char c);
void cli_set_single_char_handler(CliSingleCharFn fn);

#endif // SERIAL_CLI_H
