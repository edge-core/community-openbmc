#include <stdint.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>    /*For sysconf (_SC_PAGESIZE)*/
//#include <stddef.h>    /*For ptrdiff_t*/

#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

#ifdef MEM64
#define OFFSET_T off64_t
#define MMAP mmap64
#else
#define OFFSET_T off_t
#define MMAP mmap
#endif

static void* request_pMem=NULL;
static unsigned int request_flag=0;
static OFFSET_T pa_offset=0;
int MEM_request(uint64_t address, size_t size)
{
    int fd;
    void* pMem=NULL;

    if(request_flag == 1)
        return 0;

#ifdef DEBUG
    printf("sizeof(uint64_t) = %d\n", sizeof(uint64_t));
    printf("sizeof(OFFSET_T) = %d\n",sizeof(OFFSET_T));
    printf("sizeof(off_t) = %d\n",sizeof(off_t));
    printf("sizeof(size_t) = %d\n",sizeof(size_t));
    printf("sizeof(unsigned long long) = %d\n",sizeof(unsigned long long));
#endif

    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0)
    {
        return -1;
    }
    else
    {
        /* Portable applications should employ sysconf(_SC_PAGESIZE) instead of getpagesize(): */
        pa_offset = (address) & (~(OFFSET_T)(sysconf(_SC_PAGESIZE) - 1));   /* offset for mmap() must be page aligned */

        pMem = MMAP(NULL, size + (address - pa_offset), PROT_READ|PROT_WRITE, MAP_SHARED, fd, pa_offset);
        if (pMem == MAP_FAILED)
        {
            close(fd);
            return -2;
        }
    }

    close(fd);
    request_flag = 1;
    request_pMem = pMem;
    return 0;
}

int MEM_release(uint64_t address, size_t size)
{
    if(request_flag == 0)
        return 0;

    if ( munmap(request_pMem, size + (address - pa_offset)) == -1 )
    {
        return -1;
    }
    request_flag = 0;
    request_pMem = NULL;
    return 0;
}

int MEM_Read_32(uint64_t address, unsigned int *val)
{
    if(request_flag == 1)
    {
        *val = *((volatile unsigned int*)(request_pMem + (address - pa_offset)));
        DEBUG_printf ("mem.R.%016llx=0x%016llx\n", request_pMem + (address - pa_offset), *val);
        return 0;
    }

    return -1;
}

int MEM_Write_32(uint64_t address, unsigned int val)
{
    if(request_flag == 1)
    {
        *((volatile unsigned int*)(request_pMem + (address - pa_offset))) = val;
        DEBUG_printf ("mem.W.%016llx=0x%016llx\n", request_pMem + (address - pa_offset), val);
        return 0;
    }

    return -1;
}

#ifdef STANDALONE
#include <stdio.h>
#include <stdlib.h> /*required for strtoull*/

static void show_help(void){

    printf ("Usage\n\t");
    printf ("<reg addr> [write data]\n");
}

int main (int argc, char *argv[])
{
    int ret = 0;
    int val = 0;
    size_t reg_addr = 0;

    if (argc != 2 && argc != 3)
    {
        show_help();
        return -1;
    }

        printf("sizeof off_t=%d\n",sizeof(off_t));
        printf("sizeof off64_t=%d\n",sizeof(off64_t));
        printf("sizeof size_t=%d\n",sizeof(size_t));
        printf("sizeof unsiged long long=%d\n",sizeof(unsigned long long));

    if (argc == 2)
    {
        reg_addr = strtoull (argv[1], NULL, 0);
        printf("reg_addr=%016llx\n",reg_addr);
        if( MEM_request(reg_addr, sysconf (_SC_PAGESIZE)) != 0 )
        {
            printf ("Mem request failed\n");
            return -1;
        }

        ret = MEM_Read_32 (reg_addr, &val);
        printf ("mem.R.%016llx=0x%016llx\n", reg_addr, val);

        if( MEM_release(reg_addr, sysconf (_SC_PAGESIZE)) != 0 )
        {
            printf ("Mem release failed\n");
            return -1;
        }
    }
    else if (argc == 3)
    {
        reg_addr = strtoull (argv[1], NULL, 0);
        printf("reg_addr=%016llx\n",reg_addr);
        if( MEM_request(reg_addr, sysconf (_SC_PAGESIZE)) != 0 )
        {
            printf ("Mem request failed\n");
            return -1;
        }

        val = strtoul (argv[2], NULL, 0);
        ret = MEM_Write_32 (reg_addr, val);
        printf ("mem.W.%016llx=0x%016llx\n", reg_addr, val);

        if( MEM_release(reg_addr, sysconf (_SC_PAGESIZE)) != 0 )
        {
            printf ("Mem release failed\n");
            return -1;
        }
    }

    return ret;
}

#endif
