/*
I2C ADDRESS for programmed device is set in lpexpress
0x80 is default for blank device
*/

/*Reference MachXO3ProgrammingandConfigurationUsageGuide.pdf page2*/
/*
Offline mode ｡V Offline mode is a term that is applied to both non-volatile memory programming and SRAM configuration. When using offline mode programming/configuration the FPGA no longer operates in user mode. The contents of the non-volatile or SRAM configuration memory are updated, but the MachXO3L/LF does not perform your logic operations until offline mode programming/configuration is complete.

Transparent Mode (MachXO3LF) ｡V Transparent mode is used to update the Configuration Flash, and User Flash Memory while leaving the MachXO3LF in User Mode.

User Mode ｡V The MachXO3L is in user mode when configuration is complete, and the FPGA is performing the logic functions you have programmed it to perform.
*/

#include <stdlib.h>
#include <string.h>
#include "machxo3_common.h"

static int machxo3_wait_ready(void);
static int machxo3_wait_ready_timeout(unsigned int msecs);

static int machxo3_bypass(void)
{
    char tx_buf[4]={0xFF,0xFF,0xFF,0xFF};
    int ret = 0;
    ret = machxo3_cmd(tx_buf,4,NULL,0);
    return ret;
}

static int machxo3_start_transparent_mode(void)
{
    char tx_buf[3]={0x74,0x08,0x00};
    int ret = 0;
    machxo3_sys_output("- Enable Transparent Mode\n");
    ret = machxo3_cmd(tx_buf,3,NULL,0);
    return ret;
}

static int machxo3_start_offline_mode(void)
{
    char tx_buf[3]={0xC6,0x08,0x00};
    int ret = 0;
    machxo3_sys_output("- Enable Offline Mode\n");
    ret = machxo3_cmd(tx_buf,3,NULL,0);
    return ret;
}

static int machxo3_read_id_code(char *idcode)
{
    char READ_IDCODE[4]={0xE0,0x00,0x00,0x00};
    int ret=0;
    /*Check IDCODE: CMD 0xE0, TDO:0x612BC043*/
    /*Reference UsingHardenedControlFunctionsin<achXO3DevicesREferenceGuide.pdf page66*/
    machxo3_sys_output("- Read IDCODE\n");
    ret = machxo3_cmd(READ_IDCODE, 4, idcode, 4);
    return ret;
}

static int machxo3_erase_flash(int flag)
{
    /*
      flag[0]: SRAM
      flag[1]: FEATURE-ROW
      flag[2]: NVCM0/CFG
      flag[3]: NVCM1/UFM
    */
    char ERASE_FLASH[4]={0x0E,flag,0x00,0x00};
    int ret = 0;
    machxo3_sys_output("- Erase Flash ");
    if(flag & 0x1)
        machxo3_sys_output("SRAM ");
    if(flag & 0x2)
        machxo3_sys_output("FEATURE-ROW ");
    if(flag & 0x4)
        machxo3_sys_output("NVCM0/CFG ");
    if(flag & 0x8)
        machxo3_sys_output("NVCM1/UFM ");

    machxo3_sys_output("\n");
    ret = machxo3_cmd(ERASE_FLASH, 4, NULL, 0);
    machxo3_wait_ready();
    return ret;
}

static int machxo3_program_done(void)
{
    char tx_buf[4]={0x5E,0x00,0x00,0x00};
    int ret = 0;
    machxo3_sys_output("- Program Done\n");
    ret = machxo3_cmd(tx_buf,4,NULL,0);
    machxo3_wait_ready();
    machxo3_bypass();
    return ret;
}

static int machxo3_exit_program_mode(void)
{
    char tx_buf[3]={0x26,0x00,0x00};
    int ret = 0;
    machxo3_sys_output("- ISC Disabled\n");
    ret = machxo3_cmd(tx_buf,3,NULL,0);
    machxo3_bypass();
    return ret;
}

static int machxo3_refresh(void)
{
    /*Reconfigures the MachXO3 in the same fashion as asserting PROGRAMN*/
    char tx_buf[4]={0x79,0x00,0x00,0x00};
    int ret = 0;
    machxo3_sys_output("- Refresh\n");
    ret = machxo3_cmd(tx_buf,4,NULL,0);
    machxo3_sys_udelay(100000); /*1 sec*/
    machxo3_bypass();
    machxo3_sys_udelay(500000); /*5 sec*/
    return ret;
}

static int machxo3_program_cfg(char *cfg_buf, int cfg_len)
{
    char INIT_CFG_ADDR[4]={0x46,0x00,0x00,0x00};
    char WRITE_PAGE_DATA[4]={0x70,0x00,0x00,0x01};
    char tx_buf[20]={0};
    int byte_index=0;
    int ret = 0;

    machxo3_sys_output("- Program CFG\n");

    /*Init CFG Address*/
    memcpy(tx_buf, INIT_CFG_ADDR, 4);
    ret = machxo3_cmd(tx_buf, 4, NULL, 0);
    machxo3_wait_ready();

    /*Write Page Data*/
    memcpy(tx_buf, WRITE_PAGE_DATA, 4);
    for(byte_index = 0; byte_index < cfg_len; byte_index += 16)
    {
        /*Write Page Data*/
        memcpy(tx_buf+4, cfg_buf+byte_index, 16);
        ret = machxo3_cmd(tx_buf, 20, NULL, 0);
        machxo3_wait_ready();
    }

    if(byte_index % 16 != 0) /*Remained data*/
    {
        memset(tx_buf, 0, sizeof(tx_buf)); /*padding 0*/
        memcpy(tx_buf, WRITE_PAGE_DATA, 4);
        memcpy(tx_buf+4, cfg_buf+byte_index-16, byte_index%16);
        ret = machxo3_cmd(tx_buf, 20, NULL, 0);
        machxo3_wait_ready();
    }
    machxo3_sys_output("\n");
    return ret;
}

static int machxo3_program_ufm(char *ufm_buf, int ufm_len)
{
    char INIT_UFM_ADDR[4]={0x47,0x00,0x00,0x00};
    char WRITE_PAGE_DATA[4]={0x70,0x00,0x00,0x01};
    char tx_buf[20]={0};
    int byte_index=0;
    int ret = 0;

    machxo3_sys_output("- Program UFM\n");

    /*Init UFM Address*/
    memcpy(tx_buf, INIT_UFM_ADDR, 4);
    ret = machxo3_cmd(tx_buf, 4, NULL, 0);
    machxo3_wait_ready();

    /*Write Page Data*/
    memcpy(tx_buf, WRITE_PAGE_DATA, 4);
    for(byte_index = 0; byte_index < ufm_len; byte_index += 16)
    {
        /*Write Page Data*/
        memcpy(tx_buf+4, ufm_buf+byte_index, 16);
        ret = machxo3_cmd(tx_buf, 20, NULL, 0);
        machxo3_wait_ready();
    }

    if(byte_index % 16 != 0) /*Remained data*/
    {
        memset(tx_buf, 0, sizeof(tx_buf)); /*padding 0*/
        memcpy(tx_buf, WRITE_PAGE_DATA, 4);
        memcpy(tx_buf+4, ufm_buf+byte_index-16, byte_index%16);
        ret = machxo3_cmd(tx_buf, 20, NULL, 0);
        machxo3_wait_ready();
    }
    machxo3_sys_output("\n");
    return MACHXO3_SUCCESS;
}

static int machxo3_program_usercode(char *uc_buf, int uc_len)
{
    machxo3_sys_output("- Program USERCODE\n");
    machxo3_sys_output("Not implemented yet\n");
#if 0
    char PROG_USERCODE[4]={0xC2,0x00,0x00,0x00};
    char READ_USERCODE[4]={0xC0,0x00,0x00,0x00};
    char tx_buf[8]={0};
    char status=0;

    machxo3_sys_output("- Read USERCODE\n");
    memcpy(tx_buf, READ_USERCODE, 4);
    machxo3_cmd(tx_buf, 4, tx_buf+4, 4);
    machxo3_sys_output("- Program USERCODE\n");
    memcpy(tx_buf, PROG_USERCODE, 4);
    machxo3_cmd(tx_buf, 8, NULL, 0);
    machxo3_read_status(&status); /*CMD:0x3C Mask:0x3000*/
#endif
    return MACHXO3_SUCCESS;
}

/*Including USERCODE, Security*/
static int machxo3_program_fr(char *fr_buf, int fr_len)
{
    machxo3_sys_output("- Program Feature Row\n");
    machxo3_sys_output("Not implemented yet\n");
#if 0
    char INIT_FR_ADDR[4]={0x46,0x02,0x00,0x00};
    char PROG_FR[4]={0xE4,0x00,0x00,0x00};
    char READ_FR[4]={0xE7,0x00,0x00,0x00};
    char PROG_FEABIT[4]={0xF8,0x00,0x00,0x00};
    char READ_FEABIT[4]={0xFB,0x00,0x00,0x00};

    char PROG_SECURITY[4]={0xCE,0x00,0x00,0x00};

    char tx_buf[20]={0};
    char rx_buf[8]={0};
    char status=0;

    machxo3_sys_output("Program Feature Row\n");
    /*Init FR Address*/
    memcpy(tx_buf, INIT_FR_ADDR, 4);
    machxo3_cmd(tx_buf, 4, NULL, 0);
    machxo3_wait_ready();

    /*PROG and READ FR Data*/
    memcpy(tx_buf, PROG_FR, 4);
    machxo3_cmd(tx_buf, 12, NULL, 0);
    machxo3_wait_ready();
    memcpy(tx_buf, READ_FR, 4);       /*Mask 0xFF*8*/
    machxo3_cmd(tx_buf, 4, NULL, 8);

    /*PROG and READ FEABIT Data*/
    memcpy(tx_buf, PROG_FEABIT, 4);
    machxo3_cmd(tx_buf, 6, NULL, 0); /*0x0620*/
    machxo3_wait_ready();
    memcpy(tx_buf, READ_FEABIT, 4);  /*Mask 0xFFF2*/
    machxo3_cmd(tx_buf, 4, NULL, 2);
    machxo3_read_status(&status);
#endif
    return MACHXO3_SUCCESS;
}

static int machxo3_verify_cfg(char *cfg_buf, int cfg_len)
{
    char INIT_CFG_ADDR[4]={0x46,0x00,0x00,0x00};
    char READ_PAGE_DATA[4]={0x73,0x00,0x00,0x01}; /*0x73 0x00: i2c, 0x73 0x10: JTAG/SSPI*/
    char tx_buf[4]={0};
    char rx_buf[16]={0};
    int i=0,byte_index=0;
    int ret = 0;

    machxo3_sys_output("- Verify CFG\n");

    /*Init CFG Address*/
    memcpy(tx_buf, INIT_CFG_ADDR, 4);
    ret = machxo3_cmd(tx_buf, 4, NULL, 0);
    machxo3_wait_ready();

    memcpy(tx_buf, READ_PAGE_DATA, 4);
    for(byte_index = 0; byte_index < cfg_len; byte_index += 16)
    {
        /*Read Page Data*/
        ret = machxo3_cmd(tx_buf, 4, rx_buf, 16);
        machxo3_wait_ready();

        if(memcmp(rx_buf, cfg_buf+byte_index, 16) != 0)
        {
            machxo3_sys_output("rx_buf:");
            for(i=0;i<16;i++)
            {
                machxo3_sys_output_hex(rx_buf[i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\ncfg_buf:");
            for(i=0;i<16;i++)
            {
                machxo3_sys_output_hex(cfg_buf[byte_index+i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\n");
            return MACHXO3_FAIL;
        }
    }

    if(byte_index % 16 != 0) /*Remained data*/
    {
        memcpy(tx_buf, READ_PAGE_DATA, 4);
        ret = machxo3_cmd(tx_buf, 4, rx_buf, 16);
        machxo3_wait_ready();

        if(memcmp(rx_buf, cfg_buf+byte_index, byte_index%16) != 0)
        {
            machxo3_sys_output("rx_buf:");
            for(i=0;i<byte_index%16;i++)
            {
                machxo3_sys_output_hex(rx_buf[i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\ncfg_buf:");
            for(i=0;i<byte_index%16;i++)
            {
                machxo3_sys_output_hex(cfg_buf[byte_index-16+i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\n");
            return MACHXO3_FAIL;
        }
    }

    machxo3_sys_output("\n");
    return MACHXO3_SUCCESS;
}

static int machxo3_verify_ufm(char *ufm_buf, int ufm_len)
{
    char INIT_UFM_ADDR[4]={0x47,0x00,0x00,0x00};
    char READ_PAGE_DATA[4]={0x73,0x00,0x00,0x01}; /*0x73 0x00: i2c, 0x73 0x10: JTAG/SSPI*/
    char tx_buf[4]={0};
    char rx_buf[16]={0};
    int i=0,byte_index=0;
    int ret = 0;
    machxo3_sys_output("- Verify UFM\n");

    /*Init UFM Address*/
    memcpy(tx_buf, INIT_UFM_ADDR, 4);
    ret = machxo3_cmd(tx_buf, 4, NULL, 0);
    machxo3_wait_ready();

    /*Read Page Data*/
    memcpy(tx_buf, READ_PAGE_DATA, 4);
    for(byte_index = 0; byte_index < ufm_len; byte_index += 16)
    {
        ret = machxo3_cmd(tx_buf, 4, rx_buf, 16);
        machxo3_wait_ready();

        if(memcmp(rx_buf, ufm_buf+byte_index, 16) != 0)
        {
            machxo3_sys_output("\nrx_buf :");
            for(i=0;i<16;i++)
            {
                machxo3_sys_output_hex(rx_buf[i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\nufm_buf:");
            for(i=0;i<16;i++)
            {
                machxo3_sys_output_hex(ufm_buf[byte_index+i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\n");
            return MACHXO3_FAIL;
        }
    }

    if(byte_index % 16 != 0) /*Remained data*/
    {
        memcpy(tx_buf, READ_PAGE_DATA, 4);
        ret = machxo3_cmd(tx_buf, 4, rx_buf, 16);
        machxo3_wait_ready();

        if(memcmp(rx_buf, ufm_buf+byte_index, byte_index%16) != 0)
        {
            machxo3_sys_output("\nrx_buf :");
            for(i=0;i<byte_index%16;i++)
            {
                machxo3_sys_output_hex(rx_buf[i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\nufm_buf:");
            for(i=0;i<byte_index%16;i++)
            {
                machxo3_sys_output_hex(ufm_buf[byte_index-16+i]);
                machxo3_sys_output(" ");
            }
            machxo3_sys_output("\n");
            return MACHXO3_FAIL;
        }
    }

    machxo3_sys_output("\n");
    return MACHXO3_SUCCESS;
}

static int machxo3_verify_usercode(char *uc_buf, int uc_len)
{
    machxo3_sys_output("- Verify USERCODE\n");
    machxo3_sys_output("Not implemented yet\n");
#if 0
    machxo3_sys_output("- Verify USERCODE\n");
    char READ_USERCODE[4]={0xC0,0x00,0x00,0x00};
    char tx_buf[4]={0};
    char rx_buf[4]={0};
    char status=0;
    int ret = 0;
    memcpy(tx_buf, READ_USERCODE,4);
    ret = machxo3_cmd(tx_buf, 4, rx_buf, 4);
    machxo3_read_status(&status);
#endif
    return MACHXO3_SUCCESS;
}

static int machxo3_read_status(char *status)
{
    char tx_buf[4]={0x3C,0x00,0x00,0x00};
    int ret = 0;
    machxo3_sys_output("- Read Status ");
    ret = machxo3_cmd(tx_buf,4, status,1);
    machxo3_sys_output_hex(status[0]);
    machxo3_sys_output("\n");
    return ret;
}

static int machxo3_wait_ready(void)
{
    char tx_buf[4]={0xF0,0x00,0x00,0x00};
    char rx_buf[1];
    int ret = 0;
    do
    {
        ret = machxo3_cmd(tx_buf,4,rx_buf,1);
        machxo3_sys_udelay(200);
    } while((rx_buf[0] & 0x80)!=0);
    return ret;
}

static int machxo3_wait_ready_timeout(unsigned int msecs)
{
    char tx_buf[4]={0xF0,0x00,0x00,0x00};
    char rx_buf[1];
    int ret = 0;
    do
    {
        ret = machxo3_cmd(tx_buf,4,rx_buf,1);
        machxo3_sys_udelay(1000);
    } while((rx_buf[0] & 0x80)!=0 && msecs-- > 0);

    if(msecs > 0)
    {
        machxo3_sys_output("Wait ready timeout ");
        machxo3_sys_output_hex(rx_buf[0]);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }
    return MACHXO3_SUCCESS;
}

static int machxo3_get_cfg_data(char *file_buf, int file_len, char**cfg_buf, int *cfg_len)
{
    int i=0,j=0, buf_index=0, file_buf_cfg_end=0;
    int val=0;
    for(i=0, *cfg_len=0; i<file_len; i+=34, *cfg_len+=16)
    {
        if(file_buf[i+32] == 0x0d && file_buf[i+33] == 0x0a)
        {
            if(i+33+2 < file_len)
                if(file_buf[i+34] == 0x0d && file_buf[i+35] == 0x0a)
                {
                    file_buf_cfg_end = i+33;
                    *cfg_len+=16;
                    break;
                }
        }
        else
        {
            machxo3_sys_output("machxo3_get_cfg_data(): Invalid content\n");
            return MACHXO3_FAIL;
        }
    }

    if(i >= file_len)
    {
        machxo3_sys_output("machxo3_get_cfg_data():Can't get seprator\n");
        return MACHXO3_FAIL;
    }

    machxo3_sys_output("cfg len=");
    machxo3_sys_output_hex(*cfg_len);
    machxo3_sys_output("\n");
    *cfg_buf = (char *)malloc(*cfg_len);
    if(*cfg_buf == NULL)
    {
        machxo3_sys_output("machxo3_get_cfg_data():malloc failed\n");
        return MACHXO3_FAIL;
    }

    for(i=0;i<file_buf_cfg_end;i+=34)
    {
        for(j=0;j<16;j++)
        {
            val = ascii_to_hex(file_buf[i+j*2]);
            if(val != -1)
                (*cfg_buf)[buf_index] = (val<<4);
            else
            {
                machxo3_sys_output("machxo3_get_cfg_data(): Invalid hex ");
                machxo3_sys_output_hex(val);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(file_buf[i+j*2]);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(i);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(j);
                machxo3_sys_output("\n");
                return MACHXO3_FAIL;
            }
            val = ascii_to_hex(file_buf[i+j*2+1]);
            if(val != -1)
                (*cfg_buf)[buf_index] |= val;
            else
            {
                machxo3_sys_output("machxo3_get_cfg_data(): Invalid hex");
                machxo3_sys_output_hex(val);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(file_buf[i+j*2+1]);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(i);
                machxo3_sys_output(" ");
                machxo3_sys_output_hex(j);
                machxo3_sys_output("\n");
                return MACHXO3_FAIL;
            }
            buf_index++;
        }
    }

    machxo3_sys_output("cfg_buf:\n");
    for(i=0;i<32;i++)
    {
        machxo3_sys_output_hex((*cfg_buf)[i]);
        machxo3_sys_output(" ");
        if(i % 0x10 == 0xF)
            machxo3_sys_output("\n");
    }

    return MACHXO3_SUCCESS;
}

static int machxo3_get_ufm_data(char *file_buf, int file_len, char**ufm_buf, int *ufm_len)
{
    int i=0,j=0, buf_index=0, file_buf_cfg_end=0;
    int val=0;
    for(i=0; i<file_len; i+=34)
    {
        if(file_buf[i+32] == 0x0d && file_buf[i+33] == 0x0a)
        {
            if(i+33+2 < file_len)
                if(file_buf[i+34] == 0x0d && file_buf[i+35] == 0x0a)
                {
                    file_buf_cfg_end = i+36;
                    break;
                }
        }
        else
        {
            machxo3_sys_output("machxo3_get_ufm_data(): Invalid content\n");
            return MACHXO3_FAIL;
        }
    }

    if(i >= file_len)
    {
        machxo3_sys_output("machxo3_get_ufm_data():Can't get seprator\n");
        return MACHXO3_FAIL;
    }

    for(i=file_buf_cfg_end, *ufm_len=0; i<file_len; i+=34, *ufm_len+=16)
    {
        if(file_buf[i+32] == 0x0d && file_buf[i+33] == 0x0a)
        {
            if(i+33+2 < file_len)
                if(file_buf[i+34] == 0x0d && file_buf[i+35] == 0x0a)
                {
                    break;
                }
        }
        else
        {
            machxo3_sys_output("machxo3_get_ufm_data(): Invalid content\n");
            return MACHXO3_FAIL;
        }
    }

    machxo3_sys_output("ufm len=");
    machxo3_sys_output_hex(*ufm_len);
    machxo3_sys_output("\n");
    *ufm_buf = (char *)malloc(*ufm_len);
    if(*ufm_buf == NULL)
    {
        machxo3_sys_output("machxo3_get_ufm_data():malloc failed\n");
        return MACHXO3_FAIL;
    }

    for(i=file_buf_cfg_end;i<file_len;i+=34)
    {
        for(j=0;j<16;j++)
        {
            val = ascii_to_hex(file_buf[i+j*2]);
            if(val != -1)
                (*ufm_buf)[buf_index] = (val<<4);
            else
            {
                machxo3_sys_output("machxo3_get_ufm_data(): Invalid hex\n");
                return MACHXO3_FAIL;
            }

            val = ascii_to_hex(file_buf[i+j*2+1]);
            if(val != -1)
               (*ufm_buf)[buf_index] |= val;
            else
            {
                machxo3_sys_output("machxo3_get_ufm_data(): Invalid hex\n");
                return MACHXO3_FAIL;
            }
            buf_index++;
        }
    }

    machxo3_sys_output("ufm_buf:\n");
    for(i=0;i<32;i++)
    {
        machxo3_sys_output_hex((*ufm_buf)[i]);
        machxo3_sys_output(" ");
        if(i % 0x10 == 0xF)
            machxo3_sys_output("\n");
    }
    return MACHXO3_SUCCESS;
}

int machxo3_flow(char *file_buf, int file_len, struct machxo3_options *options)
{
    char *cfg_buf, *ufm_buf;
    int cfg_len, ufm_len;
    char idcode[5]={0}; /*5 for \0*/
    char status=0;

    if(file_buf == NULL || file_len <= 0 || options == NULL)
    {
        return MACHXO3_INVARG;
    }

    /*Parse file_buf*/
    if(machxo3_get_cfg_data(file_buf, file_len, &cfg_buf, &cfg_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_get_ufm_data(file_buf, file_len, &ufm_buf, &ufm_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    //if(machxo3_get_fr_data(file_buf, file_len, &fr_buf, &fr_len) != MACHXO3_SUCCESS)
    //    goto fail_exit;

    /*Check IDCODE: CMD 0xE0, TDO:0xE12BC043*/
    if(machxo3_read_id_code(idcode) != MACHXO3_SUCCESS)
        goto fail_exit;

    machxo3_sys_output("IDCODE: ");
    machxo3_sys_output_hex(idcode[0]);
    machxo3_sys_output_hex(idcode[1]);
    machxo3_sys_output_hex(idcode[2]);
    machxo3_sys_output_hex(idcode[3]);
    machxo3_sys_output("\n");

    if(options->idcode_valid)
    {
        if(((idcode[0]<<24) | (idcode[1]<<16) | (idcode[2]<<8) | idcode[3]) != options->idcode)
        {
            machxo3_sys_output("Expect: ");
            machxo3_sys_output_hex((options->idcode>>24)&0xFF);
            machxo3_sys_output_hex((options->idcode>>16)&0xFF);
            machxo3_sys_output_hex((options->idcode>>8)&0xFF);
            machxo3_sys_output_hex((options->idcode>>0)&0xFF);
            machxo3_sys_output("\nIDCODE Mismatch");
            machxo3_sys_output("\n");
            goto fail_exit;
        }
    }

    /*Check Key Protection fuses: CMD:0x3C Mask:0x10000*/
    if(machxo3_read_status(&status) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Enable XPROGRAM Mode*/
    if(machxo3_start_transparent_mode() != MACHXO3_SUCCESS)
        goto fail_exit;
    //or
    /*Enable PROGRAM Mode*/
    //program_bscan(552); /*552 bits*/
    //machxo3_start_offline_mode(0x00);
    //machxo3_erase_flash(0x01);
    //machxo3_bypass();
    //machxo3_start_offline_mode(0x08);

    /*Check OTP fuses: CMD:0x3C Mask:0x24040*/
    if(machxo3_read_status(&status) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Erase Flash*/
    if(machxo3_erase_flash(0x0C) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Read status: CMD:0x3C Mask:0x3000*/
    if(machxo3_read_status(&status) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_program_cfg(cfg_buf, cfg_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_program_ufm(ufm_buf, ufm_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Not available*/
    //if(machxo3_program_usercode(NULL, 0) != MACHXO3_SUCCESS)
    //    goto fail_exit;

    if(machxo3_verify_cfg(cfg_buf, cfg_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_verify_ufm(ufm_buf, ufm_len) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Not available*/
    //if(machxo3_verify_usercode(NULL, 0) != MACHXO3_SUCCESS)
    //    goto fail_exit;

    /*Not available*/
    //if(machxo3_program_fr(fr_buf, fr_len) != MACHXO3_SUCCESS)
    //    goto fail_exit;

    if(machxo3_read_status(&status) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_program_done() != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_exit_program_mode() != MACHXO3_SUCCESS)
        goto fail_exit;

    if(options->auto_refresh == 1)
    {
        /* Refresh require enable transFR in feature row
         * And also hitless to mask all output pin
         */
        if(machxo3_refresh() != MACHXO3_SUCCESS) 
            goto fail_exit;
    }
    //or
    //if(machxo3_read_status(&status) != MACHXO3_SUCCESS) /*Verify SRAM DONE: CMD:0x3C, MASK:0x2100*/
    //        goto fail_exit;

    if(cfg_buf)
        free(cfg_buf);
    if(ufm_buf)
        free(ufm_buf);
    return MACHXO3_SUCCESS;

fail_exit:
    if(cfg_buf)
        free(cfg_buf);
    if(ufm_buf)
        free(ufm_buf);
    return MACHXO3_FAIL;
}

