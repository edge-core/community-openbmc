#include "cpldupd_jtag.h"

struct jtag_path_s {
    int tms;
    int steps;
};

enum jtag_status_e {
    RESET     = 0,
    IDLE      = 1,
    DRSELECT  = 2,
    DRCAPTURE = 3,
    DRSHIFT   = 4,
    DREXIT1   = 5,
    DRPAUSE   = 6,
    DREXIT2   = 7,
    DRUPDATE  = 8,
    IRSELECT  = 9,
    IRCAPTURE = 10,
    IRSHIFT   = 11,
    IREXIT1   = 12,
    IRPAUSE   = 13,
    IREXIT2   = 14,
    IRUPDATE  = 15,
};

/*Row = current, Column = target*/
static struct jtag_path_s jtag_status_mapping_table[16][16]={
/*      target->  RESET,     IDLE, DRSELECT,DRCAPTURE,  DRSHIFT,  DREXIT1,  DRPAUSE,  DREXIT2, DRUPDATE, IRSELECT,IRCAPTURE,  IRSHIFT,  IREXIT1,  IRPAUSE,  IREXIT2, IRUPDATE, */
/*RESET    */ {{0x01,1}, {0x00,1}, {0x02,2}, {0x02,3}, {0x02,4}, {0x0A,4}, {0x0A,5}, {0x2A,6}, {0x1A,5}, {0x06,3}, {0x06,4}, {0x06,5}, {0x16,5}, {0x16,6}, {0x56,7}, {0x36,6},},
/*IDLE     */ {{0x07,3}, {0x00,1}, {0x01,1}, {0x01,2}, {0x01,3}, {0x05,3}, {0x05,4}, {0x15,5}, {0x0D,4}, {0x03,2}, {0x03,3}, {0x03,4}, {0x0B,4}, {0x0B,5}, {0x2B,6}, {0x1B,5},},
/*DRSELECT */ {{0x03,2}, {0x03,3}, {0x00,0}, {0x00,1}, {0x00,2}, {0x02,2}, {0x02,3}, {0x0A,4}, {0x06,3}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DRCAPTURE*/ {{0x1F,5}, {0x03,3}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x01,2}, {0x05,3}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DRSHIFT  */ {{0x1F,5}, {0x03,3}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x01,2}, {0x05,3}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DREXIT1  */ {{0x0F,4}, {0x01,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x02,2}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DRPAUSE  */ {{0x1F,5}, {0x03,3}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DREXIT2  */ {{0x0F,4}, {0x01,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*DRUPDATE */ {{0x07,3}, {0x00,1}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
/*IRSELECT */ {{0x01,1}, {0x06,4}, {0x0E,4}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x00,2}, {0x02,2}, {0x02,3}, {0x0A,4}, {0x06,3},},
/*IRCAPTURE*/ {{0x1F,5}, {0x03,3}, {0x07,3}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x01,2}, {0x05,3}, {0x03,2},},
/*IRSHIFT  */ {{0x1F,5}, {0x03,3}, {0x07,3}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x01,2}, {0x05,3}, {0x03,2},},
/*IREXIT1  */ {{0x0F,4}, {0x01,2}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x02,2}, {0x01,1},},
/*IRPAUSE  */ {{0x1F,5}, {0x03,3}, {0x07,3}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,1}, {0x01,1}, {0x03,2},},
/*IREXIT2  */ {{0x0F,4}, {0x01,2}, {0x03,2}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x01,1},},
/*IRUPDATE */ {{0x07,3}, {0x00,1}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x01,1}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0}, {0x00,0},},
};

static enum jtag_status_e current_status = RESET;

void jtag_go_to_reset(struct JTAG_Interface* jtag_intf)
{
    int i=0;
    jtag_intf->JtagIf_write_TMS(1);
    for(i=0;i<5;i++)
    { 
        jtag_intf->JtagIf_write_TCK(0);
            cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
            cpldupd_delay(1);
    }
    current_status = RESET;
}

void jtag_go_to_status(struct JTAG_Interface* jtag_intf, enum jtag_status_e target_status)
{
    struct jtag_path_s *path = &jtag_status_mapping_table[current_status][target_status];
    int i=0;
    for(i=0; i<path->steps; i++)
    {
        jtag_intf->JtagIf_write_TMS((path->tms>>i) & 0x1);
        jtag_intf->JtagIf_write_TCK(0);
            cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
            cpldupd_delay(1);
    }
    current_status = target_status;
}

int jtag_scan_num_dev(struct JTAG_Interface* jtag_intf)
{
    int i = 0;
    int dr_recv = 0;
    int num_dev = 0;

    //Goto reset
    jtag_go_to_reset(jtag_intf);

    //Because Enter IREXIT1 also sample 1 IR opcode, we enter ircapture first 
    //Goto IR_CAPTURE
    jtag_go_to_status(jtag_intf, IRCAPTURE);

    //Push long enouth 1 to IR to make all devices enter bypass
    jtag_intf->JtagIf_write_TDI(1);
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<MAX_IR_LEN; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
            cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
            cpldupd_delay(1);
    }

    //Enter IREXIT1 also sample 1 IR opcode, change TMS to 1 with the last one TDI data
    jtag_go_to_status(jtag_intf, IREXIT1);
    //go to shift dr to get id return
    //go to drselect first because can't go to drshift directly fron irshift
    jtag_go_to_status(jtag_intf, DRSELECT);
    jtag_go_to_status(jtag_intf, DRSHIFT);

    //Push MAGIC_NUM and caching MAGIC_NUM
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0;i<32;i++)
    {
        jtag_intf->JtagIf_write_TDI(((DR_MAGIC_NUM>>(31-i)) & 0x1)); //DATA MSB first sfhit

        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);

        dr_recv |= (jtag_intf->JtagIf_read_TDO()); //DATA MSB first shift
        if(dr_recv == DR_MAGIC_NUM)
            break;
        dr_recv <<= 1;
    }

    //Continue caching MAGIC_NUM by pushing 
    jtag_intf->JtagIf_write_TDI(1);
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0;i<MAX_IR_LEN;i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
 
        dr_recv |= (jtag_intf->JtagIf_read_TDO()); //DATA MSB first shift
        if(dr_recv == DR_MAGIC_NUM)
            break;
        dr_recv <<= 1;
    }

    //Goto reset
    jtag_go_to_reset(jtag_intf);

    if(dr_recv != DR_MAGIC_NUM)
    {
        cpldupd_printx("dr_recv = 0x%08x\n", dr_recv);
        return -1;
    }
    else
        num_dev = (i+1);

    return num_dev;
}

int jtag_get_idcode_from_reset(struct JTAG_Interface* jtag_intf, int pre_dr, int *idcode)
{
    int i = 0;

    if(pre_dr % 32 != 0)
    {
        cpldupd_printx("jtag_get_idcode_from_reset: pre dr should be mutlple of 32\n");
        return -1;
    }

    //After reset, and shift dr immediately can get idcode as well
    //Goto reset
    jtag_go_to_reset(jtag_intf);
    jtag_go_to_status(jtag_intf, DRSHIFT);

    //Shift pre dr, mutiple of 32
    jtag_intf->JtagIf_write_TDI(1);
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<pre_dr; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
    }

    //Shift ID CODE, usually 32bites
    *idcode = 0;
    for(i=0; i<32; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
        *idcode |= (jtag_intf->JtagIf_read_TDO()<<i); //DATA MSB first shift
    }

    jtag_go_to_reset(jtag_intf);
    return 0;
}

int jtag_get_idcode_from_cmd(struct JTAG_Interface* jtag_intf, int idcode_cmd, int ir_len, int pre_ir, int post_ir, int pre_dr, int post_dr, int *idcode)
{
    int i = 0;
 
    //Below use ID code command to get idcode
    //Goto reset
    jtag_go_to_reset(jtag_intf);

    //Because Enter IREXIT1 also sample 1 IR opcode, we enter ircapture first 
    //Goto IR_CAPTURE
    jtag_go_to_status(jtag_intf, IRCAPTURE);

    //Push pre_ir
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<pre_ir; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TDI(1);
    }

    //Push ID Code command
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<ir_len; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TDI((idcode_cmd>>i) & 0x1); //OPCODE LSB first shift
    }
 
    //Push POST_IR according to current dev index
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<post_ir; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TDI(1);
    }

    //Enter IREXIT1 also sample 1 IR opcode, change TMS to 1 with the last TDI data
    jtag_go_to_status(jtag_intf, IREXIT1);
    jtag_go_to_status(jtag_intf, DRSELECT);
    jtag_go_to_status(jtag_intf, DRSHIFT);

    //Shift PRE_DR according to current dev_index
    jtag_intf->JtagIf_write_TDI(1);
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<pre_dr; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
    }

    //Shift ID CODE, usually 32bites
    *idcode = 0;
    jtag_intf->JtagIf_write_TDI(1);
    jtag_intf->JtagIf_write_TMS(0);
    for(i=0; i<32; i++)
    {
        jtag_intf->JtagIf_write_TCK(0);
        cpldupd_delay(1);
        jtag_intf->JtagIf_write_TCK(1);
        cpldupd_delay(1);
        *idcode |= (jtag_intf->JtagIf_read_TDO()<<i); //DATA MSB first shift
    }

    //Goto reset
    jtag_go_to_reset(jtag_intf);

    return 0;
}
