#ifndef MACHXO3_ASC_H
#define MACHXO3_ASC_H

#include "machxo3_common.h"

struct machxo3_asc_s{
    char *file_buf;
    int file_buf_len;
    char *cfg_buf;
    int cfg_buf_len;
    char *usercode_buf;
    int usercode_buf_len;

    unsigned short crc;
    int exit_code;
};

int machxo3_asc_get_usercode(char* usercode);
int machxo3_asc_flow(char *file_buf, int file_len, struct machxo3_options *options);
#endif
