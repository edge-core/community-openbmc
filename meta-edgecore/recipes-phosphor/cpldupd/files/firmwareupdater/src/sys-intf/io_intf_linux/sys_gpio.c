#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/string.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include "io_intf.h"

#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

int SYS_GPIO_export(struct SYS_GPIO_FD *fd_s, int gpio_id) {
    int fd = 0;
    char buf[64];

    if(fd_s == NULL)
        return -1;

    fd = open("/sys/class/gpio/export", O_WRONLY);
    if(fd < 0)
        return -2;

    sprintf(buf,"%d",gpio_id);
    write(fd, buf, strlen(buf));
    close(fd);

    sprintf(buf,"/sys/class/gpio/gpio%d/direction",gpio_id);
    fd = open(buf, O_RDWR);
    if(fd < 0)
        return -3;

    fd_s->dir = fd;

    sprintf(buf,"/sys/class/gpio/gpio%d/value",gpio_id);
    if (gpio_id == 509)
        fd = open(buf, O_RDONLY);
    else
        fd = open(buf, O_RDWR);
    if(fd < 0)
        return -4;

    fd_s->val = fd;
    return 0;
}

int SYS_GPIO_unexport(struct SYS_GPIO_FD *fd_s, int gpio_id) {
    int fd = 0;
    char buf[64];

    if(fd_s == NULL)
        return -1;

    fd = open("/sys/class/gpio/unexport", O_WRONLY);
    if(fd < 0)
        return -2;

    sprintf(buf,"%d",gpio_id);
    write(fd, buf, strlen(buf));
    close(fd);

    if( fd_s->dir )
        close(fd_s->dir);
    if( fd_s->val )
        close(fd_s->val);
    return 0;
}

int SYS_GPIO_set_direction(struct SYS_GPIO_FD *fd_s, int gpio_id, const char* direction) {

    if(strcmp(direction,"in") == 0)
    {
        write(fd_s->dir, "in", 2);
    }
    else if(strcmp(direction,"out") == 0)
    {
        write(fd_s->dir, "out", 3);
    }
    else
    {
        return -1;
    }
    lseek(fd_s->dir, 0, SEEK_SET);
    return 0;
}

int SYS_GPIO_Read(struct SYS_GPIO_FD *fd_s, int gpio_id, int *gpio_val) {
    char buf[64];

    read(fd_s->val, buf, 1);
    buf[1]='\0';
    *gpio_val = strtoul(buf, NULL, 0);
    lseek(fd_s->val, 0, SEEK_SET);
    return 0;
}

int SYS_GPIO_Write(struct SYS_GPIO_FD *fd_s, int gpio_id, int gpio_val) {
    char buf[64];

    sprintf(buf,"%d",gpio_val);
    write(fd_s->val, buf, strlen(buf));
    lseek(fd_s->val, 0, SEEK_SET);
    return 0;
}

#ifdef STANDALONE
#include <stdio.h>

static void show_help(void){

    printf ("Usage\n\t");
    printf ("export <gpio_id>\n\t");
    printf ("unexport <gpio_id>\n\t");
    printf ("direction <gpio_id> <in|out>\n\t");
    printf ("<gpio id> [value]\n");
}

int main (int argc, char *argv[])
{
    int ret = 0;
    int val = 0;
    unsigned long long gpio_id = 0;

    if (argc <= 1)
    {
        show_help();
        return -1;
    }

    if(strcmp(argv[1],"export") == 0)
    {
        if(argc < 3)
        {
            printf("Missing <gpio_id>\n");
            return -1;
        }
        
        if(argc >= 3)
        {
            int gpio_id = strtoul (argv[2], NULL, 0);
            ret = SYS_GPIO_export(gpio_id);
        }
    }
    else if(strcmp(argv[1],"unexport") == 0)
    {
        if(argc < 3)
        {
            printf("Missing <gpio_id>\n");
            return -1;
        }
        
        if(argc >= 3)
        {
            int gpio_id = strtoul (argv[2], NULL, 0);
            ret = SYS_GPIO_unexport(gpio_id);
        }
    }
    else if(strcmp(argv[1],"direction") == 0)
    {
        if(argc < 3)
        {
            printf("Missing <gpio_id>\n");
            return -1;
        }
        
        if(argc < 4)
        {
            printf("Missing <in|out>\n");
            return -1;
        }
        
        int gpio_id = strtoul (argv[2], NULL, 0);
        if(strcmp(argv[3],"in") == 0)
        {
            ret = SYS_GPIO_set_direction(gpio_id,1);
        }
        else if(strcmp(argv[3],"out") == 0)
        {
            ret = SYS_GPIO_set_direction(gpio_id,0);
        }
        else
        {
            printf("direction should be \"in\" or \"out\"\n");
            return -1;
        }
    }
    else
    {
        if (argc == 2)
        {
            gpio_id = strtoul (argv[1], NULL, 0);
            ret = SYS_GPIO_Read (gpio_id, &val);
            printf ("GPIO.R.%08x=0x%08x\n", gpio_id, val);
        }
        else if (argc == 3)
        {
            gpio_id = strtoul (argv[1], NULL, 0);
            val = strtoul (argv[2], NULL, 0);
            ret = SYS_GPIO_Write (gpio_id, val);
            printf ("GPIO.W.%08x=0x%08x\n", gpio_id, val);
        }
        else
        {
            show_help();
        }
    }
    
    return ret;
}

#endif

