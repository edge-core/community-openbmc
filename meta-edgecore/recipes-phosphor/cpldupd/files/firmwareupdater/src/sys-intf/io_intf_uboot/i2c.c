#define MAX_I2C_BUSSES 2
#define I2C_BUFFER_MAXSIZE 256

static char *bus_dev[MAX_I2C_BUSSES] = {"/dev/i2c-0", "/dev/i2c-1"};

static char* I2C_Get_Bus_Dev(int bus_id) {

    return bus_dev[bus_id];
}

/* FUNCTION NAME : I2C_nWrite
* PURPOSE : This function write the data to I2C devices !
* INPUT   : i2c_fd,data_adr ,data_buf and count 
* OUTPUT  : 
* RETUEN  : ret/I2C_ERROR
* NOTES   : 
*/

int I2C_nWrite
(unsigned int bus_id, unsigned int i2c_addr, unsigned int offset_bytes, unsigned char * offset, unsigned int data_bytes, unsigned char * data_buf)
{
   
    return 0;
}

/* FUNCTION NAME : I2C_nRead
* PURPOSE : This function read the i2c slave device data
* INPUT   : file,data_adr and count 
* OUTPUT  : buf 
* RETUEN  : I2C_SUCCESS/I2C_ERROR
* NOTES   : 
*/ 
int I2C_nRead
(unsigned int bus_id, unsigned int i2c_addr, unsigned int offset_bytes, unsigned char *offset, unsigned int data_bytes, unsigned char *data_buf)
{
 
    return 0;
}

#ifdef STANDALONE
#include <stdio.h>
#include <stdlib.h>

int I2C_probe(unsigned int bus_id)
{
    unsigned char buf[1]={0};
    int i = 0;
    printf("bus%d probe:", bus_id);
    for(i=0;i<0xFF;i++)
    {
        if( I2C_nRead(bus_id, i, 0, buf, 1, buf) == 0)
            printf(" %02x",i);
    }
    printf("\n");
}

/*       i2c <bus> <dev> <# addr> <addr1 [addr2 [...]]> <# data> [data1 [data2 [...]]] */
/* argv   0    1     2       3      4+0    ...          4+#addr  5+#addr ...*/
/* argc   1    2     3       4      5+0    ...          5+#addr  6+#addr ...*/
int main(int argc,char *argv[])
{
    unsigned int bus_id=0, i2c_addr=0, offset_bytes=0, data_bytes=0;
    unsigned char *offset_buf=NULL, *data_buf=NULL;

    if(argc == 1)
    {
        printf("Usage:\n\t");
        printf("i2c <bus> <dev> <# addr> [addr1 [...]] <# data> [data1 [...]]\n");
        return 0;
    }

    /* Get bus_id */
    if(argc >= 2)
    {
        bus_id = strtoul(argv[1],NULL,0);
        if(argc == 2)
        {
            I2C_probe(bus_id);
            return 0;
        }
    }
    else
    {
        printf("Error: Missing argument <bus>\n");
        return 2;
    }

    /* Get i2c_addr */
    if(argc >= 3)
        i2c_addr = strtoul(argv[2],NULL,0);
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
        printf("Read bus=0x%x dev=0x%x addr=", bus_id, i2c_addr);
        for(i=0;i<offset_bytes;i++)
            printf("%02x ",offset_buf[i]);    
        printf("\n");
#endif
        if(0 != I2C_nRead(bus_id, i2c_addr, offset_bytes, offset_buf, data_bytes, data_buf))
        {    
            printf("[Falied]\n");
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
        printf("Write bus=0x%x dev=0x%x addr=", bus_id, i2c_addr);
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
        
        if(0 != I2C_nWrite(bus_id, i2c_addr, offset_bytes, offset_buf, data_bytes, data_buf))
        {
            printf("[Falied]\n");
        }

        free(offset_buf);
    }
    return 0;
}

#endif


