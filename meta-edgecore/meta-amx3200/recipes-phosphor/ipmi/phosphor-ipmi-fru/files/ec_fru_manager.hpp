#pragma once

#include <sdbusplus/bus.hpp>
#include <stdint.h>

#define  SYS_I2C_DEV_PATH_FMT "/sys/bus/i2c/devices/%d-00%x/hwmon/"
#define  SYS_HWMON_PATH_FMT   "/sys/class/hwmon/hwmon%d/"
#define  cpucpld_i2c_bus   3
#define  fpga_i2c_bus      0
#define  fpga_i2c_addr     0x60
#define  cpucpld_i2c_addr  0x21

int get_hw_version(int hwmIdx, int fruid, char * hw_version);
