#include <sys/io.h> /* Using inl,outl system call */
#include <stdio.h>

#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

static unsigned int request_flag=0;
int IO_request (unsigned int base, unsigned int offset) {

    return 0;
}

int IO_release(unsigned int base, unsigned int offset) {


    return 0;
}

int IO_Read_32 (unsigned int base, unsigned int offset, unsigned int *val)
{

    return 0;
}

int IO_Write_32 (unsigned int base, unsigned int offset, unsigned int val)
{

    return 0;
}

#ifdef CPU_BE   /* CPU Big Endian */
    #define BIT16_LE(X)  byte_swap16(X)
    #define BIT32_LE(X)  byte_swap32(X)
    #define BIT16_BE(X)  (X)
    #define BIT32_BE(X)  (X)
#else           /* CPU Little Endian */
    #define BIT16_LE(X)  (X)
    #define BIT32_LE(X)  (X)
    #define BIT16_BE(X)  byte_swap16(X)
    #define BIT32_BE(X)  byte_swap32(X)
#endif

/* device major number. */
#define DEVICE_MAJOR     235
#define DEVICE_MINOR     0
#define DEVICE_NAME         "Cpld"
#define DRIVER_VERSION      "0.0.0"
#define DEV_FILE_NAME       "/dev/cpld0"

/* ioctl commands */
#define IOCMD_GPIO_OPEN     _IOWR('C', 1, char)
#define IOCMD_GPIO_CLOSE    _IO('C', 2)
#define IOCMD_GPI_READ      _IOR('C', 3, char)
#define IOCMD_GPO_READ      _IOR('C', 4, char)
#define IOCMD_GPO_WRITE     _IOW('C', 5, char)
#define IOCMD_JTAG_OPEN     _IOWR('C', 11, char)
#define IOCMD_JTAG_CLOSE    _IO('C', 12)
#define IOCMD_JTAG_READ     _IOR('C', 13, char)    /* read TDO */
#define IOCMD_JTAG_WRITE    _IOW('C', 14, char)    /* write TDI/TMS/TCK/ENA/TRST */






static struct file_operations cpldkm_fops= {
#if (LINUX_VERSION_CODE < KERNEL_VERSION(2,6,35))
    .ioctl = Cpld_ioctl,
#else
    .unlocked_ioctl = Cpld_ioctl,
    .compat_ioctl = Cpld_ioctl,
#endif
    .open   =   Cpld_open,
    .release=   Cpld_release,
    .owner  =   THIS_MODULE
};

#if (LINUX_VERSION_CODE < KERNEL_VERSION(2,6,35))
static int Cpld_ioctl(struct inode *inode, struct file *filp, unsigned int cmd, unsigned long arg)
#else
static long Cpld_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
#endif
{
    int ret=0;

    switch(cmd) {
        case IOCMD_GPI_READ:
            ret = GPI_read((void *)arg);
            break;

        case IOCMD_GPO_READ:
            ret = GPO_read((void *)arg);
            break;

        case IOCMD_GPO_WRITE:
            ret = GPO_write((void *)arg);
            break;

        case IOCMD_GPIO_OPEN:
            if(gpio_mem_alloc())
                return -EINVAL;

            ret = GPIO_init((void *)arg);
            break;

        case IOCMD_GPIO_CLOSE:
            gpio_mem_free();
            break;

        case IOCMD_JTAG_READ:
            ret = JTAG_read_TDO((void *)arg);
            break;

        case IOCMD_JTAG_WRITE:
            ret = JTAG_write((void *)arg);
            break;

        case IOCMD_JTAG_OPEN:
            if(gpio_mem_alloc())
                return -EINVAL;

            ret = JTAG_open();
            break;

        case IOCMD_JTAG_CLOSE:
            JTAG_close();
            gpio_mem_free();
            break;

        default:
            printk("unknown IOCMD: 0x%X\n", cmd);
            printk("IOCMD_GPI_READ: 0x%lX\n", (long)IOCMD_GPI_READ);
            printk("IOCMD_GPO_READ: 0x%lX\n", (long)IOCMD_GPO_READ);
            printk("IOCMD_GPO_WRITE: 0x%lX\n", (long)IOCMD_GPO_WRITE);
            printk("IOCMD_GPIO_OPEN: 0x%lX\n", (long)IOCMD_GPIO_OPEN);
            printk("IOCMD_GPIO_CLOSE: 0x%lX\n", (long)IOCMD_GPIO_CLOSE);

            return -EINVAL;
    }

    return ret;
}

static int __init  Cpldkm_init(void)
{
    int result;

    DB(printk(KERN_INFO "%s  Ver %s\n", DEVICE_NAME, DRIVER_VERSION));
    VA_CpldBase = NULL;
    VA_GpioBase = NULL;

    /* allocate the devive number */
    result = register_chrdev(DEVICE_MAJOR, DEVICE_NAME, &cpldkm_fops);
    if(result < 0) {
        printk(KERN_ALERT "Failed to register device %s\n", DEVICE_NAME);
        return result;
    }

    return 0;
}
static void __exit Cpldkm_exit(void)
{
    /* release this cdev */
    unregister_chrdev(DEVICE_MAJOR, DEVICE_NAME);
}

module_init(Cpldkm_init);
module_exit(Cpldkm_exit);

MODULE_AUTHOR("Aaron Lien <aaron_lien@accton.com>");
MODULE_DESCRIPTION("CPLD driver.");
MODULE_LICENSE("Proprietary");