#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdio.h>
#include <stdlib.h>

#include <phosphor-logging/log.hpp>
#include "writefrudata.hpp"
#include "ec_fru_manager.hpp"

using namespace phosphor::logging;

/* 2020/12/28@Michael_Shih
 * Get hard version from sysfs,
 * and convert the value. ex: fpga   : 0x1 ==> R0B
 *                            cpucpld: 0xa ==> R0A
 * Success: return 0
 * Failed : return -1
 */
int get_hw_version(int hwmIdx, int fruid, char * hw_version)
{
    int version;
    char path[80] = {0};
    char hw_ver[5];
    char fpga_ver[3][5]={"R0A", "R0B", "R01"};
    char cpld_ver[5]={0};

    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "board_ver");

    std::fstream file;
    file.open(path, std::ios::in);

    if( !file ){
        log<level::ERR>("Read file failed.");
        return -1;
    }
    while(file >> hw_ver) {
        break;
    }
    file.close();

    version = (int)strtol(hw_ver, NULL, 16);

    if( fruid == SYSTEM_FRU_ID )
    {
        strncpy(hw_version, fpga_ver[version], strlen(fpga_ver[version])+1); /*add '\0'*/
    }
    else if( fruid == CPUBOARD_FRU_ID )
    {
        sprintf(cpld_ver, "R0%X", version);
        strncpy(hw_version, cpld_ver, strlen(cpld_ver)+1); /*add '\0'*/
    }

    return 0;
}
