#include <sys/io.h>
#include <stdio.h>
/* Using inl,outl system call */

int IO_Read_32 (unsigned int base, unsigned int offset, unsigned int *val)
{
    if (ioperm (base, base + offset, 1) < 0)
    {
        *val = 0;
        return -1;
    }

    *val = inl (base + offset);
//    printf("R.%x=%x\n",base,*val);
    ioperm (base, base + offset, 0);
    return 0;
}

int IO_Write_32 (unsigned int base, unsigned int offset, unsigned int val)
{
    if (ioperm (base, base + offset, 1) < 0)
    {
        return -1;
    }

    outl (val, base + offset);

//    printf("W.%x=%x\n",base,val);
    ioperm (base, base + offset, 0);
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
    if (ioperm (IOBASE, IOSIZE, 1) < 0)
    {
      printf ("ioperm failed, can't access ioport\n");
      return -1;
    }
    
    int ret = 0;
    int val = 0;
    int offset = 0;
    if (argc <= 1)
    {
        show_help();
        return 0;
    }

    if (argc == 2)
    {
        offset = strtoul (argv[1], NULL, 0);
        ret = IO_Read_32 (IOBASE, offset, &val);
        printf ("val.R.%04x=0x%08x\n", offset, val);
    }
    else if (argc == 3)
    {
        offset = strtoul (argv[1], NULL, 0);
        val = strtoul (argv[2], NULL, 0);
        ret = IO_Write_32 (IOBASE, offset, val);
        printf ("val.W.%04x=0x%08x\n", offset, val);
    }
    else
    {
        show_help();
    }

    ioperm (IOBASE, IOSIZE, 0);

    return ret;
}
#endif
