#include <sys/mman.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>    /*For sysconf (_SC_PAGESIZE)*/

#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

/*
 * File:        jtagif.c
 * Purpose:     CPLD JTAG interface for
 *              EM6607BT-FLF-18.
 *
 * Notes:
 * History:
 *  2014/03/17    -- Aaron Lien, Initial version
 *
 * Copyright (C) 2014  Accton Corporation
 */

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#define DEV_FILE_NAME "/dev/cpldupd0"
static int g_fd=0;

/*request resource*/
int KM_request(unsigned int base, unsigned int size)
{
    g_fd = open(DEV_FILE_NAME, O_RDWR, S_IRUSR|S_IWUSR|S_IRGRP|S_IWGRP|S_IROTH|S_IWOTH);
    if(g_fd < 0){
        printf("Cannot open %s\n", DEV_FILE_NAME);
        return -1;
    }
	struct KM_resource km_res;
	km_res.base=base;
	km_res.size=size;
	
    if(ioctl(g_fd, IOCMD_RESOURCE_REQUEST, &km_res) < 0){
        printf("Failed to configure I/O pins\n");
        return -1;
    }

    return 0;
}

int KM_release(unsigned int base)
{
    if(ioctl(g_fd, IOCMD_RESOURCE_RELEASE, &km_res) < 0)
    {
        printf("Failed to close JTAG\n");
        close(g_fd);
        return;
    }
    close(g_fd);
	g_fd=0;
    return;
}

/* write JTAG output(TDI/TMS/TCK) to I/O register */
int KM_Write(unsigned int addr, unsigned int data)
{
    ioctl(g_fd, IOCMD_WRITE_ADDR, &data);
    return;
}

/* read JTAG output(TDI/TMS/TCK/ENA/TRST) from I/O register */
int KM_Read(unsigned int addr, unsigned int &data)
{
    unsigned int val;

    ioctl(g_fd, IOCMD_READ_ADDR, &val);
    val &= MASK_JTAG_OUT;
    DB(printf("%s: [GPO] 0x%08X\n", __FUNCTION__, val));

    return (unsigned int)val;
}