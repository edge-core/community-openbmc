/**--------------------------------
* Pericom
* ---------------------------------
*
*--------------------------------------------------------------
**/

#include "cpldupd_device.h"
#include "cpldupd_jtag.h"

#define DEFAULT_TCK_SETUP 1
#define DEFAULT_TCK_HOLD 1
#define DEFAULT_CLK_COUNT 0

#define DEFAULT_PRE_IR  0
#define DEFAULT_POST_IR 0
#define DEFAULT_PRE_DR  0
#define DEFAULT_POST_DR 0
#define DEFAULT_FLAG    0

/* Configurable variable */
static int  config_tck_setup = DEFAULT_TCK_SETUP;
static int  config_tck_hold  = DEFAULT_TCK_HOLD;
static int  config_clk_count = DEFAULT_CLK_COUNT;
static int  config_pre_ir    = DEFAULT_PRE_IR;
static int  config_post_ir   = DEFAULT_POST_IR;
static int  config_pre_dr    = DEFAULT_PRE_DR;
static int  config_post_dr   = DEFAULT_POST_DR;
static int  config_flag      = DEFAULT_FLAG;

static unsigned int g_clock_count=0;

static void (*JtagIf_write_TCK)(int value)=NULL;
static void (*JtagIf_write_TMS)(int value)=NULL;
static void (*JtagIf_write_TDI)(int value)=NULL;
static void (*JtagIf_write_TRST)(int value)=NULL;
static void (*JtagIf_write_ENA)(int value)=NULL;
static int  (*JtagIf_read_TDO)(void)=NULL;
static int  (*JtagIf_open)(int flag)=NULL;
static int  (*JtagIf_close)(int flag)=NULL;
static int  xilinx_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int  xilinx_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

static int xilinx_init_configuration(struct CpldUpd_Device* cpldupd_dev)
{
    int value=0;
    struct CpldUpd_Config* cfg_list=CpldUpd_Device_get_config_list(cpldupd_dev);
    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "TCK_SETUP", &value))
    {
        config_tck_setup=value;
        cpldupd_printx("CFG.TCK_SETUP=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "TCK_HOLD",  &value))
    {
        config_tck_hold=value;
        cpldupd_printx("CFG.TCK_HOLD=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "CLK_COUNT",  &value))
    {
        config_clk_count=value;
        cpldupd_printx("CFG.CLK_COUNT=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "PRE_IR",  &value))
    {
        config_pre_ir=value;
        cpldupd_printx("CFG.PRE_IR=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "POST_IR",  &value))
    {
        config_post_ir=value;
        cpldupd_printx("CFG.POST_IR=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "PRE_DR",  &value))
    {
        config_pre_dr=value;
        cpldupd_printx("CFG.PRE_DR=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "POST_DR",  &value))
    {
        config_post_dr=value;
        cpldupd_printx("CFG.POST_DR=%d\n",value);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "FLAG",  &value))
    {
        config_flag=value;
        cpldupd_printx("CFG.FLAG=%d\n",value);
    }

    return 0;
}

static int xilinx_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
{
    struct JTAG_Interface* jtag_intf = CpldUpd_Device_get_jtag_intf(cpldupd_dev);

    if( jtag_intf == NULL )
        return -1;

    JtagIf_write_TCK  = jtag_intf->JtagIf_write_TCK;
    JtagIf_write_TMS  = jtag_intf->JtagIf_write_TMS;
    JtagIf_write_TDI  = jtag_intf->JtagIf_write_TDI;
    JtagIf_write_TRST = jtag_intf->JtagIf_write_TRST;
    JtagIf_write_ENA  = jtag_intf->JtagIf_write_ENA;
    JtagIf_read_TDO   = jtag_intf->JtagIf_read_TDO;
    JtagIf_open       = jtag_intf->JtagIf_open;
    JtagIf_close      = jtag_intf->JtagIf_close;

    if( JtagIf_write_TCK  == NULL ||
        JtagIf_write_TMS  == NULL ||
        JtagIf_write_TDI  == NULL ||
        JtagIf_write_TRST == NULL ||
        JtagIf_write_ENA  == NULL ||
        JtagIf_read_TDO   == NULL ||
        JtagIf_open       == NULL ||
        JtagIf_close      == NULL)
    return -2;

    return 0;
}

struct idcode_data_s xilinx_idcode_data = {
    .ir_length = 6,
    .idcode_cmd = 0x09,
    .idcode_table = (struct idcode_table_s[]){
        {"XC7A75T"   ,0x13632093},
        {"XCKU035"   ,0x13823093},
        {"XC7A35T"   ,0x0362d093},
        {NULL        ,0},
        },
};

int xilinx_display_idcode(int idcode)
{
    struct idcode_table_s *pt = xilinx_idcode_data.idcode_table;
    int found = 0;
    while(pt->name != NULL)
    {
        if(idcode == pt->idcode)
        {
            if(found == 1)
                cpldupd_printx("/");

            cpldupd_printx("%s", pt->name);
            found = 1;
        }
        pt++;
    }

    if(found == 0)
        cpldupd_printx("%s (0x%08x)\n", "UNKNOWN", idcode);
    else
        cpldupd_printx(" (0x%08x)\n", idcode);

    return 1;
}

int xilinx_scan(struct CpldUpd_Device* cpldupd_dev)
{
    int i = 0;
    int num_dev = 0;
    int pre_ir, post_ir, pre_dr, post_dr;
    int idcode = 0;
    int ret = 0;
    int idcode_cmd = 0;
    int ir_length = 0;
    struct JTAG_Interface* jtag_intf = CpldUpd_Device_get_jtag_intf(cpldupd_dev);

    int exec_result=0;
    exec_result = xilinx_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = xilinx_init_jtag_intf(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    exec_result = JtagIf_open(config_flag);
    if( exec_result < 0 ){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }

    num_dev = jtag_scan_num_dev(jtag_intf);
    if(num_dev <= 0)
    {
        cpldupd_printx("Can't scan number of devices, please check jtag path and signal\n");
        return -1;
    }
    else
        cpldupd_printx("Detect %d devices\n", num_dev);

    idcode_cmd = xilinx_idcode_data.idcode_cmd;
    ir_length  = xilinx_idcode_data.ir_length;
    for(i=0; i<num_dev;i++)
    {
	/* DR == number of bypass chip */
        if((i < config_pre_dr) || (i >= (num_dev-config_post_dr)))
        {
            cpldupd_printx("#%d BYPASS\n",i);
            continue;
        }

        pre_ir  = (i-config_pre_dr)*xilinx_idcode_data.ir_length + config_pre_ir;
        post_ir = (num_dev-1-i-config_post_dr)*xilinx_idcode_data.ir_length + config_post_ir;
        pre_dr  = i + config_pre_dr;
        post_dr = num_dev-1-i + config_post_dr;

        ret = jtag_get_idcode_from_cmd(jtag_intf, idcode_cmd, ir_length, pre_ir, post_ir, pre_dr, post_dr, &idcode);
        cpldupd_printx("#%d ",i);
        if(ret == 0)
        {
            xilinx_display_idcode(idcode);
        }
        else
            cpldupd_printx("Get ID failed\n");
    }

    JtagIf_close(config_flag);
    return 0;
}

struct CPLD_Interface CPLD_XILINX={

    .name           = "Xilinx",
    .update         = NULL,
    .scan           = xilinx_scan,
};

