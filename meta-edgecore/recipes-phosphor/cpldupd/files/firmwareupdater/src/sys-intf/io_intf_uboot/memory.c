
#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

static int resource_mapped_flag=0;
static void* resource_pMem=NULL;
int MEM_resource_map(unsigned int address, unsigned int size)
{
    return 0;
}

int MEM_resource_unmap(unsigned int address, unsigned int size)
{
    return 0;
}

int MEM_Read_32(unsigned int address, unsigned int *val)
{
    *val = *((volatile unsigned int*)(address));
    return 0;
}

int MEM_Write_32(unsigned int address, unsigned int val)
{
    *((volatile unsigned int*)(address)) = val;
    return 0;
}

#endif
