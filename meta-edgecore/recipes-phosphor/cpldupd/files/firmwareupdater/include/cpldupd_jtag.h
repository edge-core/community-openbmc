#ifndef CPLDUPD_JTAG_H
#define CPLDUPD_JTAG_H

#include "cpldupd_device.h"

struct idcode_table_s {
    char *name;
    int idcode;
};

struct idcode_data_s {
    int ir_length;
    int idcode_cmd;
    struct idcode_table_s *idcode_table;
};

#define MAX_IR_LEN 128
#define DR_MAGIC_NUM 0xABCD1234

int jtag_scan_num_dev(struct JTAG_Interface* jtag_intf);
int jtag_get_idcode_from_cmd(struct JTAG_Interface* jtag_intf, int idcode_cmd, int ir_len, int pre_ir, int post_ir, int pre_dr, int post_dr, int *idcode);
int jtag_get_idcode_from_reset(struct JTAG_Interface* jtag_intf, int pre_dr, int *idcode);

#endif
