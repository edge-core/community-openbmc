/**-----------------------------------------
* Altera interface, for JBIMAIN.C, JBIJTAG.C
* *-----------------------------------------
* int jbi_jtag_io(int tms, int tdi, int read_tdo);
* void jbi_delay(long microseconds);
* void jbi_message(char *message_text);
* void jbi_export_integer(char *key, long value);
* void jbi_export_boolean_array(char *key, unsigned char *data, long count);
* void *jbi_malloc(unsigned int size);
* void jbi_free(void *ptr);
* *------------------------
**/

#include "./Jam_64/jbiexprt.h"
#include "./Jam_64/jbijtag.h"
#include "./Jam_64/jbicomp.h"
#include "./Jam_64/jbiport.h"
#include "cpldupd_device.h"
#include "cpldupd_jtag.h"

#define DEFAULT_TCK_SETUP 1
#define DEFAULT_TCK_HOLD 1
#define DEFAULT_DO_REAL_TIME_ISP 1
#define DEFAULT_CLK_COUNT 0
#define DEFAULT_DO_DISABLE_ISP_CLAMP 1
#define DEFAULT_SRAM_DOWNLOAD 1
#define DEFAULT_DO_FORCE_SRAM_DOWNLOAD 0
#define DEFAULT_ACTION_CONFIGURE 0

static void (*JtagIf_write_TCK)(int value)=NULL;
static void (*JtagIf_write_TMS)(int value)=NULL;
static void (*JtagIf_write_TDI)(int value)=NULL;
static void (*JtagIf_write_TRST)(int value)=NULL;
static void (*JtagIf_write_ENA)(int value)=NULL;
static int  (*JtagIf_read_TDO)(void)=NULL;
static int  (*JtagIf_open)(void)=NULL;
static int  (*JtagIf_close)(void)=NULL;

/* Configurable variable */
static int  config_tck_setup=DEFAULT_TCK_SETUP;
static int  config_tck_hold=DEFAULT_TCK_HOLD;
static int  config_do_disable_isp_clamp=DEFAULT_DO_DISABLE_ISP_CLAMP;
static int  config_do_real_time_isp=DEFAULT_DO_REAL_TIME_ISP;
static int  config_clk_count=DEFAULT_CLK_COUNT;
static int  config_sram_download=DEFAULT_SRAM_DOWNLOAD;
static int  config_do_force_sram_download=DEFAULT_DO_FORCE_SRAM_DOWNLOAD;
static int  config_action_configure=DEFAULT_ACTION_CONFIGURE;

static int  altera_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int  altera_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);
static int  altera_update_sram_download(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev);

void jbi_delay(int microseconds)
{
    cpldupd_delay(microseconds);
}

static unsigned int g_clock_count=0;

/**
 * Sample tms tdi and read tdo result
**/
int jbi_jtag_io(int tms, int tdi, int read_tdo)
{
    int tdo = 0;

   /* TDI & TMS, sample at raising, so change with falling edge*/
    (tms) ? JtagIf_write_TMS(1): JtagIf_write_TMS(0);  /* tms != 0, JtagIf_write_TMS(1) */
    (tdi) ? JtagIf_write_TDI(1): JtagIf_write_TDI(0);  /* tdi != 0, JtagIf_write_TDI(1) */

    /* TCK */
    JtagIf_write_TCK(0);
    cpldupd_delay(config_tck_hold);

    /*Can get output after falling edge*/
    if(read_tdo)
        tdo = JtagIf_read_TDO();

    JtagIf_write_TCK(1);
    cpldupd_delay(config_tck_setup);

    g_clock_count++;
    cpldupd_show_progress(g_clock_count, config_clk_count, 500);

    return tdo;
}

void jbi_message(char *message_text)
{
    cpldupd_printx("%s\n", message_text);
}

void jbi_export_integer(char *key, int value)
{
    cpldupd_printx("Export: key = \"%s\", value = %ld\n", key, value);
}

void jbi_export_boolean_array(char *key, unsigned char *data, int count)
{
    int i;

    cpldupd_printx("Export: key = \"%s\", %ld bits, value =\n", key, count);
    for(i=0; i < count; i++)
        cpldupd_printx("%02X ", data[i]);

    cpldupd_printx("\n");
}

void *jbi_malloc(unsigned int size)
{
    return cpldupd_malloc(size);
}

void jbi_free(void *ptr)
{
    if(ptr != NULL){
        cpldupd_free(ptr);
    }
}

/*************************************
* Cpldupd interface,
* ************************************
* input file data array
* input file data array size
* input cpldupd_device structure
* output 0=PASS
*************************************/

int altera_update(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    JBI_RETURN_TYPE exec_result = 0, crc_result = 0;
    int error_address = 0;
    int exit_code = 0;
    int format_version = 0;

    int reset_jtag=0;           /* 0 = do not reset JTAG TAP after use */
    char *action_program = "PROGRAM";      /* programmed and verified, -aPROGRAM */
    char *action_configure = "CONFIGURE";  /* -aCONFIGURE, it is use for loading SFL(Serial Flash Loader)
                                              before programming serial configuration devices.
                                              Note: When in configure mode, all IO will be no function.
                                              If CPLD does control reset/power, the system might be reset*/
    char *init_list[8] = {      /* -dDO_BYPASS_UFM=1 -dDO_REAL_TIME_ISP=1 , */
        "DO_BYPASS_UFM=1",
        "DO_REAL_TIME_ISP=0",   /* DO_REAL_TIME_ISP, 0=NO power-cycle require, 1=Need power-cycle */
        "DO_DISABLE_ISP_CLAMP=0",
        "DO_FORCE_SRAM_DOWNLOAD=0",
        NULL};

    cpldupd_printx("Update CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    exec_result = altera_init_configuration(cpldupd_dev);
    if ( 0 != exec_result )
    {
        cpldupd_printx("Failed to init configuration!\n", exec_result);
        return -1;
    }

    if(config_do_real_time_isp == 1){
        init_list[1] = "DO_REAL_TIME_ISP=1";
        /* do_force_sram_download is used with real_time_isp */
        if(config_do_force_sram_download) {
            init_list[3] = "DO_FORCE_SRAM_DOWNLOAD=1";

        /* SRAM_DOWNLOAD is allowed only if "DO_REAL_TIME_ISP=1". */
        if(config_sram_download)
            return altera_update_sram_download(filedata, filesize, cpldupd_dev);
        }
    }

    if(config_do_disable_isp_clamp == 1)
        init_list[2] = "DO_DISABLE_ISP_CLAMP=1";

    exec_result = altera_init_jtag_intf(cpldupd_dev);
    if( 0 != exec_result )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Check CRC */
    unsigned short expected_crc=0;
    unsigned short actual_crc=0;

    crc_result = jbi_check_crc((unsigned char*)filedata, filesize, &expected_crc, &actual_crc);
    cpldupd_printx( "\nExpected CRC:   0x%.4X\n", expected_crc );
    cpldupd_printx( "Calculated CRC: 0x%.4X\n"  , actual_crc );

    if(crc_result != 0) {
            cpldupd_printx("*** CRC checksum error on downloaded CPLD code!\n");
            return -1;
    }

    /* Start Update CPLD code */
    exec_result = JtagIf_open();
    if(exec_result < 0){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }
    JtagIf_write_ENA(1);

    if(config_action_configure == 1)
    {
        cpldupd_printx("ACTION_CONFIGURE-->\n");
        exec_result = jbi_execute((unsigned char*)filedata, filesize, NULL, 0,
                                  action_configure, init_list, reset_jtag,
                                 &error_address, &exit_code, &format_version);
        cpldupd_printx("<--ACTION_CONFIGURE\n");

        if(exec_result == 0 && exit_code == 0){
            cpldupd_printx("CONFIGURE returned success\n");
            cpldupd_printx("exec_result: %d, exit code: %d; file format version: %d\n",
                            exec_result, exit_code, format_version);
        }else{
            cpldupd_printx("Failed to CONFIGURE\n");
            cpldupd_printx("exec_result: %d, exit code: %ld, error addr: %ld, file format version %d\n",
                            exec_result, exit_code, error_address, format_version );
        }
    }

    cpldupd_printx("-->\n");

    exec_result = jbi_execute((unsigned char*)filedata, filesize, NULL, 0,
                              action_program, init_list, reset_jtag,
                             &error_address, &exit_code, &format_version);

    cpldupd_printx("<--\n");
    JtagIf_write_ENA(0);
    JtagIf_close();
    cpldupd_printx("Clock Count=%d\n",g_clock_count);

    if(exec_result == 0 && exit_code == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d, exit code: %d; file format version: %d\n",
                        exec_result, exit_code, format_version);
    }else{
        cpldupd_printx("Failed to update CPLD firmware\n");
        cpldupd_printx("exec_result: %d, exit code: %ld, error addr: %ld, file format version %d\n",
                        exec_result, exit_code, error_address, format_version );
    }

    return exit_code;
}

static int altera_update_sram_download(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    JBI_RETURN_TYPE exec_result = 0, crc_result = 0;
    int error_address = 0;
    int exit_code = 0;
    int format_version = 0;
    int reset_jtag=0;                   /* 0 = do not reset JTAG TAP after use */
//    char *action = "SRAM_DOWNLOAD";     /* download code to SRAM, -aSRAM_DOWNLOAD */
    char *action = "VERIFY";
    char *init_list[2] = { NULL};
    unsigned short expected_crc=0;
    unsigned short actual_crc=0;

    cpldupd_printx("Download CPLD code from flash to SRAM\n");

    exec_result = altera_init_jtag_intf(cpldupd_dev);
    if( 0 != exec_result ){
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Check CRC */
    crc_result = jbi_check_crc((unsigned char*)filedata, filesize, &expected_crc, &actual_crc);
    cpldupd_printx( "\nExpected CRC:   0x%.4X\n", expected_crc );
    cpldupd_printx( "Calculated CRC: 0x%.4X\n"  , actual_crc );

    if(crc_result != 0) {
            cpldupd_printx("*** CRC checksum error on downloaded CPLD code!\n");
            return -1;
    }

    /* Start Update CPLD code */
    exec_result = JtagIf_open();
    if(exec_result < 0){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }
    JtagIf_write_ENA(1);
    cpldupd_printx("-->\n");

    exec_result = jbi_execute((unsigned char*)filedata, filesize, NULL, 0, action, init_list, reset_jtag, &error_address, &exit_code, &format_version);

    cpldupd_printx("<--\n");
    JtagIf_write_ENA(0);
    JtagIf_close();

    if(exec_result == 0 && exit_code == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d, exit code: %d; file format version: %d\n",
                        exec_result, exit_code, format_version);
    }else{
        cpldupd_printx("Failed to download CPLD code from flash to SRAM\n");
        cpldupd_printx("exec_result: %d, exit code: %ld, error addr: %ld, file format version %d\n",
                        exec_result, exit_code, error_address, format_version );
        return -1;
    }

    return 0;
}

int altera_verify(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    JBI_RETURN_TYPE exec_result = 0, crc_result = 0;
    int error_address = 0;
    int exit_code = 0;
    int format_version = 0;

    int reset_jtag=0;           /* 0 = do not reset JTAG TAP after use */
    char *action = "VERIFY";    /* verified, -aVERIFY */
    char *init_list[8] = {
        "DO_BYPASS_UFM=1",
        "DO_BYPASS_CFM=1",      
        "DO_VERIFY=1", 
        "DO_REAL_TIME_ISP=1",
        "DO_DISABLE_ISP_CLAMP=1",
        NULL};

    cpldupd_printx("Verify CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    //init JTAG interface
    exec_result = altera_init_jtag_intf(cpldupd_dev);
    if( 0 != exec_result ){
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    /* Check input file */
    unsigned short expected_crc=0;
    unsigned short actual_crc=0;

    crc_result = jbi_check_crc((unsigned char*)filedata, filesize, &expected_crc, &actual_crc);
    cpldupd_printx( "\nExpected CRC:   0x%.4X\n", expected_crc );
    cpldupd_printx( "Calculated CRC: 0x%.4X\n"  , actual_crc );

    if(crc_result != 0) {
            cpldupd_printx("*** CRC checksum error on downloaded CPLD code!\n");
            return -1;
    }

    //start
    exec_result = JtagIf_open();
    if(exec_result < 0){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }
    JtagIf_write_ENA(1);
    cpldupd_printx("-->\n");

    exec_result = jbi_execute((unsigned char*)filedata, filesize, NULL, 0, action, init_list, reset_jtag, &error_address, &exit_code, &format_version);

    cpldupd_printx("<--\n");
    JtagIf_write_ENA(0);
    JtagIf_close();
    cpldupd_printx("Clock Count=%d\n",g_clock_count);

    if(exec_result == 0 && exit_code == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d, exit code: %d; file format version: %d\n",
                        exec_result, exit_code, format_version);
    }else{
        cpldupd_printx("Failed to verify CPLD firmware\n");
        cpldupd_printx("exec_result: %d, exit code: %ld, error addr: %ld, file format version %d\n",
                        exec_result, exit_code, error_address, format_version );
    }

    return exit_code;
}

static int altera_init_configuration(struct CpldUpd_Device* cpldupd_dev)
{
    int value=0;
    struct CpldUpd_Config* cfg_list=CpldUpd_Device_get_config_list(cpldupd_dev);
    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "TCK_SETUP", &value))
    {
        if(value < 0)
            return -1;

        config_tck_setup=value;
        cpldupd_printx("CFG.TCK_SETUP=%d\n", config_tck_setup);
    }
    else
        cpldupd_printx("CFG.TCK_SETUP=%d (default)\n",config_tck_setup);

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "TCK_HOLD",  &value))
    {
        if(value < 0)
            return -2;

        config_tck_hold=value;
        cpldupd_printx("CFG.TCK_HOLD=%d\n",config_tck_hold);
    }
    else
        cpldupd_printx("CFG.TCK_HOLD=%d (default)\n",config_tck_hold);

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "DO_DISABLE_ISP_CLAMP",  &value))
    {
        if(value != 1 && value != 0)
            return -3;

        config_do_disable_isp_clamp=value;
        cpldupd_printx("CFG.DO_DISABLE_ISP_CLAMP=%d\n",config_do_disable_isp_clamp);
    }
    else
        cpldupd_printx("CFG.DO_DISABLE_ISP_CLAMP=%d (default)\n",config_do_disable_isp_clamp);

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "DO_REAL_TIME_ISP",  &value))
    {
        if(value != 1 && value != 0)
            return -3;

        config_do_real_time_isp=value;
        cpldupd_printx("CFG.DO_REAL_TIME_ISP=%d\n",config_do_real_time_isp);
    }
    else
        cpldupd_printx("CFG.DO_REAL_TIME_ISP=%d (default)\n",config_do_real_time_isp);

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "CLK_COUNT",  &value))
    {
        if(value < 0)
            return -2;

        config_clk_count=value;
        cpldupd_printx("CFG.CLK_COUNT=%d\n",config_clk_count);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "SRAM_DOWNLOAD",  &value))
    {
        if(value < 0)
            return -2;

        config_sram_download = value;
        cpldupd_printx("CFG.SRAM_DOWNLOAD=%d\n", config_sram_download);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "DO_FORCE_SRAM_DOWNLOAD",  &value))
    {
        if(value < 0)
            return -2;

        config_do_force_sram_download = value;
        cpldupd_printx("CFG.DO_FORCE_SRAM_DOWNLOAD=%d\n", config_do_force_sram_download);
    }

    if( 0 == CpldUpd_Config_get_config_value_by_name(cfg_list, "ACTION_CONFIGURE",  &value))
    {
        if(value < 0)
            return -2;

        config_action_configure = value;
        cpldupd_printx("CFG.ACTION_CONFIGURE=%d\n", config_action_configure);
    }

    return 0;
}

static int altera_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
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

/* Reference max5_handbook.pdf and mv51006.pdf */
/* Table get from idcode.jam */
struct idcode_data_s altera_maxv5_idcode_data = {
    .ir_length = 10,
    .idcode_cmd = 0x06,
    .idcode_table = (struct idcode_table_s[]){
        {"EPM7032S"            ,0x070320DD},
        {"EPM7064S"            ,0x070640DD},
        {"EPM7096S"            ,0x070960DD},
        {"EPM7128S/A"          ,0x071280DD},
        {"EPM7160S"            ,0x071600DD},
        {"EPM7192S"            ,0x071920DD},
        {"EPM7256S/A"          ,0x072560DD},
        {"EPM7032AE/EPM3032A"  ,0x170320DD},
        {"EPM7064AE/EPM3064A"  ,0x170640DD},
        {"EPM7128AE/EPM3128A"  ,0x171280DD},
        {"EPM7256AE/EPM3256A"  ,0x172560DD},
        {"EPM7512AE/EPM3512A"  ,0x175120DD},
        {"EPM7032B"            ,0x270320DD},
        {"EPM7064B"            ,0x270640DD},
        {"EPM7128B"            ,0x271280DD},
        {"EPM7256B"            ,0x272560DD},
        {"EPM7512B"            ,0x275120DD},
        {"EPM9320/A"           ,0x093200DD},
        {"EPM9400"             ,0x094000DD},
        {"EPM9480"             ,0x094800DD},
        {"EPM9560/A"           ,0x095600DD},
        {"EPM240"              ,0x020A10DD},
        {"EPM570"              ,0x020A20DD},
        {"EPM1270"             ,0x020A30DD},
        {"EPM2210"             ,0x020A40DD},
        {"EPM240Z"             ,0x020A50DD},
        {"EPM570Z"             ,0x020A60DD},
        {"EPC2"                ,0x010020DD},
        {"EPC4/EPC8/EPC16"     ,0x0100A0DD},
        {"EP20K100"            ,0x004160DD},
        {"EP20K200"            ,0x008320DD},
        {"EP20K400"            ,0x016640DD},
        {"EP20K30E"            ,0x080300DD},
        {"EP20K60E"            ,0x080600DD},
        {"EP20K100E"           ,0x081000DD},
        {"EP20K160E"           ,0x081600DD},
        {"EP20K200E/C"         ,0x082000DD},
        {"EP20K300E"           ,0x083000DD},
        {"EP20K400E/C"         ,0x084000DD},
        {"EP20K600E/C"         ,0x086000DD},
        {"EP20K1000E/C"        ,0x090000DD},
        {"EP20K1500E"          ,0x095000DD},
        {"EP2A15"              ,0x0C4000DD},
        {"EP2A25"              ,0x0C6000DD},
        {"EP2A40"              ,0x0D0000DD},
        {"EP2A70"              ,0x0E0000DD},
        {"EPF10K10/A"          ,0x010100DD},
        {"EPF10K20"            ,0x010200DD},
        {"EPF10K30/A"          ,0x010300DD},
        {"EPF10K40"            ,0x010400DD},
        {"EPF10K50/V"          ,0x010500DD},
        {"EPF10K70"            ,0x010700DD},
        {"EPF10K100/A"         ,0x001000DD},
        {"EPF10K130V"          ,0x001300DD},
        {"EPF10K250A"          ,0x002500DD},
        {"EPF10K100B"          ,0x101000DD},
        {"EP1K10"              ,0x110100DD},
        {"EP1K30/EPF10K30E"    ,0x110300DD},
        {"EP1K50/EPF10K50E/S"  ,0x110500DD},
        {"EP1K100/EPF10K100E"  ,0x201000DD},
        {"EPF10K130E"          ,0x101300DD},
        {"EPF10K200E/S"        ,0x102000DD},
        {"EP1S10"              ,0x020010DD},
        {"EP1S20"              ,0x020020DD},
        {"EP1S25"              ,0x020030DD},
        {"EP1S30"              ,0x020040DD},
        {"EP1S40"              ,0x020050DD},
        {"EP1S60"              ,0x020060DD},
        {"EP1S80"              ,0x020070DD},
        {"EP2S15"              ,0x020910DD},
        {"EP2S30"              ,0x020920DD},
        {"EP2S60"              ,0x120930DD},
        {"EP2S90"              ,0x020940DD},
        {"EP2S130"             ,0x020950DD},
        {"EP2S180"             ,0x020960DD},
        {"EP3SL50"             ,0x021080DD},
        {"EP3SL70"             ,0x021010DD},
        {"EP3SL110"            ,0x021090DD},
        {"EP3SL150"            ,0x021020DD},
        {"EP3SL200"            ,0x021030DD},
        {"EP3SL340"            ,0x021050DD},
        {"EP3SE50"             ,0x021060DD},
        {"EP3SE80"             ,0x0210A0DD},
        {"EP3SE110"            ,0x021070DD},
        {"EP3SE260"            ,0x021040DD},
        {"EP1SGX10"            ,0x020410DD},
        {"EP1SGX25"            ,0x020430DD},
        {"EP1SGX40"            ,0x020450DD},
        {"EP2SGX30"            ,0x020E10DD},
        {"EP2SGX60"            ,0x020E20DD},
        {"EP2SGX90"            ,0x020E30DD},
        {"EP2SGX130"           ,0x020E40DD},
        {"EP1AGX20"            ,0x021210DD},
        {"EP1AGX35"            ,0x021210DD},
        {"EP1AGX50"            ,0x021220DD},
        {"EP1AGX60"            ,0x021220DD},
        {"EP1AGX90"            ,0x021230DD},
        {"EP1C3"               ,0x020810DD},
        {"EP1C4"               ,0x020850DD},
        {"EP1C6"               ,0x020820DD},
        {"EP1C12"              ,0x020830DD},
        {"EP1C20"              ,0x020840DD},
        {"EP2C5"               ,0x020B10DD},
        {"EP2C8"               ,0x020B20DD},
        {"EP2C20"              ,0x020B30DD},
        {"EP2C35"              ,0x020B40DD},
        {"EP2C50"              ,0x020B50DD},
        {"EP2C70"              ,0x020B60DD},
        {"EP3C5"               ,0x020F10DD},
        {"EP3C10"              ,0x020F10DD},
        {"EP3C16"              ,0x020F20DD},
        {"EP3C25"              ,0x020F30DD},
        {"EP3C40"              ,0x020F40DD},
        {"EP3C55"              ,0x020F50DD},
        {"EP3C80"              ,0x020F60DD},
        {"EP3C120"             ,0x020F70DD},
        {"Cyclone V E A2"      ,0x02b150dd},
        {"Cyclone V E A4"      ,0x02b050dd},
        {"Cyclone V E A5"      ,0x02b220dd},
        {"Cyclone V E A7"      ,0x02b130dd},
        {"Cyclone V E A9"      ,0x02b140dd},
        {"Cyclone V GX C3"     ,0x02b010dd},
        {"Cyclone V GX C4"     ,0x02b120dd},
        {"Cyclone V GX C5"     ,0x02b020dd},
        {"Cyclone V GX C7"     ,0x02b030dd},
        {"Cyclone V GX C9"     ,0x02b040dd},
        {"Cyclone V GT D5"     ,0x02b020dd},
        {"Cyclone V GT D7"     ,0x02b030dd},
        {"Cyclone V GT D9"     ,0x02b040dd},
        {"Cyclone V SE A2"     ,0x02d110dd},
        {"Cyclone V SE A4"     ,0x02d010dd},
        {"Cyclone V SE A5"     ,0x02d120dd},
        {"Cyclone V SE A6"     ,0x02d020dd},
        {"Cyclone V SX C2"     ,0x02d110dd},
        {"Cyclone V SX C4"     ,0x02d010dd},
        {"Cyclone V SX C5"     ,0x02d120dd},
        {"Cyclone V SX C6"     ,0x02d020dd},
        {"Cyclone V ST D5"     ,0x02d120dd},
        {"Cyclone V ST D6"     ,0x02d020dd},
        {"10M02 Single Supply" ,0x031810DD},
        {"10M04 Single Supply" ,0x0318A0DD},
        {"10M08 Single Supply" ,0x031820DD},
        {"10M16 Single Supply" ,0x031830DD},
        {"10M25 Single Supply" ,0x031840DD},
        {"10M40 Single Supply" ,0x0318D0DD},
        {"10M50 Single Supply" ,0x031850DD},
        {"10M02 Double Supply" ,0x031010DD},
        {"10M04 Double Supply" ,0x0310A0DD},
        {"10M08 Double Supply" ,0x031020DD},
        {"10M16 Double Supply" ,0x031030DD},
        {"10M25 Double Supply" ,0x031040DD},
        {"10M40 Double Supply" ,0x0310D0DD},
        {"10M50 Double Supply" ,0x031050DD},
        {"5M40Z"               ,0x020A50DD},
        {"5M80Z"               ,0x020A50DD},
        {"5M160Z"              ,0x020A50DD},
        {"5M240Z (Not T144)"   ,0x020A50DD},
        {"5M240Z (T144)"       ,0x020A60DD},
        {"5M570Z"              ,0x020A60DD},
        {"5M1270Z (Not F324)"  ,0x020A30DD},
        {"5M1270Z (F324)"      ,0x020A40DD},
        {"5M2210Z"             ,0x020A40DD},
        {NULL                  ,0},
        },
};

int altera_display_idcode(int idcode)
{
    struct idcode_table_s *pt = altera_maxv5_idcode_data.idcode_table;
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

int altera_scan(struct CpldUpd_Device* cpldupd_dev)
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
    exec_result = altera_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = altera_init_jtag_intf(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init JTAG interface! %d\n", exec_result);
        return -1;
    }

    exec_result = JtagIf_open();
    if( exec_result < 0 ){
        cpldupd_printx("Failed to open JTAG interface! %d\n", exec_result);
        return -1;
    }
    JtagIf_write_ENA(1);

    num_dev = jtag_scan_num_dev(jtag_intf);
    if(num_dev <= 0)
    {
        cpldupd_printx("Can't scan number of devices, please check jtag path and signal\n");
        return -1;
    }
    else
        cpldupd_printx("Detect %d devices\n", num_dev);

    idcode_cmd = altera_maxv5_idcode_data.idcode_cmd;
    ir_length  = altera_maxv5_idcode_data.ir_length;
    for(i=0;i<num_dev;i++)
    {
        pre_ir = MAX_IR_LEN;
        post_ir = i*altera_maxv5_idcode_data.ir_length;
        pre_dr = num_dev-1-i;
        post_dr = 0;
        ret = jtag_get_idcode_from_cmd(jtag_intf, idcode_cmd, ir_length, pre_ir, post_ir, pre_dr, post_dr, &idcode);
        cpldupd_printx("#%d ",i);
        if(ret == 0)
        {
            altera_display_idcode(idcode);
        }
        else
            cpldupd_printx("Get ID failed\n");
    }

    JtagIf_write_ENA(0);
    JtagIf_close();
    return 0;
}

struct CPLD_Interface CPLD_ALTERA={

    .name           = "Altera",
    .update         = altera_update,
    .verify         = altera_verify,
    .scan           = altera_scan,
};

