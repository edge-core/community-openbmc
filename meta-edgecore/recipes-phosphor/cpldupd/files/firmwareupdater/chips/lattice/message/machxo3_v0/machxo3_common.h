#ifndef MACHXO3_COMMON_H
#define MACHXO3_COMMON_H

struct machxo3_options {
    int auto_refresh;
    int idcode_valid;
    int idcode;
};

int machxo3_sys_output(char *string);
int machxo3_sys_output_hex(int value);
int machxo3_sys_udelay(unsigned long long microsecond);
int machxo3_cmd(char *tx_buf, int tx_len, char *rx_buf, int rx_len);
int ascii_to_hex(int ascii);

#ifdef DEBUG
    #define machxo3_debug(...) {machxo3_sys_output(__VA_ARGS__);}
    #define machxo3_debug_hex(...) {machxo3_sys_output_hex(__VA_ARGS__);}
#else
    #define machxo3_debug(...)
    #define machxo3_debug_hex(...)
#endif
enum {
    MACHXO3_SUCCESS = 0,
    MACHXO3_FAIL,
    MACHXO3_INVARG,
};

int machxo3_dump_buffer(char *buf, int length);
int machxo3_get_line(char *strbuf, int length, char *source, char **source_next);

#endif
