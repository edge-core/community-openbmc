#include "machxo3_common.h"
#include <stdlib.h>

int ascii_to_hex(int ascii)
{
    ascii = ascii & 0xFF;
    if(ascii >= 0x30 && ascii <= 0x39) /*0-9*/
        return ascii-0x30;
    else if(ascii >= 0x41 && ascii <= 0x46) /*A-F*/
        return ascii-0x41+10;
    else if(ascii >= 0x61 && ascii <= 0x66) /*a-f*/
        return ascii-0x61+10;
    else
        return -1;
}

int machxo3_dump_buffer(char *buf, int length)
{
    int i=0;
    for(i=0;i<length;i++)
    {
        machxo3_sys_output_hex((int)(buf[i]&0xFF));
        machxo3_sys_output(" ");
        if((i&0xF) == 0xF)
            machxo3_sys_output("\n");
    }
    machxo3_sys_output("\n");
}
/*
 * Input: target buffer, max target length, source string
 * Output: next start line of source string
 * Return: 0=pass, 1=fail
 */
int machxo3_get_line(char *strbuf, int length, char *source, char **source_next)
{
    int index=0;
    char *source_p = NULL;

    if(strbuf == NULL)
    {
        machxo3_sys_output("Empty string buffer\n");
        return 1;
    }

    if(source == NULL)
        source = *source_next;

    if(source == NULL)
    {
        machxo3_sys_output("Empty source buffer\n");
        return 1;
    }

    for(source_p = source; length != 0; length--, source_p++)
    {
        if(*source_p == '\0')
            break;

        if(*source_p == '\n')
            break;

        if(*source_p == '\r')
            continue;

        strbuf[index] = *source_p;
        index++;
    }

    if(length == 0)
    {
        machxo3_sys_output("Can't get newline character\n");
        return 1;
    }

    *source_next = (source_p+1);
    strbuf[index] = '\0';

    return 0;
}
