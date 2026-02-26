#ifndef IO_INTF_H
#define IO_INTF_H

#include <stdint.h>
#include <unistd.h>

int IO_request (unsigned int base, unsigned int offset);
int IO_release (unsigned int base, unsigned int offset);
int IO_Read_32 (unsigned int base, unsigned int offset, unsigned int *val);
int IO_Write_32 (unsigned int base, unsigned int offset, unsigned int val);


int MEM_request(uint64_t addr, size_t size);
int MEM_release(uint64_t addr, size_t size);
int MEM_Read_32(uint64_t offset, unsigned int *val);
int MEM_Write_32(uint64_t offset, unsigned int val);

int I2C_request(unsigned int bus_id);
int I2C_release(void);
int I2C_Read_8(unsigned int i2c_addr, unsigned char offset, unsigned char *data_buf);
int I2C_Write_8(unsigned int i2c_addr, unsigned char offset, unsigned char data_buf);
int I2C_nWrite(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf);
int I2C_nRead(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf);
int I2C_XFER_Read_8(unsigned int i2c_addr, unsigned char offset, unsigned char *data_buf);
int I2C_XFER_Write_8(unsigned int i2c_addr, unsigned char offset, unsigned char data_buf);
int I2C_XFER_nWrite(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf);
int I2C_XFER_nRead(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf);

struct SYS_GPIO_FD
{
    int dir;
    int val;
};

int SYS_GPIO_export(struct SYS_GPIO_FD *fd_s, int gpio_id);
int SYS_GPIO_unexport(struct SYS_GPIO_FD *fd_s, int gpio_id);
int SYS_GPIO_set_direction(struct SYS_GPIO_FD *fd_s, int gpio_id, const char* direction);
int SYS_GPIO_Read(struct SYS_GPIO_FD *fd_s, int gpio_id, int *gpio_val);
int SYS_GPIO_Write(struct SYS_GPIO_FD *fd_s, int gpio_id, int gpio_val);

int SPI_request(int bus, int cs, int* fd);
int SPI_release(int fd);
int SPI_xfer(int fd, unsigned char* tx_buf, unsigned char* rx_buf, int len, int delay_usecs, int cs_change);
#endif
