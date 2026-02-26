/**--------------------------------
* Microsemi interface
* ---------------------------------
*--------------------------------------------------------------
**/

#include "cpldupd_device.h"

#define DEFAULT_TCK_SETUP 1
#define DEFAULT_TCK_HOLD 1
#define DEFAULT_CLK_COUNT 0

static void (*JtagIf_write_TCK)(int value)=NULL;
static void (*JtagIf_write_TMS)(int value)=NULL;
static void (*JtagIf_write_TDI)(int value)=NULL;
static void (*JtagIf_write_TRST)(int value)=NULL;
static void (*JtagIf_write_ENA)(int value)=NULL;
static int  (*JtagIf_read_TDO)(void)=NULL;
static int  (*JtagIf_open)(void)=NULL;
static int  (*JtagIf_close)(void)=NULL;
static int  microsemi_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int  microsemi_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

/* Configurable variable */
static int  config_tck_setup=DEFAULT_TCK_SETUP;
static int  config_tck_hold=DEFAULT_TCK_HOLD;
static int  config_clk_count=DEFAULT_CLK_COUNT;

static int g_clock_count=0;
static inline void display_clk(void)
{
    g_clock_count++;
    cpldupd_show_progress(g_clock_count, config_clk_count, 500);
}

enum {
    JTAG_PIN_TDI=0x1,
    JTAG_PIN_TCK=0x2,
    JTAG_PIN_TMS=0x4,
    JTAG_PIN_TRST=0x8,
    JTAG_PIN_TDO=0x10,
    JTAG_PIN_ENA=0x20,
};

#include "V32_Release/dpuser.h"
#include "V32_Release/dpalg.h"
#include "V32_Release/dputil.h"

/* This variable is used to select external programming vs IAP programming */
DPUCHAR hardware_interface = GPIO_SEL;
DPUCHAR enable_mss_support = FALSE;

/*
 * User attention:
 * jtag_port_reg:   8 bit Static variable to keep track of the state of all the JTAG pins 
 *                  at all times during the programming operation.
 * Note: User check the variable size to make sure it can cover the hardware IO register. 
 * 
*/
static DPUCHAR jtag_port_reg;
/*
 * User attention: 
 * Module: jtag_inp
 *      purpose: report the logic state of tdo jtag pin
 * Arguments: None
 * Return value: 8 bit value
 *      0, 0x80
 * 
*/
inline DPUCHAR jtag_inp(void)
{
    DPUCHAR ret = 0x80u;
    /* For Parallel global_buf1er board, the logic is reversed. */
    if (JtagIf_read_TDO() == 0u)
        ret = 0;
    return ret;
}
/*
 * User attention: 
 * Module: jtag_outp
 *      purpose: Set the JTAG port (all JTAG pins)
 * Arguments: 8 bit value containing the new state of all the JTAG pins
 * Return value: None
 * 
*/
inline void jtag_outp(DPUCHAR outdata)
{
    if(outdata & JTAG_PIN_TMS)
        JtagIf_write_TMS(1);
    else
        JtagIf_write_TMS(0);

    if(outdata & JTAG_PIN_TDI)
        JtagIf_write_TDI(1);
    else
        JtagIf_write_TDI(0);

    if(outdata & JTAG_PIN_TRST)
        JtagIf_write_TRST(1);
    else
        JtagIf_write_TRST(0);

    if(outdata & JTAG_PIN_TCK)
        JtagIf_write_TCK(1);
    else
        JtagIf_write_TCK(0);
}

/*
 * No need to change this function
 * Module: dp_jtag_init
 *      purpose: Set tck and trstb pins to logic level one
 * Arguments:
 *      None
 * Return value: None
 * 
*/
void dp_jtag_init(void)
{
    jtag_port_reg = JTAG_PIN_TCK | JTAG_PIN_TRST; 
    jtag_outp(jtag_port_reg);
}

/*
 * No need to change this function
 * Module: dp_jtag_tms
 *      purpose: Set tms pin to a logic level one or zero and pulse tck.
 * Arguments: 
 *      tms: 8 bit value containing the new state of tms
 * Return value: None
 * Constraints: Since jtag_outp function sets all the jtag pins, jtag_port_reg is used 
 *              to modify the required jtag pins and preseve the reset.
 * 
*/
void dp_jtag_tms(DPUCHAR tms)        
{   
    jtag_port_reg &= ~(JTAG_PIN_TMS | JTAG_PIN_TCK);
    jtag_port_reg |= (tms ? JTAG_PIN_TMS : 0u);
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_SETUP);
    jtag_port_reg |= JTAG_PIN_TCK;
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_HOLD);
    display_clk();
}

/*
 * No need to change this function
 * Module: dp_jtag_tms_tdi
 *      purpose: Set tms amd tdi pins to a logic level one or zero and pulse tck.
 * Arguments: 
 *      tms: 8 bit value containing the new state of tms
 *      tdi: 8 bit value containing the new state of tdi
 * Return value: None
 * Constraints: Since jtag_outp function sets all the jtag pins, jtag_port_reg is used 
 *              to modify the required jtag pins and preseve the reset.
 * 
*/
void dp_jtag_tms_tdi(DPUCHAR tms, DPUCHAR tdi)
{
    jtag_port_reg &= ~(JTAG_PIN_TMS | JTAG_PIN_TCK | JTAG_PIN_TDI);
    jtag_port_reg |= ((tms ? JTAG_PIN_TMS : 0u) | (tdi ? JTAG_PIN_TDI : 0u));
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_SETUP);
    jtag_port_reg |= JTAG_PIN_TCK;
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_HOLD);
    display_clk();
}

/*
 * No need to change this function
 * Module: dp_jtag_tms_tdi_tdo
 *      purpose: Set tms amd tdi pins to a logic level one or zero, 
 *               pulse tck and return tdi level
 * Arguments: 
 *      tms: 8 bit value containing the new state of tms
 *      tdi: 8 bit value containing the new state of tdi
 * Return value: 
 *      ret: 8 bit variable ontaining the state of tdo.
 * Valid return values: 
 *      0x80: indicating a logic level high on tdo
 *      0: indicating a logic level zero on tdo
 * Constraints: Since jtag_outp function sets all the jtag pins, jtag_port_reg is used 
 *              to modify the required jtag pins and preseve the reset.
 * 
*/
DPUCHAR dp_jtag_tms_tdi_tdo(DPUCHAR tms, DPUCHAR tdi)
{
    DPUCHAR ret = 0x80u;
    jtag_port_reg &= ~(JTAG_PIN_TMS | JTAG_PIN_TCK | JTAG_PIN_TDI);
    jtag_port_reg |= ((tms ? JTAG_PIN_TMS : 0u) | (tdi ? JTAG_PIN_TDI : 0u));
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_SETUP);
    ret = jtag_inp() ;
    jtag_port_reg |= JTAG_PIN_TCK;
    jtag_outp(jtag_port_reg);
//    cpldupd_delay(DEFAULT_TCK_HOLD);
    display_clk();
    return ret;
}

/*
 * User attention: 
 * Module: dp_delay
 *      purpose: Execute a time delay for a specified amount of time.
 * Arguments: 
 *      microseconeds: 32 bit value containing the amount of wait time in microseconds.
  * Return value: None
 * 
*/
void dp_delay(DPULONG microseconds)
{
    cpldupd_delay(microseconds);
}

#ifdef ENABLE_DISPLAY
void dp_display_text(DPCHAR *text)
{
    cpldupd_printx("%s",text);
}

void dp_display_value(DPULONG value, DPUINT descriptive)
{
    if (descriptive == HEX)
        cpldupd_printx("0x%x",value);
    else
        cpldupd_printx("%lu",value);
}

void dp_display_array(DPUCHAR *value, DPUINT bytes, DPUINT descriptive)
{
    DPUINT idx;
    for (idx=0;idx<bytes;idx++)
    {
        dp_display_value(value[idx], descriptive);
        cpldupd_printx(" ");
    }
}
#endif

int microsemi_show_ver(struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;
    exec_result = microsemi_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = microsemi_init_jtag_intf(cpldupd_dev);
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
    JtagIf_write_ENA(1);

    cpldupd_printx("-->");
    dp_read_idcode();
    dp_read_silsig();
    dp_reset();
    cpldupd_printx("\n<--\n");

    JtagIf_write_ENA(0);
    JtagIf_close();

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

int microsemi_update(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;

    cpldupd_printx("Update CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    exec_result = microsemi_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = microsemi_init_jtag_intf(cpldupd_dev);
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
    JtagIf_write_ENA(1);

    cpldupd_printx("-->");
    Action_code = DP_PROGRAM_ACTION_CODE;       //Crash at dp_exit and dp_exit_access_nvm
    //Action_code = DP_DEVICE_INFO_ACTION_CODE; //Crash at dp_exit and dp_exit_access_nvm
    //Action_code = DP_READ_USERCODE_ACTION_CODE; //OK
    image_buffer = (unsigned char *)filedata;
    exec_result = dp_top();
    cpldupd_printx("\n<--\n");

    JtagIf_write_ENA(0);
    JtagIf_close();
    
    cpldupd_printx("Clock Count=%d\n",g_clock_count); 
    if(exec_result == 0){
        cpldupd_printx("Function returned success\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
    }else{
        cpldupd_printx("Failed to update CPLD firmware\n");
        cpldupd_printx("exec_result: %d\n", exec_result);
        return -1;
    }

    return exec_result;
}

static int microsemi_init_configuration(struct CpldUpd_Device* cpldupd_dev)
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

    return 0;
}

static int microsemi_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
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

struct CPLD_Interface CPLD_MICROSEMI={

    .name           = "Microsemi",
    .update         = microsemi_update,
    .show_ver       = microsemi_show_ver,
};

