#ifndef CPLDUPD_CMD_H
#define CPLDUPD_CMD_H

int do_cpldupd_update(char *dev_name, char *file_name);
int do_cpldupd_verify(char *dev_name, char *file_name);
int do_cpldupd_show_ver(char *dev_name);
int do_cpldupd_pin_operate(char *dev_name, char *pin_name, char *operation);
int do_cpldupd_set_config(char *dev_name, char *cfg_name, char* cfg_value);
int do_cpldupd_show_info(char *dev_name);
int do_cpldupd_scan(char *dev_name);
#endif
