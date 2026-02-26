#include <getopt.h>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <array>
#include <iostream>
#include <unistd.h>
#include <assert.h>
#include <map>
#include <string>
#include <thread>
#include <config.h>
#include <systemd/sd-bus.h>
#include <phosphor-logging/elog-errors.hpp>
#include <sdbusplus/exception.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/server.hpp>
#include <sdeventplus/event.hpp>

#include "xyz/openbmc_project/Common/error.hpp"

#include <string>
#include <stdlib.h>
#include <functional>
#include <experimental/filesystem>
#include <cereal/access.hpp>
#include <cereal/cereal.hpp>
#include <sdbusplus/bus.hpp>
#include <phosphor-logging/log.hpp>
#include "config.h"
#include <time.h>
#include <dirent.h>
#include "ec_dbus_access.hpp"
#include "dcmi_power.hpp"

using namespace phosphor::logging;
using namespace sdbusplus::xyz::openbmc_project::Common::Error;
using sdbusplus::exception::SdBusError;


#define   POLL_TIME 5
#define   MAX_PSU   2
#define   MAX_LED_MEM   2
#define   LED_PSU_FAULT  0
#define   LED_PSU_NORMAL 1
#define   MAX_BUFFER_PWM   64
#define   PRESENT_STATUS   "0"

#define   PSU_STATUS_FLAG_OTHER    (1 << 0)
#define   PSU_STATUS_FLAG_CML    (1 << 1)
#define   PSU_STATUS_FLAG_TEMP    (1 << 2)
#define   PSU_STATUS_FLAG_VIN_UVF    (1 << 3)
#define   PSU_STATUS_FLAG_OUT_OCP    (1 << 4)
#define   PSU_STATUS_FLAG_OUT_OVP    (1 << 5)
#define   PSU_STATUS_FLAG_DEV_PSON    (1 << 6)
#define   PSU_STATUS_FLAG_FAN    (1 << 10)
#define   PSU_STATUS_FLAG_PWRNGD    (1 << 11)
#define   PSU_STATUS_FLAG_IN_FAULT  (1 << 13)
#define   PSU_STATUS_FLAG_PIOUT_FAULT (1 << 14)
#define   PSU_STATUS_FLAG_VOUT_FAULT (1 << 15)
#define   PSU_FLAGS_NO_INPUT  (PSU_STATUS_FLAG_VIN_UVF | PSU_STATUS_FLAG_IN_FAULT)
#define   PSU_FLAGS_ASSERT \
  (PSU_STATUS_FLAG_OTHER | PSU_STATUS_FLAG_TEMP | PSU_STATUS_FLAG_OUT_OCP | PSU_STATUS_FLAG_OUT_OVP | PSU_STATUS_FLAG_DEV_PSON \
   | PSU_STATUS_FLAG_FAN | PSU_STATUS_FLAG_PWRNGD | PSU_STATUS_FLAG_PIOUT_FAULT | PSU_STATUS_FLAG_VOUT_FAULT)

#define   PSU_ABSENT   0
#define   PSU_NO_POWER 1
#define   PSU_POWER_GD 2

#define   SYS_LED_PWR_OFF   0
#define   SYS_LED_PWR_NOPWR 1
#define   SYS_LED_PWR_PWRGD 2

const int psu_i2c_bus[MAX_PSU] = {6, 7};
const int psu_i2c_addr[MAX_PSU] = {0x58, 0x58};
const int fpga_i2c_bus = 0;
const int fpga_i2c_addr = 0x60;
const char* pwr_sys_led_member[MAX_LED_MEM] = {"fault", "normal"};

const char* PsuPresent_Fmt = "/psu%d_present";
const char* PsuPwrGd_Fmt = "/psu%d_power_good";
const char* DrvHwmPath_Fmt = "/sys/bus/i2c/devices/i2c-%d/%d-00%02x/hwmon/";

const char* PSU_date           = "/psu_mfr_date";
const char* PSU_model          = "/psu_mfr_model";
const char* PSU_hw_rev         = "/psu_mfr_revision";
const char* PSU_fw_ver         = "/psu_fw_version";
const char* PSU_fwid           = "/fwid";
const char* PSU_id             = "/psu_mfr_id";
const char* PSU_serial_number  = "/psu_mfr_serial";
const char* PSU_status_word  = "/psu_status_word";
const char* PSU_status_failure  = "/psu_status_failure";
const char* PSU_status_prefailure  = "/psu_status_prefailure";

auto objInventoryPSU_item = "xyz.openbmc_project.Inventory.Item.PowerSupply";
auto ACPower_property="ACPower";
auto FAILURE_property="FAILURE";
auto PreFAILURE_property="Predictive_FAILURE";
auto objInventoryInt_item = "xyz.openbmc_project.Inventory.Item";
auto objInventoryInt_asset = "xyz.openbmc_project.Inventory.Decorator.Asset";
auto objInventoryInt_revision = "xyz.openbmc_project.Inventory.Decorator.Revision";
auto objLedGroupInt = "xyz.openbmc_project.Led.Group";
const char* objInventoryPath_psu = "/xyz/openbmc_project/inventory/system/chassis/motherboard/powersupply%d";
const char* ledGroupPath_psu_fmt = "/xyz/openbmc_project/led/groups/psu_%s";

char fpgaHwmPath[200];
int fpgaPaLen = 0;
char psuHwmPath[MAX_PSU][200];
char psuSysLedDbusPath[MAX_LED_MEM][64];
int psuPaLen[MAX_PSU] = {0, 0};
char psuInvIdxStr[MAX_PSU][100];
int psu_present[MAX_PSU] = {0, 0};
int psu_acpower[MAX_PSU] = {0, 0};
int psu_cpld_state[MAX_PSU] = {0, 0};
int sys_power_led[MAX_PSU] = {SYS_LED_PWR_OFF, SYS_LED_PWR_OFF};
int psu_status_word[MAX_PSU] = {0, 0};
int psu_status_failure[MAX_PSU]={0,0};
int psu_status_prefailure[MAX_PSU]={0,0};

void ec_strcpy_assert(char *dst, const char *src, int assert_len)
{
    int src_len = strlen(src);

    if( src_len >= assert_len ){
        assert( 0 );
    }

    strcpy(dst, src);
}

int getDrvPath(char *path, char nodeVal[], int buf_len)
{
    FILE *io = fopen(path, "r");
    if( !io ){
        return 1;
    }
    DIR  *d;
    struct dirent *dir;
    d = opendir(path);
    if( d ){
        while ((dir = readdir(d)) != NULL){
            if( !strncmp(dir->d_name, "hwmon", 5) ){
                ec_strcpy_assert(nodeVal, dir->d_name, buf_len);
                closedir(d);
                fclose(io);
                return 0;
            }
        }
        closedir(d);
        fclose(io);
        return 3;
    }
    fclose(io);
    return 4;
}

int getDriverNode(char* path, char *nodeVal)
{
    FILE *io = fopen(path, "r");
    if( !io ){
        return 1;
    }
    int ret = std::fread(nodeVal, 1, MAX_BUFFER_PWM, io);
    fclose(io);
    if( ret <= 0 ){
        return 3;
    }
    nodeVal[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)

    return 0;
}

/*Convert date format from pmbus. ex: 1912 --> 2019-12-01 - 00:00:00*/
char *convert_timestamp_string(char* model, char* date)
{
    int year = 0, week = 0, mon = 0, day = 0;
    static char buf[40];
    struct tm tm;

    memset(&tm, 0, sizeof(struct tm));

    if( !strncmp(model, "FSH082", strlen("FSH082")) || 
        !strncmp(model, "PTT1600", strlen("PTT1600")) ||
        !strncmp(model, "CDR-6011", strlen("CDR-6011")) ||
        !strncmp(model, "PS-2302-6L", strlen("PS-2302-6L")) )
    {
        sscanf(date, "%2d%2d", &year, &week); //ex: 1927 ==> 2019, 27 weeks
        sprintf(buf, "%d%d-6", year, (week-1));
        strptime(buf, "%y%U-%w", &tm);
        strftime(buf, sizeof(buf), "%Y-%m-%d  %H:%M", &tm);
        return buf;
    }
    else if( !strncmp(model, "R1CA2122A", strlen("R1CA2122A")) ){
        sscanf(date, "%2d%2d%2d", &year, &mon, &day); //ex: 200724 ==> 2020, 07: month, 24: day
        sprintf(buf, "20%02d-%02d-%02d 00:00", year, mon, day);
        return buf;
    }
    else{
        return date;
    }
}

int update_psu_powersupply(int psuI, int acpower)
{
#if 0
    auto bus = sdbusplus::bus::new_default();
    if( acpower ){
        setboolProperty(bus, psuInvIdxStr[psuI], objInventoryPSU_item, ACPower_property, true);
    }
    else{
        setboolProperty(bus, psuInvIdxStr[psuI], objInventoryPSU_item, ACPower_property, false);
    }
#endif
    return 0;
}

int update_psu_powersupply_failure(int psuI, int failure)
{
#if 0
    auto bus = sdbusplus::bus::new_default();
    setuint64Property(bus, psuInvIdxStr[psuI], objInventoryPSU_item, FAILURE_property, failure);
#endif
    return 0;
}

int update_psu_powersupply_prefailure(int psuI, int prefailure)
{
#if 0
    auto bus = sdbusplus::bus::new_default();
    setuint64Property(bus, psuInvIdxStr[psuI], objInventoryPSU_item, PreFAILURE_property, prefailure);
#endif
    return 0;
}

int update_psu_fru(int psuI, int present)
{
    auto bus = sdbusplus::bus::new_default();

    char model[28];
    char date[28];
    char serial_num[28];
    char manu_id[28];
    char revision[8];
    int ret = 0;

    if( present ){
        ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_model,
            sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
        ret = getDriverNode(psuHwmPath[psuI], model);
        if( ret ){
            goto FX_EXIT;
        }
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "Model", model);

        ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_date,
            sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
        ret = getDriverNode(psuHwmPath[psuI], date);
        if( ret ){
            goto FX_EXIT;
        }
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "BuildDate", convert_timestamp_string(model, date));

        ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_id,
            sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
        ret = getDriverNode(psuHwmPath[psuI], manu_id);
        if( ret ){
            goto FX_EXIT;
        }
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "Manufacturer", manu_id);

        ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_serial_number,
            sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
        ret = getDriverNode(psuHwmPath[psuI], serial_num);
        if( ret ){
            goto FX_EXIT;
        }
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "SerialNumber", serial_num);

        ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_hw_rev,
            sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
        ret = getDriverNode(psuHwmPath[psuI], revision);
        if( ret ){
            goto FX_EXIT;
        }

        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_revision, "Version", revision);
        setboolProperty(bus, psuInvIdxStr[psuI], objInventoryInt_item, "Present", true);
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_item, "PrettyName", model);
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "PartNumber", model);
    }
    else{
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "BuildDate", "");
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "Manufacturer", "");
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "Model", "");
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "SerialNumber", "");
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_revision, "Version", "");

        setboolProperty(bus, psuInvIdxStr[psuI], objInventoryInt_item, "Present", false);
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_item, "PrettyName", "");
        setProperty(bus, psuInvIdxStr[psuI], objInventoryInt_asset, "PartNumber", "");
    }
FX_EXIT:
    return ret;
}

int check_psu_driver_load(int psu_idx)
{
    char dir_buf[68];
    sprintf(dir_buf, "/sys/bus/i2c/drivers/ec-common-psu/%d-%04x",
        psu_i2c_bus[psu_idx], psu_i2c_addr[psu_idx]);
    DIR* dir = opendir(dir_buf);
    if (dir) {
        /* Directory exists. */
        closedir(dir);
        return 1;
    } else if (ENOENT == errno) {
    /* Directory does not exist. */
       return errno;
    } else {
    /* opendir() failed for some other reason. */
       return 0;
    }

    return 0;
}

int update_psu_driver(int psu_idx, int add_remv)
{
    char cmd_buf[68];

    sprintf(cmd_buf, "echo %d-%04x > /sys/bus/i2c/drivers/ec-common-psu/%s",
        psu_i2c_bus[psu_idx], psu_i2c_addr[psu_idx], add_remv ? "bind" : "unbind");
    return system(cmd_buf);

    //return 0;
}

/*
    return value: 0 : PSU not present
                  1 : PSU present, power cord unplugged
                  2 : PSU get power
                 -1 : system file does not exist
 */
int chk_psu_state(int psuIdx)
{
    char nodeBuf[20];
    char nodeStatus[4];

    sprintf(nodeBuf, PsuPresent_Fmt, psuIdx+1);
    ec_strcpy_assert(&fpgaHwmPath[fpgaPaLen], nodeBuf,
        sizeof(fpgaHwmPath) - fpgaPaLen);
    if( getDriverNode(fpgaHwmPath, nodeStatus) ){
        return -1;
        }
    if( strncmp(nodeStatus, PRESENT_STATUS, 1) ) {
        return PSU_ABSENT;
    }

    sprintf(nodeBuf, PsuPwrGd_Fmt, psuIdx+1);
    ec_strcpy_assert(&fpgaHwmPath[fpgaPaLen], nodeBuf,
        sizeof(fpgaHwmPath) - fpgaPaLen);
    if( getDriverNode(fpgaHwmPath, nodeStatus) ){
        return -1;
    }
    if( !strncmp(nodeStatus, "0", 1) ) {
        return PSU_NO_POWER;
    }
    return PSU_POWER_GD;
}

/*
    return value : 1 => fpga hwmon driver does not bind
                   0 => successful
 */
int get_fpga_path(void)
{
    char fpgaPath[12];
    sprintf(fpgaHwmPath, DrvHwmPath_Fmt, fpga_i2c_bus, fpga_i2c_bus, fpga_i2c_addr);
    if( getDrvPath(fpgaHwmPath, fpgaPath, sizeof(fpgaPath)) ){
        return 1;
    }
    strcat(fpgaHwmPath, fpgaPath);
    fpgaPaLen = strlen(fpgaHwmPath);
    return 0;
}

/*
    return value : 1 => psu hwmon driver does not bind
                   0 => successful
 */
int get_psu_path(int psuI)
{
    char psuPath[12];
    sprintf(psuHwmPath[psuI], DrvHwmPath_Fmt, psu_i2c_bus[psuI], psu_i2c_bus[psuI], psu_i2c_addr[psuI]);
    if( getDrvPath(psuHwmPath[psuI], psuPath, sizeof(psuPath)) ){
        psuPaLen[psuI] = 0;
        return 1;
    }
    strcat(psuHwmPath[psuI], psuPath);
    psuPaLen[psuI] = strlen(psuHwmPath[psuI]);
    return 0;
}

int assert_sys_power_led(int memIdx, bool asserted)
{
    auto bus = sdbusplus::bus::new_default();

    setboolProperty(bus, psuSysLedDbusPath[memIdx], objLedGroupInt, "Asserted", asserted);
    return 0;
}

void set_system_power_led(int power_led_status)
{
    switch( power_led_status ){
    case SYS_LED_PWR_OFF:
        assert_sys_power_led(LED_PSU_FAULT, false);
        assert_sys_power_led(LED_PSU_NORMAL, false);
        break;
    case SYS_LED_PWR_NOPWR:
        assert_sys_power_led(LED_PSU_NORMAL, false);
        assert_sys_power_led(LED_PSU_FAULT, true);
        break;
    case SYS_LED_PWR_PWRGD:
        assert_sys_power_led(LED_PSU_FAULT, false);
        assert_sys_power_led(LED_PSU_NORMAL, true);
        break;
    }
    return;
}

int update_sys_power_led_var(int psuI)
{
    if( psu_cpld_state[psuI] == PSU_ABSENT ){
        if( sys_power_led[psuI] != SYS_LED_PWR_NOPWR ){
            sys_power_led[psuI] = SYS_LED_PWR_NOPWR;
	    return 1;
        }
        return 0;
    }

    if( psu_status_word[psuI] & PSU_FLAGS_NO_INPUT ){
        if( sys_power_led[psuI] != SYS_LED_PWR_NOPWR ){
            sys_power_led[psuI] = SYS_LED_PWR_NOPWR;
	    return 1;
        }
        return 0;
    }

    if( (psu_status_word[psuI] & PSU_FLAGS_ASSERT) || (psu_cpld_state[psuI] != PSU_POWER_GD) ){
        if( sys_power_led[psuI] != SYS_LED_PWR_NOPWR ){
            sys_power_led[psuI] = SYS_LED_PWR_NOPWR;
	    return 1;
        }
        return 0;
    }

    if( sys_power_led[psuI] != SYS_LED_PWR_PWRGD ){
        sys_power_led[psuI] = SYS_LED_PWR_PWRGD;
	return 1;
    }
    return 0;
}

int get_psu_word_status(int psuI)
{
    char status_word[28];
    int ret = 0;
    ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_status_word,
        sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
    ret = getDriverNode(psuHwmPath[psuI], status_word);
    if( ret ){
        get_psu_path(psuI);
        psu_status_word[psuI] = PSU_FLAGS_ASSERT;
        return ret;
    }
    psu_status_word[psuI] = strtol(status_word, NULL, 16);
    return 0;
}

int get_psu_word_failure(int psuI)
{
    char status_failure[28];
    int ret = 0;
    ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_status_failure,
        sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
    ret = getDriverNode(psuHwmPath[psuI], status_failure);
    if( ret ){
        get_psu_path(psuI);
        return ret;
    }
    psu_status_failure[psuI] = strtol(status_failure, NULL, 16);
    return 0;
}

int get_psu_word_prefailure(int psuI)
{
    char status_prefailure[28];
    int ret = 0;
    ec_strcpy_assert(&psuHwmPath[psuI][psuPaLen[psuI]], PSU_status_prefailure,
        sizeof(psuHwmPath[psuI]) - psuPaLen[psuI]);
    ret = getDriverNode(psuHwmPath[psuI], status_prefailure);
    if( ret ){
        get_psu_path(psuI);
        return ret;
    }
    psu_status_prefailure[psuI] = strtol(status_prefailure, NULL, 16);
    return 0;
}

void check_psu_status(void)
{
    int ret = 0;
    int updateFlag = 0;

    for( int psuI=0; psuI<MAX_PSU; psuI++ ){
        psu_cpld_state[psuI] = chk_psu_state(psuI);
        if( psu_cpld_state[psuI] < 0 ){
            get_fpga_path();
            break;
        }
        if( psu_cpld_state[psuI] == PSU_ABSENT ) {
            if( psu_present[psuI] ){
                update_psu_driver(psuI, 0);
                update_psu_fru(psuI, 0);
                psu_present[psuI] = 0;
                log<level::INFO>("PSU module is not present.", entry("INDEX=%d", psuI+1));
            }
            if( update_sys_power_led_var(psuI) ){
                updateFlag = 1;
            }
        }
        else{
            if( !psu_present[psuI] ){
                update_psu_driver(psuI, 1);
                usleep(500000);
                get_psu_path(psuI);
                ret = update_psu_fru(psuI, 1);
                if( ret ){
                    goto FX_EXIT;
                }
                psu_present[psuI] = 1;
                log<level::INFO>("PSU module is present.", entry("INDEX=%d", psuI+1));
            }
            if(psu_cpld_state[psuI] == PSU_NO_POWER){
                if( psu_acpower[psuI] )
                {
                    log<level::INFO>("PSU power is off.", entry("INDEX=%d", psuI+1));
                    update_psu_powersupply(psuI, 0);
                    psu_acpower[psuI]=0;
                }
            }
            else{
                if( !psu_acpower[psuI] )
                {
                    /*need reload driver again, verify psu line status*/
                    if(check_psu_driver_load(psuI)==1)
                        update_psu_driver(psuI, 0);
                    usleep(500000);
                    update_psu_driver(psuI, 1);
                    usleep(500000);
                    log<level::INFO>("PSU power is good.", entry("INDEX=%d", psuI+1));
                    update_psu_powersupply(psuI, 1);
                    psu_acpower[psuI]=1;
                }
            }
            get_psu_word_status(psuI);
            get_psu_word_failure(psuI);
            get_psu_word_prefailure(psuI);
            update_psu_powersupply_failure(psuI,psu_status_failure[psuI]);
            update_psu_powersupply_prefailure(psuI,psu_status_prefailure[psuI]);
            if( update_sys_power_led_var(psuI) ){
                updateFlag = 1;
            }
        }
    }
    if( updateFlag ){
        int lightLed = SYS_LED_PWR_NOPWR;
        for( int psuI=0; psuI<MAX_PSU; psuI++ ){
            if( sys_power_led[psuI] == SYS_LED_PWR_PWRGD ){
                lightLed = SYS_LED_PWR_PWRGD;
            }
            else{
                lightLed = SYS_LED_PWR_NOPWR;
                break;
            }
        }
        set_system_power_led(lightLed);
    }
FX_EXIT:
    return;
}

int assign_psu_state(int psuI)
{
    psu_cpld_state[psuI] = chk_psu_state(psuI);
    sys_power_led[psuI] = SYS_LED_PWR_NOPWR;
    if( !psuI ){
        set_system_power_led(SYS_LED_PWR_OFF);
    }
    if( psu_cpld_state[psuI] == PSU_ABSENT ){
        update_psu_driver(psuI, 0);
        update_psu_fru(psuI, 0);
        psu_present[psuI] = 0;
        psu_acpower[psuI]=0;
    }
    else{
        if( !psuPaLen[psuI] ){
            return -1;
        }
        psu_present[psuI] = 1;
        update_psu_fru(psuI, 1);
        if(psu_cpld_state[psuI] == PSU_NO_POWER){
            psu_acpower[psuI]=0;
            update_psu_powersupply(psuI,0);
        }
        else{
            psu_acpower[psuI]=1;
            update_psu_powersupply(psuI,1);
        }
    }
    return psu_cpld_state[psuI];
}

int main(int argc, char** argv)
{
    using namespace phosphor::logging;

    int psuI = 0, memI = 0;

    if( get_fpga_path() ){
        return 1;
    }
    for( memI=0; memI<MAX_LED_MEM; memI++ ){
        sprintf(psuSysLedDbusPath[memI], ledGroupPath_psu_fmt, pwr_sys_led_member[memI]);
    }
    for( psuI=0; psuI<MAX_PSU; psuI++ ){
        int status = 0;
        sprintf(psuInvIdxStr[psuI], objInventoryPath_psu, psuI);
        get_psu_path(psuI);
        status = assign_psu_state(psuI);
        if( status < 0 ){
            return 2;
        }
    }

    std::thread thrd1(dcmi_power_dbus_updater);
    sleep(POLL_TIME);
    while (true)
    {
        check_psu_status();
        sleep(POLL_TIME);
    }
    return 0;

    /*return event.loop();*/
}
