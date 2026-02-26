#ifndef CPLDUPD_DEV_H
#define CPLDUPD_DEV_H

#include "cpldupdif.h"

#define CONFIG_NAME_LEN 32+1
struct CpldUpd_Config {

    char config_name[CONFIG_NAME_LEN];
    int config_value;
    struct CpldUpd_Config *next;
};

struct CpldUpd_Device
{
    char *device_name;
    struct CPLD_Interface* cpld_intf_p;
    struct JTAG_Interface* jtag_intf_p;
    struct CpldUpd_Config* config_list;
    char *message;
};

/* General function for cpldupd_devices array*/
struct CpldUpd_Device *cpldupd_device_get_by_name(char* device_name);
int get_cpldupd_devices_num(void);
struct CpldUpd_Device *cpldupd_device_get_by_index(int index);

/* CpldUpd_Device member func */
char *CpldUpd_Device_get_device_name(struct CpldUpd_Device *this);
  int CpldUpd_Device_set_device_name(struct CpldUpd_Device *this, char *name);

struct CPLD_Interface* CpldUpd_Device_get_cpld_intf(struct CpldUpd_Device *this);
                   int CpldUpd_Device_set_cpld_intf(struct CpldUpd_Device *this, struct CPLD_Interface* cpld_intf_p);

struct JTAG_Interface* CpldUpd_Device_get_jtag_intf(struct CpldUpd_Device *this);
                   int CpldUpd_Device_set_jtag_intf(struct CpldUpd_Device *this, struct JTAG_Interface* jtag_intf_p);

struct CpldUpd_Config* CpldUpd_Device_get_config_list(struct CpldUpd_Device *this);
                   int CpldUpd_Device_set_config_list(struct CpldUpd_Device *this, struct CpldUpd_Config* config);

char* CpldUpd_Device_get_message(struct CpldUpd_Device *this);
  int CpldUpd_Device_set_message(struct CpldUpd_Device *this, char* message);

/* CpldUpd_Config member func */
int CpldUpd_Config_get_config_value_by_name(struct CpldUpd_Config *this, char *name, int *value);
int CpldUpd_Config_set_config_value_by_name(struct CpldUpd_Config *this, char *name, int value);
struct CpldUpd_Config* CpldUpd_Config_get_item_by_index(struct CpldUpd_Config *this, int index);
char* CpldUpd_Config_get_item_name(struct CpldUpd_Config *this);
int CpldUpd_Config_get_item_value(struct CpldUpd_Config *this);
#endif
