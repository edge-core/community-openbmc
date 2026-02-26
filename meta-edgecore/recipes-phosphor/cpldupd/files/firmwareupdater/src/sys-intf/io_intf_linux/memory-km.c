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

struct file_operations cpldkm_fops= {
#if (LINUX_VERSION_CODE < KERNEL_VERSION(2,6,35))
    .ioctl = Cpld_ioctl,
#else
    .unlocked_ioctl = Cpld_ioctl,
    .compat_ioctl = Cpld_ioctl,
#endif
    .open    = Cpld_open,
    .release = Cpld_release,
    .owner   = THIS_MODULE,
	.read    = Cpld_read,
	.write   = Cpld_write,
};
