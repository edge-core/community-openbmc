#include <stdio.h>
#include <unistd.h>       /* For close, read, write */
#include <fcntl.h>        /* For O_RDWR && open */
#include <string.h>       /*For memcpy*/
#include <sys/ioctl.h>    /*For IOCTL*/
#include <linux/spi/spidev.h>
#include <unistd.h>

int SPI_request(int bus, int cs, int *fd)
{
    char file_name[64];
    sprintf(file_name, "/dev/spidev%d.%d", bus, cs);
    *fd = open(file_name, O_RDWR);
    if(*fd < 0)
    {
        perror("spidev open error");
        return -1;
    }
    return 0;
}

int SPI_release(int fd)
{
    close(fd);
    return 0;
}

int SPI_xfer(int fd, unsigned char* tx_buf, unsigned char* rx_buf, int len, int delay_usecs, int cs_change)
{
    struct spi_ioc_transfer xfer;
    int ret = 0;
    memset(&xfer, 0, sizeof(struct spi_ioc_transfer));

    xfer.tx_buf = (unsigned long)tx_buf;
    xfer.rx_buf = (unsigned long)rx_buf;
    xfer.len = len;

    /*Delay *before* cs_change not after*/
    xfer.delay_usecs = delay_usecs;

    /*if xfer is the last one, ch_change=true will keep cs
      if xfer is not the last one, ch_change=true will change cs*/
    xfer.cs_change = cs_change;
    ret = ioctl(fd, SPI_IOC_MESSAGE(1), &xfer);
    usleep(1);
    if (ret < 0) {
        perror("SPI_IOC_MESSAGE error");
        return -1;
    }
    return 0;
}
