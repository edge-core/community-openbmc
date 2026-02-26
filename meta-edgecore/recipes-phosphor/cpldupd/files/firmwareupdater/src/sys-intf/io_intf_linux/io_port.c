#include <sys/io.h> /* Using inl,outl system call */
#include <stdio.h>

#ifdef DEBUG
    #include <stdio.h>
    #define DEBUG_printf(...) printf(__VA_ARGS__)
#else
    #define DEBUG_printf(...)
#endif

int IO_request (unsigned int base, unsigned int offset) {

    if (ioperm (base, base + offset, 1) < 0)
    {
        printf("IO Request %x %x failed\n",base ,offset);
        return -1;
    }

    return 0;
}

/*
 * There is no need to relase ioperm by program, it will auto release
 * after program is exit
*/
int IO_release(unsigned int base, unsigned int offset) {

    if ( ioperm (base, base + offset, 0) < 0)
    {
        printf("IO Release %x %x failed\n",base ,offset);
        return -1;
    }

    return 0;
}

int IO_Read_32 (unsigned int base, unsigned int offset, unsigned int *val)
{
    *val = inl (base + offset);
    DEBUG_printf ("IO.R.%08x=0x%08x\n", base+offset, *val);

    return 0;
}

int IO_Write_32 (unsigned int base, unsigned int offset, unsigned int val)
{
    outl (val, base + offset);
    DEBUG_printf ("IO.W.%08x=0x%08x\n", base+offset, val);

    return 0;
}

#ifdef STANDALONE
#include <stdio.h>

const int IOBASE = 0x500;
const int IOSIZE = 0xff;

static void show_help(void){

    printf ("Usage:\n\t");
    printf ("<reg addr> [write data]\n\t");
    printf ("REGBASE=0x500\n");
}

int main (int argc, char *argv[])
{
    int ret = 0;
    int val = 0;
    int offset = 0;

    if (argc != 2 && argc != 3)
    {
        show_help();
        return 0;
    }

    if (argc == 2)
    {
        offset = strtoul (argv[1], NULL, 0);
        if( IO_request(IOBASE,IOSIZE) < 0 )
        {
            printf ("ioperm failed, can't access ioport\n");
            return -1;
        }

        ret = IO_Read_32 (IOBASE, offset, &val);
        printf ("val.R.%04x=0x%08x\n", offset, val);

        if( IO_release(IOBASE,IOSIZE) < 0 )
        {
            printf ("ioperm failed, can't release ioport\n");
            return -1;
        }
    }
    else if (argc == 3)
    {
        offset = strtoul (argv[1], NULL, 0);
        if( IO_request(IOBASE,IOSIZE) < 0 )
        {
            printf ("ioperm failed, can't access ioport\n");
            return -1;
        }

        val = strtoul (argv[2], NULL, 0);
        ret = IO_Write_32 (IOBASE, offset, val);
        printf ("val.W.%04x=0x%08x\n", offset, val);

        if( IO_release(IOBASE,IOSIZE) < 0 )
        {
            printf ("ioperm failed, can't release ioport\n");
            return -1;
        }
    }

    return ret;
}
#endif
