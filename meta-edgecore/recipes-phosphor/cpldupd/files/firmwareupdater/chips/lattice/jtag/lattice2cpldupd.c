/**--------------------------------
* LAttice interface, for ivm_core.c
* ---------------------------------
* unsigned char readPort();
* void writePort( unsigned char pins, unsigned char value );
* void sclock();
* void ispVMDelay( unsigned short int a_usMicroSecondDelay );
*
* const unsigned char g_ucPinTDI;
* const unsigned char g_ucPinTCK;
* const unsigned char g_ucPinTMS;
* const unsigned char g_ucPinENABLE;
* const unsigned char g_ucPinTRST;
* const unsigned char g_ucPinTDO;
*
* void vme_out_char(unsigned char charOut);
* void vme_out_hex(unsigned char hexOut);
* void vme_out_string(char *stringOut);
*
* unsigned char GetByte(); //array operation
* void ispVMMemManager( signed char types, unsigned short size );
* void ispVMFreeMem(void);
*
* const char * const g_szSupportedVersions[] = { "__VME2.0", "__VME3.0", "____12.0", "____12.1", 0 };
* unsigned short g_usPreviousSize = 0;
* unsigned short g_usExpectedCRC = 0;
*--------------------------------------------------------------
**/

#include "./ispvme/vmopcode.h"
#include "cpldupd_device.h"
#include "cpldupd_jtag.h"

#define DEFAULT_TCK_SETUP 1
#define DEFAULT_TCK_HOLD 1
#define DEFAULT_CLK_COUNT 0

static unsigned int g_clock_count=0;

const char * const g_szSupportedVersions[] = { "__VME2.0", "__VME3.0", "____12.0", "____12.1", 0 };
unsigned short g_usPreviousSize = 0;
unsigned short g_usExpectedCRC = 0;

static void (*JtagIf_write_TCK)(int value)=NULL;
static void (*JtagIf_write_TMS)(int value)=NULL;
static void (*JtagIf_write_TDI)(int value)=NULL;
static void (*JtagIf_write_TRST)(int value)=NULL;
static void (*JtagIf_write_ENA)(int value)=NULL;
static int  (*JtagIf_read_TDO)(void)=NULL;
static int  (*JtagIf_open)(void)=NULL;
static int  (*JtagIf_close)(void)=NULL;
static int  lattice_init_configuration(struct CpldUpd_Device* cpldupd_dev);
static int  lattice_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev);

/* Configurable variable */
static int  config_tck_setup=DEFAULT_TCK_SETUP;
static int  config_tck_hold=DEFAULT_TCK_HOLD;
static int  config_clk_count=DEFAULT_CLK_COUNT;

enum {
    JTAG_PIN_TDI=0,
    JTAG_PIN_TCK,
    JTAG_PIN_TMS,
    JTAG_PIN_ENA,
    JTAG_PIN_TRST,
    JTAG_PIN_TDO,
};

const unsigned char g_ucPinTDI = JTAG_PIN_TDI;
const unsigned char g_ucPinTCK = JTAG_PIN_TCK;
const unsigned char g_ucPinTMS = JTAG_PIN_TMS;
const unsigned char g_ucPinENABLE = JTAG_PIN_ENA;
const unsigned char g_ucPinTRST = JTAG_PIN_TRST;
const unsigned char g_ucPinTDO = JTAG_PIN_TDO;

unsigned char readPort()
{
    return (*JtagIf_read_TDO)();
}

void writePort( unsigned char pins, unsigned char value )
{
    /*value = 0 or 1 only*/
    switch (pins)
    {
    case JTAG_PIN_TCK:
        JtagIf_write_TCK(value);
        break;
    case JTAG_PIN_TMS:
        JtagIf_write_TMS(value);
        break;
    case JTAG_PIN_TDI:
        JtagIf_write_TDI(value);
        break;
    case JTAG_PIN_TRST:
        JtagIf_write_TRST(value);
        break;
    case JTAG_PIN_ENA:
        JtagIf_write_ENA(value);
        break;
    default:
        break;
    }
}

void sclock()
{
    static int last_state=0;

    unsigned short usIdleIndex = 0;
    writePort( g_ucPinTCK, 0x01 );
    for ( usIdleIndex = 0; usIdleIndex < config_tck_setup; usIdleIndex++ ) {
        cpldupd_delay(1);
    }

    writePort( g_ucPinTCK, 0x00 );
    for ( usIdleIndex = 0; usIdleIndex < config_tck_hold; usIdleIndex++ ) {
        cpldupd_delay(1);
    }

    g_clock_count++;
    cpldupd_show_progress(g_clock_count, config_clk_count, 500);
}

void ispVMDelay( unsigned short int a_usMicroSecondDelay )    /*timing*/
{
    if(a_usMicroSecondDelay & 0x8000)        /*millisecond delay*/
        cpldupd_delay((a_usMicroSecondDelay & (~0x8000))*1000);
    else
        cpldupd_delay(a_usMicroSecondDelay); /*microsecond delay*/
}

void vme_out_char(unsigned char charOut)        /*display*/
{
    cpldupd_printx("%c",charOut);
}
void vme_out_hex(unsigned char hexOut)          /*display*/
{
    cpldupd_printx("%x",hexOut);
}
void vme_out_string(char *stringOut)            /*display*/
{
    if(stringOut)
    cpldupd_printx("%s",stringOut);
}

/***************************************************************
*
* File operation function
*
***************************************************************/

static char *p_data_array = NULL;
static int data_array_length = NULL;
static int array_index=0;
static int eof_flag=0;
static void set_data_array(char *filedata,int size)
{
    p_data_array = filedata;
    data_array_length = size;
    array_index = 0;
    eof_flag=0;
    return ;
}

static char getbyte_from_array(void)
{
    if(array_index == data_array_length)
    {
        eof_flag=1;
        return 0xFF;
    }
    else
    {
        return (p_data_array[array_index++] & 0xff);
    }
}

static int is_eof(void)
{
    return eof_flag;
}


/***************************************************************
*
* External variables and functions declared in ivm_core.c module.
*
***************************************************************/
extern signed char ispVMCode();
extern void ispVMCalculateCRC32( unsigned char a_ucData );
extern void ispVMStart();
extern void ispVMEnd();
extern unsigned short g_usCalculatedCRC;
extern unsigned short g_usDataType;
extern unsigned char * g_pucOutMaskData,
                     * g_pucInData,
                     * g_pucOutData,
                     * g_pucHIRData,
                     * g_pucTIRData,
                     * g_pucHDRData,
                     * g_pucTDRData,
                     * g_pucOutDMaskData,
                     * g_pucIntelBuffer;
extern unsigned char * g_pucHeapMemory;
extern unsigned short g_iHeapCounter;
extern unsigned short g_iHEAPSize;
extern unsigned short g_usIntelDataIndex;
extern unsigned short g_usIntelBufferSize;
extern LVDSPair * g_pLVDSList;
//08/28/08 NN Added Calculate checksum support.
extern unsigned long g_usChecksum;
extern unsigned int g_uiChecksumIndex;

unsigned char GetByte()
{
    unsigned char ucData = 0;

    if (is_eof())
    {
        return 0xFF;
    }

    if ( g_usDataType & HEAP_IN ) {

        /***************************************************************
        *
        * Get data from repeat buffer.
        *
        ***************************************************************/

        if ( g_iHeapCounter > g_iHEAPSize ) {

            /***************************************************************
            *
            * Data over-run.
            *
            ***************************************************************/

            return 0xFF;
        }

        ucData = g_pucHeapMemory[ g_iHeapCounter++ ];
    }
    else if ( g_usDataType & LHEAP_IN ) {

        /***************************************************************
        *
        * Get data from intel buffer.
        *
        ***************************************************************/

        if ( g_usIntelDataIndex >= g_usIntelBufferSize ) {

            /***************************************************************
            *
            * Data over-run.
            *
            ***************************************************************/

            return 0xFF;
        }

        ucData = g_pucIntelBuffer[ g_usIntelDataIndex++ ];
    }
    else {

        /***************************************************************
        *
        * Get data from file.
        *
        ***************************************************************/

        ucData = (unsigned char)getbyte_from_array();

        /***************************************************************
        *
        * Calculate the 32-bit CRC if the expected CRC exist.
        *
        ***************************************************************/
        if( g_usExpectedCRC != 0)
        {
            ispVMCalculateCRC32(ucData);
        }
    }

    return ( ucData );
}

void ispVMMemManager( signed char cTarget, unsigned short usSize )    /*memory management*/
{
    int i=0;
    switch ( cTarget ) {
    case XTDI:
    case TDI:
        if ( g_pucInData != NULL ) {
            if ( g_usPreviousSize == usSize ) {/*memory exist*/
                break;
            }
            else {
                cpldupd_free( g_pucInData );
                g_pucInData = NULL;
            }
        }
        g_pucInData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        g_usPreviousSize = usSize;
    case XTDO:
    case TDO:
        if ( g_pucOutData!= NULL ) {
            if ( g_usPreviousSize == usSize ) { /*already exist*/
                break;
            }
            else {
                cpldupd_free( g_pucOutData );
                g_pucOutData = NULL;
            }
        }
        g_pucOutData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        g_usPreviousSize = usSize;
        break;
    case MASK:
        if ( g_pucOutMaskData != NULL ) {
            if ( g_usPreviousSize == usSize ) {/*already allocated*/
                break;
            }
            else {
                cpldupd_free( g_pucOutMaskData );
                g_pucOutMaskData = NULL;
            }
        }
        g_pucOutMaskData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        g_usPreviousSize = usSize;
        break;
    case HIR:
        if ( g_pucHIRData != NULL ) {
            cpldupd_free( g_pucHIRData );
            g_pucHIRData = NULL;
        }
        g_pucHIRData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        break;
    case TIR:
        if ( g_pucTIRData != NULL ) {
            cpldupd_free( g_pucTIRData );
            g_pucTIRData = NULL;
        }
        g_pucTIRData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        break;

    case HDR:
        if ( g_pucHDRData != NULL ) {
            cpldupd_free( g_pucHDRData );
            g_pucHDRData = NULL;
        }
        g_pucHDRData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        break;
    case TDR:
        if ( g_pucTDRData != NULL ) {
            cpldupd_free( g_pucTDRData );
            g_pucTDRData = NULL;
        }
        g_pucTDRData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        break;
    case HEAP:
        if ( g_pucHeapMemory != NULL ) {
            cpldupd_free( g_pucHeapMemory );
            g_pucHeapMemory = NULL;
        }
        g_pucHeapMemory = ( unsigned char * ) cpldupd_malloc( usSize + 2 );
        break;
    case DMASK:
        if ( g_pucOutDMaskData != NULL ) {
            if ( g_usPreviousSize == usSize ) { /*already allocated*/
                break;
            }
            else {
                cpldupd_free( g_pucOutDMaskData );
                g_pucOutDMaskData = NULL;
            }
        }
        g_pucOutDMaskData = ( unsigned char * ) cpldupd_malloc( usSize / 8 + 2 );
        g_usPreviousSize = usSize;
        break;
    case LHEAP:
        if ( g_pucIntelBuffer != NULL ) {
            cpldupd_free( g_pucIntelBuffer );
            g_pucIntelBuffer = NULL;
        }
        g_pucIntelBuffer = ( unsigned char * ) cpldupd_malloc( usSize + 2 );
        break;
    case LVDS:
        if ( g_pLVDSList != NULL ) {
            cpldupd_free( g_pLVDSList );
            g_pLVDSList = NULL;
        }
        g_pLVDSList = ( LVDSPair * ) cpldupd_malloc( usSize * sizeof( LVDSPair ) );
        for(i=0;i<usSize;i++)
            ((char*)g_pLVDSList)[i]=0;
        break;
    default:
        return;
    }
}

void ispVMFreeMem(void)
{
        if ( g_pucHeapMemory != NULL ) {
                cpldupd_free( g_pucHeapMemory );
                g_pucHeapMemory = NULL;
        }

        if ( g_pucOutMaskData != NULL ) {
                cpldupd_free( g_pucOutMaskData );
                g_pucOutMaskData = NULL;
        }

        if ( g_pucInData != NULL ) {
                cpldupd_free( g_pucInData );
                g_pucInData = NULL;
        }

        if ( g_pucOutData != NULL ) {
                cpldupd_free( g_pucOutData );
                g_pucOutData = NULL;
        }

        if ( g_pucHIRData != NULL ) {
                cpldupd_free( g_pucHIRData );
                g_pucHIRData = NULL;
        }

        if ( g_pucTIRData != NULL ) {
                cpldupd_free( g_pucTIRData );
                g_pucTIRData = NULL;
        }

        if ( g_pucHDRData != NULL ) {
                cpldupd_free( g_pucHDRData );
                g_pucHDRData = NULL;
        }

        if ( g_pucTDRData != NULL ) {
                cpldupd_free( g_pucTDRData );
                g_pucTDRData = NULL;
        }

        if ( g_pucOutDMaskData != NULL ) {
                cpldupd_free( g_pucOutDMaskData );
                g_pucOutDMaskData = NULL;
        }

        if ( g_pucIntelBuffer != NULL ) {
                cpldupd_free( g_pucIntelBuffer );
                g_pucIntelBuffer = NULL;
        }

        if ( g_pLVDSList != NULL ) {
                cpldupd_free( g_pLVDSList );
                g_pLVDSList = NULL;
        }
}

int ispVMUpdate(char *filedata,int size)
{
    char szFileVersion[9];
    int cRetCode        = 0;  /*ispVMCode return signed char*/
    int cIndex          = 0;
    int cVersionIndex   = 0;
    unsigned char ucReadByte     = 0;

    /***************************************************************
    *
    * Global variables initialization.
    *
    * 09/11/07 NN Added
    ***************************************************************/
    g_pucHeapMemory     = NULL;
    g_iHeapCounter      = 0;
    g_iHEAPSize         = 0;
    g_usIntelDataIndex  = 0;
    g_usIntelBufferSize = 0;
    g_usPreviousSize    = 0;

    /***************************************************************
    *
    * Open a file pointer to the VME file.
    *
    ***************************************************************/

    set_data_array(filedata, size);

    g_usCalculatedCRC = 0;
    g_usExpectedCRC   = 0;
    ucReadByte = GetByte();

    switch( ucReadByte ) {
    case FILE_CRC:

        /***************************************************************
        *
        * Read and store the expected CRC to do the comparison at the end.
        * Only versions 3.0 and higher support CRC protection.
        *
        ***************************************************************/

        g_usExpectedCRC = (unsigned short)(getbyte_from_array() & 0xFF); 
        g_usExpectedCRC <<= 8;
        g_usExpectedCRC |= (unsigned short)(getbyte_from_array() & 0xFF);


        /***************************************************************
        *
        * Read and store the version of the VME file.
        *
        ***************************************************************/

        for ( cIndex = 0; cIndex < 8; cIndex++ ) {
            szFileVersion[ cIndex ] = GetByte();
        }

        break;
    default:

        /***************************************************************
        *
        * Read and store the version of the VME file.  Must be version 2.0.
        *
        ***************************************************************/

        szFileVersion[ 0 ] = ucReadByte;
        for ( cIndex = 1; cIndex < 8; cIndex++ ) {
            szFileVersion[ cIndex ] = GetByte();
        }

        break;
    }

    /***************************************************************
    *
    * Compare the VME file version against the supported version.
    *
    ***************************************************************/

    for ( cVersionIndex = 0; g_szSupportedVersions[ cVersionIndex ] != 0; cVersionIndex++ ) {
        for ( cIndex = 0; cIndex < 8; cIndex++ ) {
            if ( szFileVersion[ cIndex ] != g_szSupportedVersions[ cVersionIndex ][ cIndex ] ) {
                cRetCode = VME_VERSION_FAILURE;
                break;
            }
            cRetCode = 0;
        }

        if ( cRetCode == 0 ) {

            /***************************************************************
            *
            * Found matching version, break.
            *
            ***************************************************************/

            break;
        }
    }

    if ( cRetCode < 0 ) {

        /***************************************************************
        *
        * VME file version failed to match the supported versions.
        *
        ***************************************************************/

        set_data_array(NULL, 0);
        return VME_VERSION_FAILURE;
    }

    /***************************************************************
    *
    * Enable the JTAG port to communicate with the device.
    * Set the JTAG state machine to the Test-Logic/Reset State.
    *
    ***************************************************************/

    ispVMStart();

    /***************************************************************
    *
    * Process the VME file.
    *
    ***************************************************************/

    cRetCode = ispVMCode();
    /***************************************************************
    *
    * Set the JTAG State Machine to Test-Logic/Reset state then disable
    * the communication with the JTAG port.
    *
    ***************************************************************/

    ispVMEnd();

    set_data_array(NULL, 0);

    ispVMFreeMem();

    /***************************************************************
    *
    * Compare the expected CRC versus the calculated CRC.
    *
    ***************************************************************/

    cpldupd_printx( "\nExpected CRC:   0x%.4X\n", g_usExpectedCRC );
    cpldupd_printx( "Calculated CRC: 0x%.4X\n", g_usCalculatedCRC );
    cpldupd_printx( "Return: 0x%08X\n", (int)cRetCode );
    if ( cRetCode == 0 && g_usExpectedCRC != 0 && ( g_usExpectedCRC != g_usCalculatedCRC ) ) {
        return VME_CRC_FAILURE;
    }

    return cRetCode;
}

/*************************************
* Cpldupd interface,
* ************************************
* input file data array
* input file data array size
* input cpldupd_device structure
* output 0=PASS
*************************************/

int lattice_update(char *filedata, int filesize, struct CpldUpd_Device* cpldupd_dev)
{
    int exec_result=0;

    cpldupd_printx("Update CPLD code from memory buffer %08p, filesize=0x%X\n", filedata, filesize);

    exec_result = lattice_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = lattice_init_jtag_intf(cpldupd_dev);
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

    cpldupd_printx("-->\n");
    exec_result = ispVMUpdate(filedata, filesize);
    cpldupd_printx("<--\n");

    JtagIf_write_ENA(0);
    JtagIf_close();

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

static int lattice_init_configuration(struct CpldUpd_Device* cpldupd_dev)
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

static int lattice_init_jtag_intf(struct CpldUpd_Device* cpldupd_dev)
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

/* Reference UsingHardenedControlFunctionsinMachXO3DevicesReferenceGuide.pdf */
struct idcode_data_s lattice_xo3_idcode_data = {
    .ir_length = 8,
    .idcode_cmd = 0xE0,
    .idcode_table = (struct idcode_table_s[]){
        {"MachXO3L-640E-MG121"   ,0xC12B2043},
        {"MachXO3L-1300E"        ,0x412B2043},
        {"MachXO3L-1300C"        ,0xC12BB043},
        {"MachXO3L-1300E-MG256"  ,0xC12B3043},
        {"MachXO3L-2100E"        ,0x412B3043},
        {"MachXO3L-2100C"        ,0x412BB043},
        {"MachXO3L-2100E-MG324"  ,0xC12B4043},
        {"MachXO3L-2100C-BG324"  ,0xC12BC043},
        {"MachXO3L-4300E"        ,0x412B4043},
        {"MachXO3L-4300C"        ,0x412BC043},
        {"MachXO3L-4300C-BG400"  ,0xC12BD043},
        {"MachXO3L-6900E"        ,0x412B5043},
        {"MachXO3L-6900C"        ,0x412BD043},
        {"MachXO3L-9400E"        ,0x412B6043},
        {"MachXO3L-9400C"        ,0x412BE043},
        {"MachXO3LF-640E-MG121"  ,0xE12B2043},
        {"MachXO3LF-1300E"       ,0x612B2043},
        {"MachXO3LF-1300C"       ,0xE12BB043},
        {"MachXO3LF-1300E-MG256" ,0xE12B3043},
        {"MachXO3LF-2100E"       ,0x612B3043},
        {"MachXO3LF-2100C"       ,0x612BB043},
        {"MachXO3LF-2100E-MG324" ,0xE12B4043},
        {"MachXO3LF-2100C-BG324" ,0xE12BC043},
        {"MachXO3LF-4300E"       ,0x612B4043},
        {"MachXO3LF-4300C"       ,0x612BC043},
        {"MachXO3LF-4300C-BG400" ,0xE12BD043},
        {"MachXO3LF-6900E"       ,0x612B5043},
        {"MachXO3LF-6900C"       ,0x612BD043},
        {"MachXO3LF-9400E"       ,0x612B6043},
        {"MachXO3LF-9400C"       ,0x612BE043},
        {NULL                    ,0},
        },
};

int lattice_display_idcode(int idcode)
{
    struct idcode_table_s *pt = lattice_xo3_idcode_data.idcode_table;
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

int lattice_scan(struct CpldUpd_Device* cpldupd_dev)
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
    exec_result = lattice_init_configuration(cpldupd_dev);
    if( exec_result != 0 )
    {
        cpldupd_printx("Failed to init configuration! %d\n", exec_result);
        return -1;
    }

    exec_result = lattice_init_jtag_intf(cpldupd_dev);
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

    num_dev = jtag_scan_num_dev(jtag_intf);
    if(num_dev <= 0)
    {
        cpldupd_printx("Can't scan number of devices, please check jtag path and signal\n");
        return -1;
    }
    else
        cpldupd_printx("Detect %d devices\n", num_dev);

    idcode_cmd = lattice_xo3_idcode_data.idcode_cmd;
    ir_length  = lattice_xo3_idcode_data.ir_length;
    for(i=0;i<num_dev;i++)
    {
        pre_ir = MAX_IR_LEN;
        post_ir = i*lattice_xo3_idcode_data.ir_length;
        pre_dr = num_dev-1-i;
        post_dr = 0;
        ret = jtag_get_idcode_from_cmd(jtag_intf, idcode_cmd, ir_length, pre_ir, post_ir, pre_dr, post_dr, &idcode);
        cpldupd_printx("#%d ",i);
        if(ret == 0)
        {
            lattice_display_idcode(idcode);
        }
        else
            cpldupd_printx("Get ID failed\n");
    }

    JtagIf_close();
    return 0;
}

struct CPLD_Interface CPLD_LATTICE={

    .name           = "Lattice",
    .update         = lattice_update,
    .scan           = lattice_scan,
};

