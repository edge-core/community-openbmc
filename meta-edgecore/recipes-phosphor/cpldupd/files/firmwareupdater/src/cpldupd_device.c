#include "cpldupd_device.h"
#include "cpldupdif.h"
#include <string.h>        /*For strcmp*/

extern struct CpldUpd_Device cpldupd_devices[]; /*Can't use *cpldupd_devices*/
extern int cpldupd_devices_num;

int get_cpldupd_devices_num(void){

    return cpldupd_devices_num;
}

struct CpldUpd_Device *cpldupd_device_get_by_index(int index)
{
    if(index < get_cpldupd_devices_num())
        return &cpldupd_devices[index];
    else
        return NULL;
}

struct CpldUpd_Device *cpldupd_device_get_by_name(char* device_name)
{
    int i=0;
    for(i=0;i<get_cpldupd_devices_num();i++)
    {
        if(strcmp(device_name, cpldupd_devices[i].device_name) == 0)
        {
            return &cpldupd_devices[i];
        }
    }

    return NULL;
}

char *CpldUpd_Device_get_device_name(struct CpldUpd_Device *this)
{
    return this->device_name;
}

/* CpldUpd_Device member func */
struct CPLD_Interface* CpldUpd_Device_get_cpld_intf(struct CpldUpd_Device *this)
{
    return this->cpld_intf_p;
}

struct JTAG_Interface* CpldUpd_Device_get_jtag_intf(struct CpldUpd_Device *this)
{
    return this->jtag_intf_p;
}

struct CpldUpd_Config* CpldUpd_Device_get_config_list(struct CpldUpd_Device *this)
{
	return this->config_list;
}

char *CpldUpd_Device_get_message(struct CpldUpd_Device *this)
{
    return this->message;
}

/* CpldUpd_Config member func */
int CpldUpd_Config_get_config_value_by_name(struct CpldUpd_Config *this, char *name, int *value)
{
    struct CpldUpd_Config *p_config=this;

    while(p_config != NULL)
    {
        if(strcmp(name,p_config->config_name) == 0)
        {
            *value = p_config->config_value;
            return 0;
        }
        p_config=p_config->next;
    }

    return -1;
}

int CpldUpd_Config_set_config_value_by_name(struct CpldUpd_Config *this, char *name, int value)
{
    struct CpldUpd_Config *p_config=this;

    while(p_config != NULL)
    {
        if(strcmp(name,p_config->config_name) == 0)
        {
            p_config->config_value = value;
            return 0;
        }
        p_config=p_config->next;
    }

    return -1;
}

struct CpldUpd_Config* CpldUpd_Config_get_item_by_index(struct CpldUpd_Config *this, int index)
{
	int i=0;
	struct CpldUpd_Config* p_config = this;
	while(p_config != NULL)
	{
		if(i==index)
			return p_config;

		i++;
		p_config=p_config->next;
	}

	return NULL;	
}

char* CpldUpd_Config_get_item_name(struct CpldUpd_Config *this)
{
	return this->config_name;
}

int CpldUpd_Config_get_item_value(struct CpldUpd_Config *this)
{
	return this->config_value;
}
