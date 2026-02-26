#include <stdio.h>  /*printf*/
#include <stdlib.h> /*malloc/free*/
#include <string.h> /*strcmp*/
#include <stdarg.h> /*va args*/
#include <unistd.h> /*usleep*/
#include <sched.h>  /*shed_param*/
#include <time.h>
#include "systemif.h"
#include "cpldupd_cmd.h"

/* System dependent, arch/board independent*/

/**
void cpldupd_delay(unsigned long microseconds)
void cpldupd_printx(const char *fmt, ...)
void *cpldupd_malloc(unsigned int size)
void cpldupd_free(void *ptr)
int  cpldupd_tstc(void)
int alloc_filedata(char *filename, char **file_data)
void free_filedata(char *file_data)
**/

inline void cpldupd_delay(unsigned long microseconds){

#if !defined(DELAY_BY_BUSYWAIT)
    //1)
    usleep(microseconds);
#endif
#if 0    
    //2)
    clock_t start, end;
    unsigned long cpu_time_used=0;

    start = clock();
    while(cpu_time_used < microseconds)
    {
        end = clock();
        cpu_time_used = ((unsigned long)((end - start)*1000000) / CLOCKS_PER_SEC);
    }
#endif

#if defined(DELAY_BY_BUSYWAIT)
    //3)
    /*clock_get_time require -lrt library*/
    struct timespec start,end;
    unsigned long cpu_time_used=0;
    clock_gettime(CLOCK_MONOTONIC, &start);
    while(cpu_time_used < microseconds)
    {
        clock_gettime(CLOCK_MONOTONIC, &end);
        cpu_time_used = ((unsigned long)((end.tv_sec-start.tv_sec)*1000000));
        if(end.tv_nsec < start.tv_nsec)
        {
            cpu_time_used -= 1000000;
            cpu_time_used += (unsigned long)((1000000000 + end.tv_nsec - start.tv_nsec)/1000);
        }
        else
        {
            cpu_time_used += ((unsigned long)((end.tv_nsec-start.tv_nsec)/1000));
        }
    }
#endif
    
    //4)
    //unsigned long i;
    //for (i = 0; i < microseconds; i++)
    //{   
    //    /*each loop should delay for 1 microsecond or more.*/
    //    loop_index = 0;
    //    do {
    //        /*The NOP fakes the optimizer out so that it doesn't toss out the loop code entirely*/
    //        __asm NOP
    //    }while (loop_index++ < ((CPU_FREQ/8)+(+ ((CPU_FREQ % 8) ? 1 : 0))));/*use do loop to force at least one loop*/
    //}
    
    return ;
}

void cpldupd_printx(const char *fmt, ...)
{
    char buffer[256];
    va_list args;
    va_start (args, fmt);
    vsprintf (buffer, fmt, args);
    va_end (args);
    printf("%s",buffer);
    fflush(stdout);
    return ;
}

inline void *cpldupd_malloc(unsigned int size)
{
    return malloc(sizeof(char)*size);
}

inline void cpldupd_free(void *ptr)
{
    if(ptr != NULL) {
        free(ptr);
        ptr=NULL;
    }
    return ;
}

inline int cpldupd_tstc(void)
{
    return 0;
}

int alloc_filedata(char *filename, char **file_data)
{
    int length=0;
    *file_data=NULL;
    FILE *fp = fopen(filename, "rb");
    if(fp == NULL)
    {
        printf("Fopen %s failed\n", filename);
        return 0;
    }

    /* Get file length */
    fseek(fp, 0, SEEK_END); // seek to end of file
    length = ftell(fp); // get current file pointer
    fseek(fp, 0, SEEK_SET); // seek back to beginning of file

    if(length == 0)
    {
        printf("Zero file length\n");
        fclose(fp);
        return 0;
    }

    *file_data = (char *)malloc(sizeof(char)*length);
    if(*file_data == NULL)
    {
        printf("Malloc %d failed\n",length);
        fclose(fp);
        return 0;
    }

    fread(*file_data, sizeof(char), length, fp);
    fclose(fp);

    int i=0;
    for(i=0;i<0x30;i++)
    {
        printf("%02X ",((*file_data)[i])&0xFF);
        if((i&0xF) == 0xF)
        printf("\n");
    }

    return length;
}

void free_filedata(char *file_data)
{
    if(file_data != NULL) {
        free(file_data);
        file_data =NULL;
    }
}

/**--------------------------------
* Linux Main Function
* --------------------------------

*--------------------------------------------------------------
**/

void cpldupd_show_progress(unsigned int current_clk, 
                           unsigned int target_clk, 
                           unsigned long minisecond)
{
    static clock_t start=0;
    clock_t end=clock();
    /*Update every interval time*/
    if((end-start)*1000/CLOCKS_PER_SEC >= minisecond)
    {
        start=end;
        if(target_clk == 0)
        {
            cpldupd_printx("\n\x1B[2K\n\x1B[2K");
            cpldupd_printx("%d",current_clk);
            cpldupd_printx("\x1B[2A\r");
        }
        else
        {
            cpldupd_printx("\n\x1B[2K\n\x1B[2K");
            cpldupd_printx("%d/%d (%d%%)",current_clk,target_clk, 
                          current_clk*100/target_clk);
            cpldupd_printx("\x1B[2A\r");
        }
    }

    return;
}

void show_help(void)
{
    printf("Usage: cpldupd [option] ... \n");
    printf("cpldupd -u <dev_name> <filename> [-c cfg_name value [cfg_name value [...]]]\n");
    printf("\tprogram the device.\n");
    printf("cpldupd -p <dev_name> <TCK|TMS|TDI|ENA|TRST value ex:10000, TCK=1>\n");
    printf("\tset JTAG pin output according to the operation.\n");
    printf("cpldupd -i <dev_name>\n");
    printf("\tshow device information.\n");
    printf("cpldupd -v <dev_name>\n");
    printf("\tshow firmware version.\n");
    printf("cpldupd -V <dev_name> <filename>\n");
    printf("\tdo device verification.\n");
    printf("cpldupd -s <dev_name>\n");
    printf("\tdo jtag scan.\n");
    printf("Version:\n\t");
    printf("%s\n", CONFIG_VERSION);
    printf("%s %s\n\n", __DATE__, __TIME__);
}

/*Argument processing function*/
static int current_arg_index=0;
static char** arg_array=NULL;
static int arg_count=0;
static int setup_arg(int argc, char *argv[])
{
    current_arg_index=0;
    arg_array=argv;
    arg_count=argc;
    return 0;
}

static int release_arg(void)
{
    current_arg_index=0;
    arg_array=NULL;
    arg_count=0;
    return 0;
}

static char* get_arg_by_index(int index)
{
    if(index < arg_count)
    {
        return arg_array[index];
    }
    else
        return NULL;
}

static int is_tag_exist(char *tag)
{
    int i=0;
    for(i=0;i<arg_count;i++)
    {
        if(strcmp(tag, get_arg_by_index(i))==0)
        {
            current_arg_index=i;
            return 1;
        }
    }
    return 0;
}

static char* get_current_arg(void)
{
    return get_arg_by_index(current_arg_index);
}

static char* get_next_arg(void)
{
    if(current_arg_index < arg_count)
    {
        current_arg_index++;
        return get_current_arg();
    }
    else
        return NULL;
}

static char* get_tag_arg(char *tag)
{
    if(is_tag_exist(tag))
    {
        return get_current_arg();
    }
    return NULL;
}

/**
 * cpldupd -u <dev_name> <filename> [-c cfg_name value [cfg_name value [...]]]
 * cpldupd -p <dev_name> <pin_name> <TCK|TMS|TDI|ENA|TRST value ex:10000, TCK=1>
 * cpldupd -i <dev_name>
 **/
int main(int argc, char *argv[])
{
    int ret=0;
    
    if( argc == 1)
    {
        show_help();
        return -1;
    }

#if defined(DELAY_BY_BUSYWAIT)
    /* Since real-time policies(SCHED_FIFO or SCHED_RR) preempt CPU while using busy loop,
     * use normal schuduler with highest priority instead. */
    nice(-20);
#else
    struct sched_param param={ .sched_priority = 1 };
    pid_t pid=getpid();
    sched_setscheduler(pid, SCHED_FIFO, &param);
#endif

    setup_arg(argc,argv);
    /*
       1)Checking arg number,
       2)Passing arg to function
       3)Cache Error Return
    */
    char *dev_s=NULL;
    char *file_s=NULL;
    char *arg_s=NULL;
    char *arg_val_s=NULL;
    if( get_tag_arg("-u") != NULL )
    {
        /*1) Get Device and name arg*/
        /*2) Set Config Loop*/
        /*3) Run Update Code*/

        /*1)*/
        if( get_tag_arg("-u") != NULL)
        {
            dev_s  = get_next_arg();
            file_s = get_next_arg();

            if(dev_s == NULL)
            {
                printf("missing device argument\n");
                return -1;
            }

            if(file_s == NULL)
            {
                printf("missing file name argument\n");
                return -1;
            }
        }

        /*2)*/
        if( get_tag_arg("-c") != NULL)
        {
                arg_s = get_next_arg();
            arg_val_s = get_next_arg();
            while( (arg_s != NULL) && (arg_val_s != NULL) )
            {
                if( 0 != do_cpldupd_set_config(dev_s, arg_s, arg_val_s))
                {
                    printf("Set config failed\n");
                    return -1;
                }

                arg_s = get_next_arg();
                arg_val_s = get_next_arg();
            }

            if ((arg_s != NULL) && (arg_val_s == NULL))
            {
                printf("Missing value of config %s\n",arg_s);
                return -1;
            }
        }

        /*3)*/
        time_t tck1=time(0);
        printf("=== %s %s ===\n\n",dev_s,file_s);
        ret = do_cpldupd_update(dev_s, file_s);
        time_t tck2=time(0);
        printf("spend_time=%ds\n",(int)(tck2-tck1));
        release_arg();
    }
    else if( get_tag_arg("-p") != NULL )
    {
        char *arg_dev=get_next_arg();
        char *arg_pin=get_next_arg();
        char *arg_op=get_next_arg();

        do_cpldupd_pin_operate(arg_dev, arg_pin, arg_op);
    }
    else if( is_tag_exist("-i") )
    {
        arg_s=get_next_arg();
        /*Show Device Info*/
        do_cpldupd_show_info(arg_s);  /*if device == null, show all devices*/
    }
    else if( is_tag_exist("-v") )
    {
        arg_s=get_next_arg();
        /*Show Device Info*/
        if(arg_s == NULL)
        {
            printf("missing device argument\n");
            return -1;
        }
        do_cpldupd_show_ver(arg_s);
    }
    else if( is_tag_exist("-V") )
    {
        dev_s  = get_next_arg();
        file_s = get_next_arg();

        if(dev_s == NULL)
        {
            printf("missing device argument\n");
            return -1;
        }

        if(file_s == NULL)
        {
            printf("missing file name argument\n");
            return -1;
        }
        time_t tck1=time(0);
        printf("=== %s %s ===\n\n",dev_s,file_s);
        ret = do_cpldupd_verify(dev_s, file_s);
        time_t tck2=time(0);
        printf("spend_time=%ds\n",(int)(tck2-tck1));
        release_arg();
    }
    else if( is_tag_exist("-s") )
    {
        arg_s=get_next_arg();
        /*Show Device Info*/
        if(arg_s == NULL)
        {
            printf("missing device argument\n");
            return -1;
        }
        do_cpldupd_scan(arg_s);
    }
    else
    {
        printf("Update...??\n");
        show_help();
        return -1;
    }

    return ret;
}
