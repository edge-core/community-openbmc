/*************************************
* BMC: ASPEED, ast2600
* PIN: GPIO, I/O memory access
*

GPIO1 --> BMC_TD0
GPIO2 --> BMC_TCK
GPIO3 --> BMC_TMS
GPIO4 --> BMC_TDI


*************************************/


/*************************************/

#define AST2600_BASE_ADDRESS        (0x1E780000)
#define GPIO_DATA_VALUE_REG         (0x1E780070)
#define GPIO_DIRECTION_REG          (0x1E780074)

#define JTAG_TDO_GPIO1_MASK			(1<<1)	
#define JTAG_TCK_GPIO2_MASK			(1<<2) 
#define JTAG_TMS_GPIO3_MASK			(1<<3) 
#define JTAG_TDI_GPIO4_MASK			(1<<4)


#define CFG_GPIO_SIZE      0x200


#include <stdio.h>
#include <stdlib.h>
#include "cpldupdif.h"
#include "io_intf.h"



static unsigned int g_pin_status=0;
//static unsigned int g_pin_status=0;

int AST2600_JTAG_GPIO_open(void)
{ 
    unsigned int read_data=0;

    cpldupd_delay(100);

    if( MEM_request(AST2600_BASE_ADDRESS, CFG_GPIO_SIZE) != 0)
        return -1;

    /*Set TDI/TMS/TCK as output, TDO as input*/
    MEM_Read_32(GPIO_DIRECTION_REG, &read_data);
    read_data &= ~(JTAG_TDI_GPIO4_MASK);
    read_data |= (JTAG_TDO_GPIO1_MASK | JTAG_TCK_GPIO2_MASK | JTAG_TMS_GPIO3_MASK);
    MEM_Write_32(GPIO_DIRECTION_REG, read_data);


    /*Set TDI/TMS/TCK output to 1*/
    MEM_Read_32(GPIO_DATA_VALUE_REG, &read_data);
    read_data |= (JTAG_TDO_GPIO1_MASK | JTAG_TCK_GPIO2_MASK | JTAG_TMS_GPIO3_MASK);
    MEM_Write_32(GPIO_DATA_VALUE_REG, read_data);

    g_pin_status = read_data;


    return 0;
}

int AST2600_JTAG_GPIO_close(void)
{
    unsigned int read_data=g_pin_status;

    /*Set TDI/TMS/TCK output to 0*/
    read_data &= ~(JTAG_TDO_GPIO1_MASK | JTAG_TCK_GPIO2_MASK | JTAG_TMS_GPIO3_MASK);
    MEM_Write_32(GPIO_DATA_VALUE_REG, read_data);

    /*Set TDI/TMS/TCK/TDO as input*/
    MEM_Read_32(GPIO_DIRECTION_REG, &read_data);
    read_data &= ~(JTAG_TDO_GPIO1_MASK | JTAG_TCK_GPIO2_MASK | JTAG_TMS_GPIO3_MASK | JTAG_TDI_GPIO4_MASK);
    MEM_Write_32(GPIO_DIRECTION_REG, read_data);

    if( MEM_release(AST2600_BASE_ADDRESS, CFG_GPIO_SIZE) != 0)
        return -1;
    //printf("Wait 10 seconds to release hitless\n");
    cpldupd_delay(1000000); /*Wait for CPLD reset done then release hitless.*/
    return 0;
}

void AST2600_JTAG_GPIO_TCK(int value)
{
    unsigned read_data = g_pin_status;

    if(value != 0) 
        read_data |= JTAG_TCK_GPIO2_MASK;
    else 
        read_data &= ~JTAG_TCK_GPIO2_MASK;

    MEM_Write_32(GPIO_DATA_VALUE_REG, read_data);
    g_pin_status = read_data;

    //printf("write TCK value %d  ", value);
    //printf("read TCK data = %#08x\n", read_data);

}

void AST2600_JTAG_GPIO_TMS(int value)
{
    unsigned read_data = g_pin_status;

    if(value != 0) 
        read_data |= JTAG_TMS_GPIO3_MASK;
    else 
        read_data &= ~JTAG_TMS_GPIO3_MASK;

    MEM_Write_32(GPIO_DATA_VALUE_REG, read_data);
    g_pin_status = read_data;

    //printf("write TMS value %d  ", value);
    //printf("read TMS data = %#08x\n", read_data);

}

void AST2600_JTAG_GPIO_TDI(int value)
{
    unsigned read_data = g_pin_status;

    if(value != 0) 
        read_data |= JTAG_TDO_GPIO1_MASK;
    else 
        read_data &= ~JTAG_TDO_GPIO1_MASK;

    MEM_Write_32(GPIO_DATA_VALUE_REG, read_data);
    g_pin_status = read_data;
    
    //printf("write TDO value %d  ", value);
    //printf("read TDO data = %#08x\n", read_data);

}

int AST2600_JTAG_GPIO_TDO(void)
{
    unsigned int read_data=0;
    MEM_Read_32(GPIO_DATA_VALUE_REG, &read_data);

    //printf("read TDI data = %#08x\n", (read_data & JTAG_TDI_GPIO4_MASK));

    if ((read_data & JTAG_TDI_GPIO4_MASK) == 0)
        return 0; /*return 0 or 1*/
    else
        return 1; /*return 0 or 1*/
}

void AST2600_JTAG_GPIO_TRST(int value)
{
    return ;
}

void AST2600_JTAG_GPIO_ENA(int value)
{
	return;
}

struct JTAG_Interface AST2600_JTAG_GPIO_gpio_intf={
    
    .JtagIf_write_TCK  = AST2600_JTAG_GPIO_TCK,
    .JtagIf_write_TMS  = AST2600_JTAG_GPIO_TMS,
    .JtagIf_write_TDI  = AST2600_JTAG_GPIO_TDI,
    .JtagIf_write_TRST = AST2600_JTAG_GPIO_TRST,
    .JtagIf_write_ENA  = AST2600_JTAG_GPIO_ENA,
    .JtagIf_read_TDO   = AST2600_JTAG_GPIO_TDO,
    .JtagIf_open       = AST2600_JTAG_GPIO_open,
    .JtagIf_close      = AST2600_JTAG_GPIO_close,
};
