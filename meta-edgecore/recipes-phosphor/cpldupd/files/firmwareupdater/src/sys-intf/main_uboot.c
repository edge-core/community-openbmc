#include <command.h>
#include <common.h>

/**

void cpldupd_delay(unsigned long microseconds)
void cpldupd_printx(const char *fmt, ...)
void *cpldupd_malloc(unsigned int size)
void cpldupd_free(void *ptr)
int  cpldupd_tstc(void)
int alloc_filedata(char *filename, char **file_data)
void free_filedata(char *file_data)
**/
void cpldupd_delay(unsigned long microseconds){
    
    usleep(microseconds);
    return ;
}

void cpldupd_printx(const char *fmt, ...)
{
    char buffer[256];
    va_list args;
    va_start (args, fmt);
    vsprintf (buffer, fmt, args);
    va_end (args);
    printf("%s",buffer);
    return ;
}

void *cpldupd_malloc(unsigned int size)
{
    return malloc(sizeof(char)*size);
}

void cpldupd_free(void *ptr)
{    
    free(ptr);
    return ;
}

int cpldupd_tstc(void)
{
    return 0;
}

/**--------------------------------
* U-boot Main Function
* --------------------------------

*--------------------------------------------------------------
**/

int do_update_cpld(cmd_tbl_t *cmdtp, int flag, int argc, char *argv[])
{
        return 0;
}

U_BOOT_CMD(
        update_cpld,    5,      0,      do_update_cpld,
        "CPLD update",
		"Usage:\n\y"
        "cpldupd -u <dev_name> <fileaddr> <size>  [-c cfg_name value [cfg_name value [...]]]\n\t"
        "cpldupd -p <dev_name> <pin_name> <1|0|-> [-c cfg_name value [cfg_name value [...]]]\n\t"
        "cpldupd -i <dev_name>\n\t"
        "Example: update_cpld 0xffffffff80000000 0xabcd\n"
);