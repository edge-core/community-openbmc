/*
 * Copyright (C) 2018 Accton Technology Corporation. All rights reserved
 */

#include "./machxo3_v0/machxo3.h"
#include "./machxo3_v0/machxo3_asc.h"
#include "cpldupd_device.h"

#define DEFAULT_CLK_COUNT 0
#define DEFAULT_AUTO_REFRESH 0

static unsigned int g_msg_count=0;

static int  (*JtagIf_open)(void)=NULL;
static int  (*JtagIf_close)(void)=NULL;
static int  (*JtagIf_msg)(char *tx_buf, int tx_len, char *rx_buf, int rx_len)=NULL;
static int  machxo3_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int  machxo3_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

/* Configurable variable */
static int  config_clk_count=DEFAULT_CLK_COUNT;
static int  config_auto_refresh=DEFAULT_AUTO_REFRESH;
static int  config_idcode_valid=0;
static int  config_idcode=0;

int machxo3_sys_udelay(unsigned long long microsecond)
{
    cpldupd_delay(microsecond);
    return 0;
}

int machxo3_sys_output(char* string)
{
    cpldupd_printx("%s",string);
    return 0;
}

int machxo3_sys_output_hex(int value)
{
    cpldupd_printx("%02X", value);
    return 0;
}

int machxo3_cmd(char *tx_buf, int tx_len, char *rx_buf, int rx_len)
{
    int i=0;
    if(JtagIf_msg(tx_buf, tx_len, rx_buf, rx_len) != 0 )
    {
        cpldupd_printx("%s: failed\n", __func__);
        cpldupd_printx("\ntx_buf:");
        for(i=0; i < tx_len ;i++)
            cpldupd_printx("%02X ", tx_buf[i]);

        cpldupd_printx("\nrx_buf:");
        for(i=0; i < rx_len ;i++)
            cpldupd_printx("%02X ", rx_buf[i]);

        cpldupd_printx("\n");
        return 1;
    }
    g_msg_count++;
    cpldupd_show_progress(g_msg_count, 0, 500);
    return 0;
}

/*************************************
* Cpldupd interface,
* ************************************
* input file data array
* input file data array size
* input cpldupd_device structure
* output 0=PASS
*************************************/

static int machxo3_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int machxo3_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

int machxo3_update(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;
    struct machxo3_options options;

    cpldupd_printx("Update CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    exec_result = machxo3_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    options.auto_refresh = config_auto_refresh;
    if(config_idcode_valid == 1)
    {
        options.idcode_valid = config_idcode_valid;
        options.idcode = config_idcode;
    }

    exec_result = machxo3_init_jtag_intf(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Start Update CPLD code */
    exec_result = JtagIf_open();
    if( exec_result < 0 ){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }

    cpldupd_printx("-->\n");
    exec_result = machxo3_flow(filedata, filesize, &options);
    cpldupd_printx("<--\n");

    JtagIf_close();

    if(exec_result == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
    }else{
        cpldupd_printx("Failed to update CPLD firmware\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
        return -1;
    }

    return 0;
}

static int machxo3_init_configuration(struct CpldUpd_Device* cpldupd_dev)
{
    int value=0;
    struct CpldUpd_Config* cfg_list=CpldUpd_Device_get_config_list(cpldupd_dev);
    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "CLK_COUNT",  &value))
    {
        config_clk_count=value;
        cpldupd_printx("CFG.CLK_COUNT=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "AUTO_REFRESH",  &value))
    {
        config_auto_refresh=value;
        cpldupd_printx("CFG.AUTO_REFRESH=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "IDCODE",  &value))
    {
        config_idcode_valid=1;
        config_idcode=value;
        cpldupd_printx("CFG.IDCODE=0x%x\n",config_idcode);
    }
    return 0;
}

static int machxo3_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
{
    struct JTAG_Interface* jtag_intf = CpldUpd_Device_get_jtag_intf(cpldupd_dev);

    if( jtag_intf == NULL )
        return -1;

    JtagIf_open       = jtag_intf->JtagIf_open;
    JtagIf_close      = jtag_intf->JtagIf_close;
    JtagIf_msg        = jtag_intf->JtagIf_msg;

    if( JtagIf_open       == NULL ||
        JtagIf_close      == NULL ||
        JtagIf_msg        == NULL)
    return -2;

    return 0;
}

struct CPLD_Interface CPLD_MACHXO3={

    .name           = "MACHXO3",
    .update         = machxo3_update,
};

//MACHXO3_ASC
static int machxo3_asc_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int machxo3_asc_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

int machxo3_asc_update(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;
    struct machxo3_options options;

    cpldupd_printx("Update CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    exec_result = machxo3_asc_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    options.auto_refresh = config_auto_refresh;

    exec_result = machxo3_asc_init_jtag_intf(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Start Update CPLD code */
    exec_result = JtagIf_open();
    if( exec_result < 0 ){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }

    cpldupd_printx("-->\n");
    exec_result = machxo3_asc_flow(filedata, filesize, &options);
    cpldupd_printx("<--\n");

    JtagIf_close();

    if(exec_result == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
    }else{
        cpldupd_printx("Failed to update CPLD firmware\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
        return -1;
    }

    return 0;
}

static int machxo3_asc_init_configuration(struct CpldUpd_Device* cpldupd_dev)
{
    int value=0;
    struct CpldUpd_Config* cfg_list=CpldUpd_Device_get_config_list(cpldupd_dev);
    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "CLK_COUNT",  &value))
    {
        config_clk_count=value;
        cpldupd_printx("CFG.CLK_COUNT=%d\n",value);
    }

    return 0;
}

static int machxo3_asc_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
{
    struct JTAG_Interface* jtag_intf = CpldUpd_Device_get_jtag_intf(cpldupd_dev);

    if( jtag_intf == NULL )
        return -1;

    JtagIf_open       = jtag_intf->JtagIf_open;
    JtagIf_close      = jtag_intf->JtagIf_close;
    JtagIf_msg        = jtag_intf->JtagIf_msg;

    if( JtagIf_open       == NULL ||
        JtagIf_close      == NULL ||
        JtagIf_msg        == NULL)
    return -2;

    return 0;
}


int machxo3_asc_show_ver(struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;
    char usercode[4];
    exec_result = machxo3_asc_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = machxo3_asc_init_jtag_intf(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Start Update CPLD code */
    exec_result = JtagIf_open();
    if( exec_result < 0 ){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }

    cpldupd_printx("-->\n");
    exec_result = machxo3_asc_get_usercode(usercode);
    cpldupd_printx("<--\n");
    cpldupd_printx("USERCODE[0-3]: %02x %02x %02x %02x\n", usercode[0], usercode[1], usercode[2], usercode[3]);

    JtagIf_close();

    if(exec_result == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
    }else{
        cpldupd_printx("Failed to update CPLD firmware\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        cpldupd_printx("msg_counts: %d\n", g_msg_count);
        return -1;
    }

    return 0;
}

struct CPLD_Interface CPLD_MACHXO3_ASC={

    .name           = "MACHXO3_ASC",
    .update         = machxo3_asc_update,
    .show_ver       = machxo3_asc_show_ver,
};

