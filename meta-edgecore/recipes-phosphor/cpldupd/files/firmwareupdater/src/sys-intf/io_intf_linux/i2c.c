#include <errno.h>
#include <stdio.h>
#include <unistd.h>       /* For close, read, write */
#include <fcntl.h>        /* For O_RDWR && open */
#include <string.h>       /*For memcpy*/
#include <sys/ioctl.h>    /*For IOCTL*/

#include <linux/i2c-dev.h>
#include <linux/i2c.h>

static int i2c_fd_g = -1;
static int i2c_bus_g = -1;
static int i2c_addr_g = -1;

static int open_i2c_dev(int i2cbus)
{
    char filename[128];
	int file;

	sprintf(filename, "/dev/i2c/%d", i2cbus);
	file = open(filename, O_RDWR);

	if (file < 0 && (errno == ENOENT || errno == ENOTDIR)) {
		sprintf(filename, "/dev/i2c-%d", i2cbus);
		file = open(filename, O_RDWR);
	}

	if (file < 0) {
		if (errno == ENOENT) {
			printf("Error: Could not open file "
				"`/dev/i2c-%d' or `/dev/i2c/%d': %s\n",
				i2cbus, i2cbus, strerror(ENOENT));
		} else {
			printf("Error: Could not open file "
				"`%s': %s\n", filename, strerror(errno));
			if (errno == EACCES)
				printf("Run as root?\n");
		}
	}

	return file;
}

int I2C_request(int bus_id) {

    if(i2c_fd_g >= 0) {
        return 1;
    }

    i2c_fd_g = open_i2c_dev(bus_id); /* open device */
    if (i2c_fd_g < 0) {
        return -2;
    }

    i2c_bus_g = bus_id;

    return 0;
}

/* i2c_addr is X|7BITS| */
/* For read()/write() only*/
int I2C_setup(int i2c_addr) {

    int ret = 0;
    int tenbit = 0;

    if(i2c_fd_g < 0) {
        return 1;
    }

    if((i2c_addr & 0x380) != 0) {
        tenbit=1;
    }

    ret = ioctl(i2c_fd_g, I2C_TENBIT, tenbit);/* 0=set i2c 7bit mode */

    if (0 != ret) {
        return -1;
    }

    ret = ioctl(i2c_fd_g, I2C_SLAVE, i2c_addr);

    if (0 != ret) {
        return -2;
    }

    i2c_addr_g = i2c_addr;

    return 0;
}

int I2C_release(void) {

    if(i2c_fd_g < 0) {
        return 1;
    }

    close(i2c_fd_g);
    i2c_fd_g = -1;
    i2c_bus_g = -1;
    i2c_addr_g = -1;

    return 0;
}

/* FUNCTION NAME : I2C_nWrite
* PURPOSE : This function write the data to I2C devices !
* INPUT   : i2c_fd_g,data_adr ,data_buf and count
* OUTPUT  :
* RETUEN  : ret/I2C_ERROR
* NOTES   :
*/

int I2C_nWrite(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf)
{
    struct i2c_smbus_ioctl_data smbus_msg;
    union i2c_smbus_data data;
    int ret = 0;
    if(offset_bytes > 1 || data_bytes > 1)
        return -2;

    I2C_setup(i2c_addr);
    smbus_msg.read_write = I2C_SMBUS_WRITE;
    smbus_msg.command = offset[0];
    smbus_msg.size = I2C_SMBUS_BYTE_DATA;
    smbus_msg.data = &data;
    data.byte = data_buf[0];
    ret = ioctl(i2c_fd_g, I2C_SMBUS, &smbus_msg);

    return ret;
}

int I2C_XFER_nWrite(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf)
{
    struct i2c_rdwr_ioctl_data i2c_cmd;
    struct i2c_msg msgs[2];
    int nmsgs = 0;

    I2C_setup(i2c_addr);
    if(offset_bytes != 0)
    {
        msgs[nmsgs].addr=i2c_addr;
        msgs[nmsgs].flags=0;
        msgs[nmsgs].len=offset_bytes;
        msgs[nmsgs].buf=offset;
        nmsgs++;
    }

    if(data_bytes != 0)
    {
        msgs[nmsgs].addr=i2c_addr;
        msgs[nmsgs].flags=I2C_M_NOSTART;
        msgs[nmsgs].len=data_bytes;
        msgs[nmsgs].buf=data_buf;
        nmsgs++;
    }
    i2c_cmd.msgs = msgs;
    i2c_cmd.nmsgs = nmsgs;

    return ioctl(i2c_fd_g, I2C_RDWR, &i2c_cmd);
}

/* FUNCTION NAME : I2C_nRead
* PURPOSE : This function read the i2c slave device data
* INPUT   : file,data_adr and count
* OUTPUT  : buf
* RETUEN  : I2C_SUCCESS/I2C_ERROR
* NOTES   :
*/
int I2C_nRead(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char *offset, unsigned int data_bytes, unsigned char *data_buf)
{
    struct i2c_smbus_ioctl_data smbus_msg;
    union i2c_smbus_data data;
    int ret = 0;

    if(offset_bytes > 1 || data_bytes > 1)
        return -2;

    I2C_setup(i2c_addr);
    smbus_msg.read_write = I2C_SMBUS_READ;
    smbus_msg.command = offset[0];
    smbus_msg.size = I2C_SMBUS_BYTE_DATA;
    smbus_msg.data = &data;
    ret = ioctl(i2c_fd_g, I2C_SMBUS, &smbus_msg);
    data_buf[0] = data.byte;

    return ret;
}

int I2C_XFER_nRead(unsigned int i2c_addr, unsigned int offset_bytes, unsigned char *offset, unsigned int data_bytes, unsigned char *data_buf)
{
    struct i2c_rdwr_ioctl_data i2c_cmd;
    struct i2c_msg msgs[2];
    int nmsgs = 0;

    I2C_setup(i2c_addr);
    if(offset_bytes != 0)
    {
        msgs[nmsgs].addr=i2c_addr;
        msgs[nmsgs].flags=0;
        msgs[nmsgs].len=offset_bytes;
        msgs[nmsgs].buf=offset;
        nmsgs++;
    }

    if(data_bytes != 0)
    {
        msgs[nmsgs].addr=i2c_addr;
        msgs[nmsgs].flags=I2C_M_RD;
        msgs[nmsgs].len=data_bytes;
        msgs[nmsgs].buf=data_buf;
        nmsgs++;
    }
    i2c_cmd.msgs = msgs;
    i2c_cmd.nmsgs = nmsgs;

    return ioctl(i2c_fd_g, I2C_RDWR, &i2c_cmd);
}

int I2C_Read_8(unsigned int i2c_addr, unsigned char offset, unsigned char* data_buf) {

    return I2C_nRead(i2c_addr, 1, &offset, 1, data_buf);
}

int I2C_Write_8(unsigned int i2c_addr, unsigned char offset, unsigned char data_buf) {

    return I2C_nWrite(i2c_addr, 1, &offset, 1, &data_buf);
}

int I2C_XFER_Read_8(unsigned int i2c_addr, unsigned char offset, unsigned char* data_buf) {

    return I2C_XFER_nRead(i2c_addr, 1, &offset, 1, data_buf);
}

int I2C_XFER_Write_8(unsigned int i2c_addr, unsigned char offset, unsigned char data_buf) {

    unsigned char buf[2] = {offset, data_buf};
    return I2C_XFER_nWrite(i2c_addr, 2, buf, 0, NULL);
}

#ifdef STANDALONE
#include <stdio.h>
#include <stdlib.h>

int I2C_probe(unsigned int bus_id)
{
    unsigned char buf[1]={0};
    int i = 0;
    printf("bus%d probe:", bus_id);
    I2C_request(i2c_bus_g);
    for(i=0;i<0xFF;i++)
    {
        I2C_setup(i);
        if( I2C_nRead(i, 0, buf, 1, buf) == 0)
            printf(" %02x",i);
    }

    I2C_release();
    printf("\n");
}

/*       i2c <bus> <dev> <# addr> <addr1 [addr2 [...]]> <# data> [data1 [data2 [...]]] */
/* argv   0    1     2       3      4+0    ...          4+#addr  5+#addr ...*/
/* argc   1    2     3       4      5+0    ...          5+#addr  6+#addr ...*/
int main(int argc,char *argv[])
{
    unsigned int bus_id=0, i2c_addr=0, offset_bytes=0, data_bytes=0;
    unsigned char *offset_buf=NULL, *data_buf=NULL;
    int ret = 0;
    if(argc == 1)
    {
        printf("Usage:\n\t");
        printf("i2c <bus> <dev> <# addr> [addr1 [...]] <# data> [data1 [...]]\n");
        return 0;
    }

    /* Get bus_id */
    if(argc >= 2)
    {
        i2c_bus_g = strtoul(argv[1],NULL,0);
        if(argc == 2)
        {
            I2C_probe(i2c_bus_g);
            return 0;
        }
    }
    else
    {
        printf("Error: Missing argument <bus>\n");
        return 2;
    }

    /* Get i2c_addr_g */
    if(argc >= 3)
    {
        i2c_addr_g = strtoul(argv[2],NULL,0);
    }
    else
    {
        printf("Error: Missing argument <dev>\n");
        return 2;
    }

    /* Get number of addr */
    if(argc >= 4)
        offset_bytes = strtoul(argv[3],NULL,0);
    else
    {
        printf("Error: Missing argument <# addr>\n");
        return 2;
    }

    /* Get number of data */
    if(argc >= (5+offset_bytes))
        data_bytes = strtoul(argv[4+offset_bytes],NULL,0);
    else
    {
        printf("Error: Missing argument <# data>\n",4+offset_bytes);
        return 2;
    }

    /**
     * Allocate Input/Output buffer
     **/

    offset_buf = (unsigned char*)malloc(sizeof(char)*(offset_bytes+data_bytes));
    if(offset_buf == NULL)
    {
        printf("Error: Allocate array failed\n");
        return 1;
    }

    data_buf = offset_buf + offset_bytes;    /*Data buf is parts of offset buf*/

    /* Get offset string*/
    int argc_index = 0;
    for(argc_index=0;argc_index<offset_bytes;argc_index++)
    {
        if((5+argc_index) > argc)
        {
            printf("Error: Missing argument [addr] at arg %d\n",5+argc_index);
            free(offset_buf);
            return 2;
        }

        offset_buf[argc_index] = strtoul(argv[4+argc_index],NULL,0);
    }

    if(argc == (5+offset_bytes)) /*Read operation*/
    {
        int i=0;
#ifdef DEBUG
        printf("Read bus=0x%x dev=0x%x addr=", i2c_bus_g, i2c_addr_g);
        for(i=0;i<offset_bytes;i++)
            printf("%02x ",offset_buf[i]);
        printf("\n");
#endif
        ret = I2C_request(i2c_bus_g);
        if(ret !=0)
        {
            printf("I2C Request Error\n");
            return ret;
        }
        ret = I2C_nRead(i2c_addr_g, offset_bytes, offset_buf, data_bytes, data_buf);
        I2C_release();
        if(ret != 0)
        {
            printf("[Falied] %d\n",ret);
        }
        else
        {
            for(i=0;i<data_bytes;i++)
            {
                if((i&0xF) == 0xF)
                    printf("\n");
                printf("%02X ",data_buf[i]);
            }
            printf("\n");
        }

        free(offset_buf);
    }
    else    /*Write operation*/
    {
        /* Get data bytes */
        for(argc_index=0;argc_index<data_bytes;argc_index++)
        {
            if((argc_index+(6+offset_bytes)) > argc)
            {
                printf("Error: Missing data bytes at arg %d\n",argc_index+(6+offset_bytes));
                free(offset_buf);
                return 2;
            }

            data_buf[argc_index] = strtoul(argv[argc_index+(5+offset_bytes)],NULL,0);
        }

#ifdef DEBUG
        int i=0;
        printf("Write bus=0x%x dev=0x%x addr=", i2c_bus_g, i2c_addr_g);
        for(i=0;i<offset_bytes;i++)
            printf("%02x ",offset_buf[i]);
        printf("\n");
        for(i=0;i<data_bytes;i++)
        {
            if((i&0xF) == 0xF)
                printf("\n");
            printf("%02X ",data_buf[i]);
        }
        printf("\n");
#endif

        ret = I2C_request(i2c_bus_g);
        if(ret !=0)
        {
            printf("I2C Request Error\n");
            return ret;
        }
        ret = I2C_nWrite(i2c_addr_g, offset_bytes, offset_buf, data_bytes, data_buf);
        I2C_release();
        if(ret != 0)
        {
            printf("[Falied], %d\n",ret);
        }

        free(offset_buf);
    }

    return 0;

}
#endif
