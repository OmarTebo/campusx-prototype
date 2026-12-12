#ifndef MOD_FAN_CMD_H
#define MOD_FAN_CMD_H

void mod_fan_cmd_init();
void mod_fan_cmd_run();
void mod_fan_cmd_set_active(bool active);
bool mod_fan_cmd_get_state();
void mod_fan_cmd_set_state(bool on);

#endif // MOD_FAN_CMD_H
