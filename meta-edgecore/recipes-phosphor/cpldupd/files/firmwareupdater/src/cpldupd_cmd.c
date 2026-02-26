#include "cpldupdif.h"
#include "systemif.h"
#include "cpldupd_device.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * Available command, Called by linux/uboot cli
 *1) cpldupd -u <dev_name> <filename> [-c cfg_name value [cfg_name value [...]]]
     do_cpldupd_update(char *dev_name, char *file_name)

 *2) cpldupd -p <dev_name> <pin_name> <1|0|-> [-c cfg_name value [cfg_name value [...]]]
     do_cpldupd_pin_operate(char *dev_name, char *pin_name, char *operation)

 *3) cpldupd -i <dev_name>
     do_cpldupd_show_info(char *dev_name)
 **/

/*
 * 1) get cpldupd device by name
 * 2) alloc file data array and get file size
 * 3) run update function from current device
 * 4) release file data array
 */
int do_cpldupd_update(char *dev_name, char *file_name){

    char *file_data=NULL;
    char *message=NULL;
    int file_size=0;
    int ret;
/*1)*/
    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    if(CpldUpd_Device_get_cpld_intf(cpldupd_dev)->update == NULL)
    {
        cpldupd_printx("%s->update is not implemented\n",dev_name);
        return -2;
    }

    message = CpldUpd_Device_get_message(cpldupd_dev);
    if(message)
        cpldupd_printx("%s\n",message);
/*2)*/
    file_size = alloc_filedata(file_name, &file_data);

    if(file_size == 0 || file_data == NULL)
    {
        cpldupd_printx("Open file %s failed\n",file_name);
        return -3;
    }

/*3)*/
    ret = CpldUpd_Device_get_cpld_intf(cpldupd_dev)->update(file_data,
                                               file_size,
                                               cpldupd_dev);
/*4)*/
    free_filedata(file_data);

    return ret;
}

int do_cpldupd_verify(char *dev_name, char *file_name){

    char *file_data=NULL;
    int file_size=0;
    int ret;
/*1)*/
    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    if(CpldUpd_Device_get_cpld_intf(cpldupd_dev)->verify == NULL)
    {
        cpldupd_printx("%s->verify is not implemented\n",dev_name);
        return -2;
    }
/*2)*/
    file_size = alloc_filedata(file_name, &file_data);

    if(file_size == 0 || file_data == NULL)
    {
        cpldupd_printx("Open file %s failed\n",file_name);
        return -3;
    }

/*3)*/
    ret = CpldUpd_Device_get_cpld_intf(cpldupd_dev)->verify(file_data,
                                               file_size,
                                               cpldupd_dev);
/*4)*/
    free_filedata(file_data);

    return ret;
}

/*
 * set JTAG pin output according to the operation
 */
int do_cpldupd_pin_operate(char *dev_name, char *pin_name, char *operation)
{
    /*Pin operation bits*/
    enum {
        TDO_BIT=6,
        OPEN_CLOSE_BIT=5,
        TRST_BIT=4,
        ENA_BIT=3,
        TDI_BIT=2,
        TMS_BIT=1,
        TCK_BIT=0,
    };

    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    char pin_op[8]="000101x"; /*Default setting*/
    int index=0;
    if(pin_name != NULL)
        while(pin_name[index] != '\0')
        {
            if(pin_name[index] == '0'
            || pin_name[index] == '1'
            || pin_name[index] == 'x') /*x = Don't care*/
                pin_op[index]=pin_name[index];
            else
                    cpldupd_printx("Invalud operation %c\n",pin_name[index]);
        
            index++;
        }
    else
    {
        cpldupd_printx("No operation\n");
        return -2;
    }

    struct JTAG_Interface *jtag_intf = CpldUpd_Device_get_jtag_intf(cpldupd_dev);
    /*Run default setting first*/
    cpldupd_printx("Defaule TCK TMS TDI ENA TRST (open)\n");
    cpldupd_printx("        0   0   0   1   0\n");
    if( jtag_intf->JtagIf_open )
        jtag_intf->JtagIf_open();

    if( jtag_intf->JtagIf_write_ENA )
        jtag_intf->JtagIf_write_ENA(1);

    if( jtag_intf->JtagIf_write_TRST )
        jtag_intf->JtagIf_write_TRST(0);

    if( jtag_intf->JtagIf_write_TDI )
        jtag_intf->JtagIf_write_TDI(0);

    if( jtag_intf->JtagIf_write_TMS )
        jtag_intf->JtagIf_write_TMS(0);

    if( jtag_intf->JtagIf_write_TCK )
        jtag_intf->JtagIf_write_TCK(0);

    cpldupd_printx("    New TCK TMS TDI ENA TRST (%s)\n", (pin_op[OPEN_CLOSE_BIT] == '0') ? "close" : "open");
    cpldupd_printx("        %c    %c   %c   %c   %c\n"
                  ,pin_op[TCK_BIT],pin_op[TMS_BIT],pin_op[TDI_BIT],pin_op[ENA_BIT],pin_op[TRST_BIT]);

    /*write OPEN_CLOSE first*/
    if(pin_op[OPEN_CLOSE_BIT] != 'x')
    {
        if(pin_op[OPEN_CLOSE_BIT] == '1')
        {
            if( jtag_intf->JtagIf_open )
                jtag_intf->JtagIf_open();
            else
                cpldupd_printx("JtagIf_open() is not implemented\n");
        }
        else if(pin_op[OPEN_CLOSE_BIT] == '0')
        {
            if( jtag_intf->JtagIf_close )
                jtag_intf->JtagIf_close();
            else
                cpldupd_printx("JtagIf_close() is not implemented\n");
        }
    }
    /*Then write ENA*/
    if(pin_op[ENA_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_ENA )
        {
            if(pin_op[ENA_BIT] == '1')
                jtag_intf->JtagIf_write_ENA(1);
            else if(pin_op[ENA_BIT] == '0')
                jtag_intf->JtagIf_write_ENA(0);
        }
        else
            cpldupd_printx("JtagIf_write_ENA() is not implemented\n");
    }
    /*Write TRST*/
    if(pin_op[TRST_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_TRST )
        {
            if(pin_op[TRST_BIT] == '1')
                jtag_intf->JtagIf_write_TRST(1);
            else if(pin_op[TRST_BIT] == '0')
                jtag_intf->JtagIf_write_TRST(0);
        }
        else
            cpldupd_printx("JtagIf_write_TRST() is not implemented\n");
    }
    /*Write TDO*/
    if(pin_op[TDO_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_TDO )
        {
            if(pin_op[TDO_BIT] == '1')
                jtag_intf->JtagIf_write_TDO(1);
            else if(pin_op[TDO_BIT] == '0')
                jtag_intf->JtagIf_write_TDO(0);
        }
        else
            cpldupd_printx("JtagIf_write_TDO() is not implemented\n");
    }   
    /*Write TCK*/
    if(pin_op[TCK_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_TCK )
        {
            if(pin_op[TCK_BIT] == '1')
                jtag_intf->JtagIf_write_TCK(1);
            else if(pin_op[TCK_BIT] == '0')
                jtag_intf->JtagIf_write_TCK(0);
        }
        else
            cpldupd_printx("JtagIf_write_TCK() is not implemented\n");
    }
    /*Write TMS*/
    if(pin_op[TMS_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_TMS )
        {
            if(pin_op[TMS_BIT] == '1')
                jtag_intf->JtagIf_write_TMS(1);
            else if(pin_op[TMS_BIT] == '0')
                jtag_intf->JtagIf_write_TMS(0);
        }
        else
            cpldupd_printx("JtagIf_write_TMS() is not implemented\n");
    }
    /*Write TDI*/
    if(pin_op[TDI_BIT] != 'x')
    {
        if( jtag_intf->JtagIf_write_TDI )
        {
            if(pin_op[TDI_BIT] == '1')
                jtag_intf->JtagIf_write_TDI(1);
            else if(pin_op[TDI_BIT] == '0')
                jtag_intf->JtagIf_write_TDI(0);
        }
        else
            cpldupd_printx("JtagIf_write_TDI() is not implemented\n");
    }

    return 0;
}

/*
 * 1) get cpldupd device by name
 * 2) get config object by name
 * 3) convert config value from string to number
 * 4) set config value by name
 */
int do_cpldupd_set_config(char *dev_name, char *cfg_name, char* cfg_value)
{
    int value;
    struct CpldUpd_Config* cfg_list;
    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    cfg_list = CpldUpd_Device_get_config_list(cpldupd_dev);
    if(cfg_list == NULL)
    {
        cpldupd_printx("Found NULL config_list in device %s\n",dev_name);
        return -2;
    }

    value = strtoul(cfg_value, NULL, 0);
    if (CpldUpd_Config_set_config_value_by_name(cfg_list, cfg_name, value) != 0)
    {
        cpldupd_printx("Can't find config name %s in device %s\n",cfg_name, dev_name);
        return -3;
    }
    
    return 0;
}

int do_cpldupd_show_info(char *dev_name)
{
    int i=0,j=0;
    if(dev_name == NULL)    /*Show all devices*/
    {
        i=0;
        struct CpldUpd_Device *cpldupd_dev=cpldupd_device_get_by_index(i);
        while(cpldupd_dev != NULL)
        {
            cpldupd_printx("=== %s ", CpldUpd_Device_get_device_name(cpldupd_dev));
            struct CPLD_Interface *p_intf = CpldUpd_Device_get_cpld_intf(cpldupd_dev);
            if(p_intf != NULL)
                cpldupd_printx("(%s) ===\n",p_intf->name);
            else
                cpldupd_printx("(Unknown Type) ===\n");

            char *message = CpldUpd_Device_get_message(cpldupd_dev);
            if(message)
                cpldupd_printx("%s",message);

            j=0;
            struct CpldUpd_Config *p_config = CpldUpd_Device_get_config_list(cpldupd_dev);
            struct CpldUpd_Config *p_config_item = CpldUpd_Config_get_item_by_index(p_config, j);
            cpldupd_printx("Available Configuration:\n");
            while(p_config_item != NULL)
            {
                cpldupd_printx("\t%s=%d\n",
                CpldUpd_Config_get_item_name(p_config_item),
                CpldUpd_Config_get_item_value(p_config_item));

                j++;
                p_config_item = CpldUpd_Config_get_item_by_index(p_config, j);
            }

            cpldupd_printx("\n");
            i++;
            cpldupd_dev = cpldupd_device_get_by_index(i);
        }
    }
    else
    {
        struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
        if(cpldupd_dev == NULL)
        {
            cpldupd_printx("Can't find device name %s\n",dev_name);
            return -1;
        }
        cpldupd_printx("=== %s ", CpldUpd_Device_get_device_name(cpldupd_dev));

        struct CPLD_Interface *p_intf = CpldUpd_Device_get_cpld_intf(cpldupd_dev);
        if(p_intf != NULL)
            cpldupd_printx("(%s) ===\n",p_intf->name);
        else
            cpldupd_printx("(Unknown Type) ===\n");

        char *message = CpldUpd_Device_get_message(cpldupd_dev);
        if(message)
            cpldupd_printx("%s",message);

        struct CpldUpd_Config *p_config = CpldUpd_Device_get_config_list(cpldupd_dev);
        j=0;
        struct CpldUpd_Config *p_config_item = CpldUpd_Config_get_item_by_index(p_config, j);
        cpldupd_printx("Available Configuration:\n");
        while(p_config_item != NULL)
        {
            cpldupd_printx("\t%s=%d\n",
            CpldUpd_Config_get_item_name(p_config_item),
            CpldUpd_Config_get_item_value(p_config_item));

            j++;
            p_config_item = CpldUpd_Config_get_item_by_index(p_config, j);
        }

    }
    return 0;
}

int do_cpldupd_show_ver(char *dev_name)
{
    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    if(CpldUpd_Device_get_cpld_intf(cpldupd_dev)->show_ver== NULL)
    {
        cpldupd_printx("%s->show_ver is not impelented\n",dev_name);
        return -2;
    }

    CpldUpd_Device_get_cpld_intf(cpldupd_dev)->show_ver(cpldupd_dev);

    return 0;
}

int do_cpldupd_scan(char *dev_name)
{
    struct CpldUpd_Device *cpldupd_dev = cpldupd_device_get_by_name(dev_name);
    if(cpldupd_dev == NULL)
    {
        cpldupd_printx("Can't find device name %s\n",dev_name);
        return -1;
    }

    if(CpldUpd_Device_get_cpld_intf(cpldupd_dev)->scan== NULL)
    {
        cpldupd_printx("%s->scan is not impelented\n",dev_name);
        return -2;
    }

    CpldUpd_Device_get_cpld_intf(cpldupd_dev)->scan(cpldupd_dev);

    return 0;
}

int do_cpldupd_debug(void)
{
    cpldupd_printx("Not implemented\n");
    return 0;
}
