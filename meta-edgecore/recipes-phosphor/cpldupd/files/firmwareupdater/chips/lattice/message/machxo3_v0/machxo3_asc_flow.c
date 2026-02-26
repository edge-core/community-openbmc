/*Reference Lattice ASC Prog Spec_Rev1.1.pdf*/
#include <stdlib.h>
#include <string.h>
#include "machxo3_asc.h"

#define CRC16_POLY    0x8005 /*CRC-16-IBM or CRC16-MODBUS*/
#define CRC16_INIT    0xFFFF /*Initial value*/
#define CRC16_REFLIN  0      /*Input reflected, 1: bit0 is treated as msb*/
#define CRC16_REFLOUT 0      /*Result reflected, 1: final CRC is reflected before being returned*/
#define CRC16_FIN_XOR 0xFFFF /*Final xor value, xored to final CRC value before being returned, after REFLOUT step*/
#define CRC16_CHECK   0x5118 /*Result for "123456789" or 0x31 0x32 0x33 ... 0x39*/
static int machxo3_asc_crc(unsigned short *crc, char data)
{
    int i=0;
    /*Calculate 8 bits data at a time*/
    for(i=0;i<8;i++)
    {
        if(((data & 0x80) != 0) ^ ((*crc & 0x8000) != 0))
        {
            *crc = ((*crc)<<1) ^ CRC16_POLY;
        }
        else
        {
            *crc = (*crc)<<1;
        }
        data=data<<1;
    }

    return 0;
}

static int machxo3_asc_i2c_0x02(void)
{
    /*there is no actual 0x2 command in lattice asc prog spec_rev1.1.pdf*/
    char tx_buf[1]={0x2};
    int ret = 0;
    machxo3_debug("- ASC I2C 0x02 Command\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

/*
 * ASC_READSTAT_USERMODE_BAR = status[0].bit6 1=prog mode, 0=not prog mode
 * ASC_READSTAT_ERASE        = status[0].bit0 0->1=erase start, 1->0=erase done
 * ASC_READSTAT_PROGRAM      = status[1].bit7 0->1=program start, 1->0=program done
 *
 * Note:
 * Document shows USERMODE_BAR is (5th bit from LSB in 1st byte), but it should be 7th bit
 * Document shows ERASE is (1st bit from LSB in 1st byte)
 * Document shows PROGRAM is (7th bit from LSB in 2nd byte), but it should be 8th bit
 */
#define ASC_READSTAT_USERMODE_BAR_MASK 0x0040
#define ASC_READSTAT_ERASE_MASK        0x0001
#define ASC_READSTAT_PROGRAM_MASK      0x8000
static int machxo3_asc_i2c_rdstatus(int *status)
{
    char tx_buf[1]={0x3};
    char rx_buf[2]={0};
    int ret = 0;
    machxo3_debug("- ASC I2C Read Status: ");
    ret = machxo3_cmd(tx_buf,1,rx_buf,2);
    *status = rx_buf[1] << 8 | rx_buf[0];
    machxo3_debug_hex(rx_buf[0]);
    machxo3_debug(" ");
    machxo3_debug_hex(rx_buf[1]);
    machxo3_debug("\n");
    return ret;
}

static int machxo3_asc_i2c_enprog(void)
{
    char tx_buf[3]={0x04, 0x3D, 0xE5}; /*PROG mode key code: 0x3D 0xE5*/
    int ret = 0;
    machxo3_debug("- ASC I2C Enable Program Mode\n");
    ret = machxo3_cmd(tx_buf,3,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_erasei2csa(void)
{
    char tx_buf[1]={0x11};
    int ret = 0;
    machxo3_debug("- ASC I2C Erase I2C Slave Address\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    /*
      Lattice ASC Prog Spec_Rev1.1.pdf page10
      Require > 32000ns delay
      for changing address from optional I2C slave address to
      default EEPROM I2C slave address
    */
    machxo3_sys_udelay(32+3);
    return ret;
}

static int machxo3_asc_i2c_writei2csa(char i2c_addr)
{
    char tx_buf[2]={0x12, i2c_addr};
    int ret = 0;
    machxo3_debug("- ASC I2C Write I2C Slave Address\n");
    ret = machxo3_cmd(tx_buf,2,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_becfg(void)
{
    char tx_buf[1]={0x21};
    int ret = 0;
    machxo3_debug("- ASC I2C Erase CFG Array and DONE bit\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_progi2csa(void)
{
    char tx_buf[2]={0x14};
    int ret = 0;
    machxo3_debug("- ASC I2C Program I2C Slave Address and Done Bit\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

/*Done bit is bit[7]*/
/*Slave Address is bit[6:3]*/
static int machxo3_asc_i2c_veri2csa(char *i2c_addr)
{
    char tx_buf[1]={0x15};
    int ret = 0;
    machxo3_debug("- ASC I2C Read I2C Slave Address\n");
    ret = machxo3_cmd(tx_buf,1,i2c_addr,1);
    return ret;
}

static int machxo3_asc_i2c_writecfg(char* databuf,int length)
{
    char tx_buf[9]={0x22, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    int ret = 0;
    memcpy(&tx_buf[1], databuf, length);
    machxo3_debug("- ASC I2C Write CFG DATA register\n");
    ret = machxo3_cmd(tx_buf,9,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_progcfg(char offset)
{
    char tx_buf[2]={0x24, offset};
    int ret = 0;
    machxo3_debug("- ASC I2C Program selected row to CFG Array\n");
    ret = machxo3_cmd(tx_buf,2,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_vercfg(char offset, char* read_buf)
{
    char tx_buf[2]={0x25, offset};
    int ret = 0;
    machxo3_debug("- ASC I2C Read selected row of CFG Array\n");
    ret = machxo3_cmd(tx_buf,2,read_buf,8);
    return ret;
}

static int machxo3_asc_i2c_progdone(void)
{
    char tx_buf[1]={0x27};
    int ret = 0;
    machxo3_debug("- ASC I2C Program Done\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_usermode(void)
{
    char tx_buf[1]={0x05};
    int ret = 0;
    machxo3_debug("- ASC I2C Enable User Mode\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

static int machxo3_asc_i2c_0x28(void)
{
    /*there is no actual 0x28 command in lattice asc prog spec_rev1.1.pdf*/
    char tx_buf[1]={0x28};
    int ret = 0;
    machxo3_debug("- ASC I2C 0x28 Command\n");
    ret = machxo3_cmd(tx_buf,1,NULL,0);
    return ret;
}

static int machxo3_asc_wait_status_timeout(unsigned int msecs, int mask, int value)
{
    int status = 0;

    if(machxo3_asc_i2c_rdstatus(&status) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    while(((!!(status & mask)) != value) && (msecs != 0))
    {
        if(machxo3_asc_i2c_rdstatus(&status) != MACHXO3_SUCCESS)
            return MACHXO3_FAIL;

        machxo3_sys_udelay(1000);
        msecs--;
    }

    if(msecs == 0)
    {
        machxo3_sys_output("Wait status timeout\n");
        machxo3_sys_output("MASK: ");
        machxo3_sys_output_hex(mask);
        machxo3_sys_output("\n");
        machxo3_sys_output("VAL: ");
        machxo3_sys_output_hex(value);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_erase_all(struct machxo3_asc_s *asc_dev)
{
/*
1. Erase nonmanufacturing EEPROM memory
 i2ccmd 0 0x60 2 0x02 0x00 2
 i2ccmd 0 0x60 3 0x04 0x3d 0xe5 0
 i2ccmd 0 0x60 2 0x03 0x00 2
 i2ccmd 0 0x60 1 0x21 0
 i2ccmd 0 0x60 2 0x03 0x00 2
*/
    char i2c_info = 0;
    machxo3_sys_output("- Erase all\n");
    /*there is no actual 0x2 command in lattice asc prog spec_rev1.1.pdf
      I just follow Irwin's procedure to execute it as the first command*/
    if(machxo3_asc_i2c_0x02() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_i2c_enprog() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_USERMODE_BAR_MASK, 1) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_i2c_becfg() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    /*This must be excuted as soon as possible once run becfg, so that we can get Erase Start*/
    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_ERASE_MASK, 1) != MACHXO3_SUCCESS) /*Erase Start*/
        return MACHXO3_FAIL;
    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_ERASE_MASK, 0) != MACHXO3_SUCCESS) /*Erase Done*/
        return MACHXO3_FAIL;

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_program_CFG(struct machxo3_asc_s *asc_dev)
{
/*
2. program
 i2ccmd 0 0x60 9 0x22 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0
 i2ccmd 0 0x60 2 0x24 0x00 0
 i2ccmd 0 0x60 9 0x22 0xFF 0xFF 0xFF 0xFF 0x72 0x36 0x58 0x12 0
 i2ccmd 0 0x60 2 0x24 0x08 0
 i2ccmd 0 0x60 9 0x22 0xC2 0x11 0x72 0x36 0xFC 0x00 0xCF 0xD0 0
 i2ccmd 0 0x60 2 0x24 0x10 0
 ...
 i2ccmd 0 0x60 9 0x22 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0
 i2ccmd 0 0x60 2 0x24 0x68 0
 #usercode
 i2ccmd 0 0x60 9 0x22 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0
 i2ccmd 0 0x60 2 0x24 0x70 0
 i2ccmd 0 0x60 1 0x03 2
*/
    int line = 0;
    int offset = 0;
    machxo3_sys_output("- Program CFG\n");

    for(line = 0; line < 14; line++, offset+=8)
    {
        if(machxo3_asc_i2c_writecfg(&asc_dev->cfg_buf[line*8], 8) != MACHXO3_SUCCESS)
            return MACHXO3_FAIL;

        if(machxo3_asc_i2c_progcfg(offset) != MACHXO3_SUCCESS)
            return MACHXO3_FAIL;

        /*This must be excuted as soon as possible once run progcfg, so that we can get Program Start*/
        if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_PROGRAM_MASK, 1) != MACHXO3_SUCCESS) /*Program Start*/
            return MACHXO3_FAIL;
        if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_PROGRAM_MASK, 0) != MACHXO3_SUCCESS) /*Program Done*/
            return MACHXO3_FAIL;
    }

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_program_USERCODE(struct machxo3_asc_s *asc_dev)
{
/*
 i2ccmd 0 0x60 9 0x22 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0xFF 0 #usercode
 i2ccmd 0 0x60 2 0x24 0x70 0
*/
    machxo3_sys_output("- Program USERCODE\n");

    if(machxo3_asc_i2c_writecfg(asc_dev->usercode_buf, 4) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_i2c_progcfg(0x70) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    /*This must be excuted as soon as possible once run progcfg, so that we can get Program Start*/
    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_PROGRAM_MASK, 1) != MACHXO3_SUCCESS) /*Program Start*/
        return MACHXO3_FAIL;
    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_PROGRAM_MASK, 0) != MACHXO3_SUCCESS) /*Program Done*/
        return MACHXO3_FAIL;

    return MACHXO3_SUCCESS;
}


static int machxo3_asc_verify_CFG(struct machxo3_asc_s *asc_dev)
{
/*
3. Verify EEPROM memory
 i2ccmd 0 0x60 2 0x25 0x70 10 #usercode
 i2ccmd 0 0x60 2 0x25 0x00 10
 i2ccmd 0 0x60 2 0x25 0x08 10
 i2ccmd 0 0x60 2 0x25 0x10 10
 ...
 i2ccmd 0 0x60 2 0x25 0x68 10
 i2ccmd 0 0x60 1 0x03 2
*/
    char read_buffer[8]={0};
    int line=0;
    int offset=0;

    machxo3_sys_output("- Verify CFG\n");
    for(line=0, offset=0; line<14; line++, offset+=8)
    {
        if(machxo3_asc_i2c_vercfg(offset, read_buffer) != MACHXO3_SUCCESS)
            return MACHXO3_FAIL;

        if(memcmp(read_buffer, &asc_dev->cfg_buf[line*8], 8) != 0)
        {
            machxo3_sys_output("Verify CFG failed\n");

            machxo3_sys_output("Read Buffer:\n");
            machxo3_dump_buffer(read_buffer, 8);
            machxo3_sys_output("CFG Buffer:\n");
            machxo3_dump_buffer(&asc_dev->cfg_buf[line*8], 8);
            return MACHXO3_FAIL;
        }
    }

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_verify_USERCODE(struct machxo3_asc_s *asc_dev)
{
    char read_buffer[8]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}; /*Default is 0xFF*/
    machxo3_sys_output("- Verify USERCODE\n");

    if(machxo3_asc_i2c_vercfg(0x70, read_buffer) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(memcmp(read_buffer, asc_dev->usercode_buf, 4) != 0)
    {
        machxo3_sys_output("Verify USERCODE failed\n");
        return MACHXO3_FAIL;
    }

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_program_done(struct machxo3_asc_s *asc_dev)
{
/*
4. Program Done bit and Exit Program Mode
 i2ccmd 0 0x60 1 0x27 0
 i2ccmd 0 0x60 1 0x03 2
 i2ccmd 0 0x60 1 0x05 0
 i2ccmd 0 0x60 1 0x28 0
*/
    machxo3_sys_output("- Program Done\n");
    if(machxo3_asc_i2c_progdone() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_wait_status_timeout(100, ASC_READSTAT_USERMODE_BAR_MASK, 0) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_i2c_usermode() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    if(machxo3_asc_i2c_0x28() != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    return MACHXO3_SUCCESS;
}

static int machxo3_asc_show_exit_code(struct machxo3_asc_s *asc_dev)
{
    machxo3_sys_output("Exit Code: ");
    machxo3_sys_output_hex(asc_dev->exit_code);
    machxo3_sys_output("\n");
    return MACHXO3_SUCCESS;
}

static int machxo3_asc_release(struct machxo3_asc_s *asc_dev)
{
    if(asc_dev->cfg_buf != NULL)
        free(asc_dev->cfg_buf);

    if(asc_dev->usercode_buf != NULL)
        free(asc_dev->usercode_buf);

    asc_dev->cfg_buf_len = 0;
    asc_dev->usercode_buf_len = 0;
    return MACHXO3_SUCCESS;
}

static int machxo3_asc_load_file(struct machxo3_asc_s* asc_dev)
{
/*
 Data File Format
 L-ASC10 HEX File
 00                   Identify type of ASC, for LASC10 it｡ｦs 0x00
 e1                   Done bit + ASC address, [7..0] = [i2cdonebit, i2cslaveaddr[6:3], xxx]
 FFFFFFFFFFFFFFFF     ASC data row 0
 FFFFFFFFF4B15892     ASC data row 1
 27B227B2FFFF94B0     ASC data row 2
 881CB33302B49802     ASC data row 3
 B49802B49802B498     ASC data row 4
 02B49802B49802B4     ASC data row 5
 985EB500010F050F     ASC data row 6
 476C000E0EC600FF     ASC data row 7
 81476C000E0EC600     ASC data row 8
 FF81476F000E0EE6     ASC data row 9
 00FF81401C401C40     ASC data row 10
 1C401C000000C0C0     ASC data row 11
 80F9ABAAFEFFF9FF     ASC data row 12
 FFFFFFFFFFFFFFFF     ASC data row 13
 C07B                 16bit CRC **
 EFCDAB89             32bit Usercode, ASC data row 14
*/
    int i=0, j=0, data=0;
    char read_buffer[32];
    char *next_file_p = NULL;
    char *file_end = asc_dev->file_buf + asc_dev->file_buf_len;
    int ret=0;
    unsigned short calc_crc=CRC16_INIT;

    machxo3_sys_output("- Load file\n");
    /*Get 00*/
    ret = machxo3_get_line(read_buffer, 32, asc_dev->file_buf, &next_file_p);
    if(ret != 0 || next_file_p >= file_end || strlen(read_buffer) != 2)
    {
        machxo3_sys_output("Incorrect file format\n");
        machxo3_sys_output(read_buffer);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }

    if(strtoul(read_buffer, NULL, 16) != 0)
    {
        machxo3_sys_output("Invalid content, not 00 at head\n");
        machxo3_dump_buffer(read_buffer, 1);
        return MACHXO3_FAIL;
    }
    else
    {
        machxo3_debug(read_buffer);
        machxo3_debug("\n");
    }

    /*Get e0*/
    ret = machxo3_get_line(read_buffer, 32, NULL, &next_file_p);
    if(ret != 0 || next_file_p >= file_end || strlen(read_buffer) != 2)
    {
        machxo3_sys_output("Incorrect file format\n");
        machxo3_sys_output(read_buffer);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }

    if((strtoul(read_buffer, NULL, 16) & 0xFE) != 0xe0)
    {
        machxo3_sys_output("Invalid content, not e0 at head\n");
        machxo3_dump_buffer(read_buffer, 1);
        return MACHXO3_FAIL;
    } 
    else
    {
        machxo3_debug(read_buffer);
        machxo3_debug("\n");
    }

    /*Get CFG*/
    if(asc_dev->cfg_buf == NULL)
    {
        asc_dev->cfg_buf_len = sizeof(char)*14*8;
        asc_dev->cfg_buf = (char*)malloc(asc_dev->cfg_buf_len);
        memset(asc_dev->cfg_buf, 0, asc_dev->cfg_buf_len);
    }
    else
    {
        machxo3_sys_output("Already loaded CFG\n");
        return MACHXO3_FAIL;
    }

    for(i=0;i<14;i++)
    {
        ret = machxo3_get_line(read_buffer, 32, NULL, &next_file_p);
        if(ret != 0 || next_file_p >= file_end || strlen(read_buffer) != 16)
        {
            machxo3_sys_output("Incorrect file format (CFG)\n");
            machxo3_sys_output(read_buffer);
            machxo3_sys_output("\n");
            return MACHXO3_FAIL;
        }
        else
        {

            for(j=0;j<8;j++)
            {
                data = ascii_to_hex(read_buffer[j*2]);
                data <<= 4;
                data |= ascii_to_hex(read_buffer[j*2+1]);
                asc_dev->cfg_buf[i*8+j] = data;

                machxo3_asc_crc(&calc_crc, data); /*Only calculate row0 to row14*/
            }

            machxo3_debug(read_buffer);
            machxo3_debug("\n");
        }
    }

    calc_crc ^= CRC16_FIN_XOR;

    /*Get CRC*/
    ret = machxo3_get_line(read_buffer, 32, NULL, &next_file_p);
    if(ret != 0 || next_file_p >= file_end || strlen(read_buffer) != 4)
    {
        machxo3_sys_output("Incorrect file format (CRC)\n");
        machxo3_sys_output(read_buffer);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }
    else
    {
        asc_dev->crc = strtoul(read_buffer, NULL, 16);
        machxo3_sys_output("Expected CRC:   0x");
        machxo3_sys_output_hex(asc_dev->crc);
        machxo3_sys_output("\n");
        machxo3_sys_output("Calculated CRC: 0x");
        machxo3_sys_output_hex(calc_crc);
        machxo3_sys_output("\n");

        if(asc_dev->crc != calc_crc)
        {
            machxo3_sys_output("Incorrect CRC\n");
            return MACHXO3_FAIL;
        }
    }

    asc_dev->crc = strtoul(read_buffer,NULL,16);

    /*Get USERCODE*/
    if(asc_dev->usercode_buf == NULL)
    {
        asc_dev->usercode_buf_len = sizeof(char)*4;
        asc_dev->usercode_buf = (char*)malloc(asc_dev->usercode_buf_len);
        memset(asc_dev->usercode_buf, 0, asc_dev->usercode_buf_len);
    }
    else
    {
        machxo3_sys_output("Already loaded USERCODE\n");
        return MACHXO3_FAIL;
    }

    ret = machxo3_get_line(read_buffer, 32, NULL, &next_file_p);
    if(ret != 0 || strlen(read_buffer) != 8)
    {
        machxo3_sys_output("Incorrect file format (USERCODE)\n");
        machxo3_sys_output(read_buffer);
        machxo3_sys_output("\n");
        return MACHXO3_FAIL;
    }

    for(j=0;j<4;j++)
    {
        data = ascii_to_hex(read_buffer[j*2]);
        data <<= 4;
        data |= ascii_to_hex(read_buffer[j*2+1]);
        asc_dev->usercode_buf[j] = data;
    }

    return MACHXO3_SUCCESS;
}

int machxo3_asc_get_usercode(char* usercode)
{
    char read_buffer[8]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}; /*Default is 0xFF*/

    if(machxo3_asc_i2c_vercfg(0x70, read_buffer) != MACHXO3_SUCCESS)
        return MACHXO3_FAIL;

    memcpy(usercode, read_buffer, 4);

    return MACHXO3_SUCCESS;
}

int machxo3_asc_flow(char *file_buf, int file_len, struct machxo3_options *options)
{
    struct machxo3_asc_s asc_dev={0};

    if(file_buf == NULL || file_len <= 0)
    {
        return MACHXO3_INVARG;
    }

    asc_dev.file_buf = file_buf;
    asc_dev.file_buf_len = file_len;

    /*Parse file_buf*/
    if(machxo3_asc_load_file(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Erase*/
    if(machxo3_asc_erase_all(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Program*/
    if(machxo3_asc_program_CFG(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_asc_program_USERCODE(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Verify*/
    if(machxo3_asc_verify_CFG(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    if(machxo3_asc_verify_USERCODE(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    /*Change to Usermode*/
    if(machxo3_asc_program_done(&asc_dev) != MACHXO3_SUCCESS)
        goto fail_exit;

    machxo3_asc_show_exit_code(&asc_dev);
    machxo3_asc_release(&asc_dev);
    return MACHXO3_SUCCESS;

fail_exit:
    machxo3_asc_show_exit_code(&asc_dev);
    machxo3_asc_release(&asc_dev);
    return MACHXO3_FAIL;
}
