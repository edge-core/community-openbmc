#ifndef CPLDUPD_IF_H
#define CPLDUPD_IF_H

#ifndef NULL
    #define NULL (0)
#endif

#include "systemif.h"

struct JTAG_Interface {

    void (*JtagIf_write_TCK)(int value);
    void (*JtagIf_write_TMS)(int value);
    void (*JtagIf_write_TDI)(int value);
    void (*JtagIf_write_TRST)(int value);
    void (*JtagIf_write_ENA)(int value);
    void (*JtagIf_write_TDO)(int value);
    int  (*JtagIf_read_TDO)(void);
    int  (*JtagIf_open)(void);
    int  (*JtagIf_close)(void);
    int  (*JtagIf_msg)(char* tx_buf, int tx_len, char* rx_buf, int rx_len);
};

struct CpldUpd_Device;
struct CPLD_Interface {

    const char *name;
    int (*update)(char *filedata, int size, struct CpldUpd_Device* cpldupd_dev);
    int (*verify)(char *filedata, int size, struct CpldUpd_Device* cpldupd_dev);
    int (*show_ver)(struct CpldUpd_Device* cpldupd_dev);
    int (*scan)(struct CpldUpd_Device* cpldupd_dev);
};

#endif
