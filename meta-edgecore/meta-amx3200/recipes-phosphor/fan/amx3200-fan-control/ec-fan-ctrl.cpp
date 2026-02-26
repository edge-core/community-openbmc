#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <ctime>
#include <fstream>
#include <algorithm>
#include <map>
#include <linux/watchdog.h>
#include <phosphor-logging/log.hpp>
#include <phosphor-logging/elog.hpp>
#include <phosphor-logging/elog-errors.hpp>
#include <nlohmann/json.hpp>
#include <sys/sysinfo.h>
#include "dbus_access.hpp"
#include "ec-fan-ctrl.hpp"

constexpr auto EC_CRITICAL_DATA_FILE = "/run/initramfs/rw/cow/edgecore/critical_log";
constexpr auto EC_SENSOR_VALUE_INTF = "xyz.openbmc_project.Sensor.Value";
constexpr auto EC_SENSOR_TEMP_PATH = "/xyz/openbmc_project/sensors/temperature/";
constexpr auto EC_SENSOR_VALUE_PROP = "Value";
constexpr auto EC_SENSOR_SCALE_PROP = "Scale";
auto objLedGroupInt = "xyz.openbmc_project.Led.Group";
auto objInventoryInt = "xyz.openbmc_project.Inventory.Item";
constexpr auto EC_INV_PRESENT_PROP = "Present";
const char* fan_sys_led_member[MAX_LED_MEM] = {"fault", "normal", "error"};
const char* ledGroupPath_fan_fmt = "/xyz/openbmc_project/led/groups/fan_%s";
const char* objInvPath_fan_fmt = "/xyz/openbmc_project/inventory/system/chassis/motherboard/fan%d";
char fanSysLedDbusPath[MAX_LED_MEM][64];
char fanInventoryDbusPath[FAN_NUMBER_MAX][100];
bool fanModulePresent[FAN_NUMBER_MAX] = {true};

char fan_hwm_path[80];
int fan_hwm_sysfs_Idx = -1;
char temp_obj_path[80];
int temp_obj_Idx = -1;
int thermal_chk_num = -1;
int sensorError_logFlag[12] = {0};
int sensorAbove_logFlag[12] = {0};
int sensorBelow_logFlag[12] = {0};
temp_sensor_threshold_t *temp_sensor_threshold_plan = NULL;
int aboveThreshold = 0, belowThreshold = 0;
int PwmLevel[LEVEL_MAX] = {0};
int LevelNumber = LEVEL_MAX;
int fanFullPwm = LEVEL_MAX;
int sys_fan_led = SYS_LED_FAN_OFF;
int shutdown_retry[12] = {0};
int shutdown_type[12] = {0};
int terminating = 0;
int wtd_fd = -1;
int __ec_fan_dbg__ = 0;
int virtual_sensor_set_interval = 300;
int shutdown_sled_idx[12] = {-1};
int sensor_sled_shutdown_status[12] = {0};

using namespace std;

void ec_strcpy_assert(char *dst, const char *src, int assert_len)
{
    int src_len = strlen(src);

    if( src_len >= assert_len ){
        assert( 0 );
    }

    strcpy(dst, src);
}

int present_fan_module_dbus(int modIdx, bool present)
{
    auto bus = sdbusplus::bus::new_default();

    setboolProperty(bus, fanInventoryDbusPath[modIdx], objInventoryInt, EC_INV_PRESENT_PROP, present);
    return 0;
}

int update_fan_present_dbus(int modIdx, bool present)
{
    if( fanModulePresent[modIdx] != present ){
        fanModulePresent[modIdx] = present;
        present_fan_module_dbus(modIdx, present);
    }
    return 0;
}

int assert_sys_fan_led(int memIdx, bool asserted)
{
    auto bus = sdbusplus::bus::new_default();

    setboolProperty(bus, fanSysLedDbusPath[memIdx], objLedGroupInt, "Asserted", asserted);
    return 0;
}

int set_system_fan_led(int status)
{
    switch( status ){
    case SYS_LED_FAN_OFF:
        assert_sys_fan_led(LED_MEM_FAULT, false);
        assert_sys_fan_led(LED_MEM_NORMAL, false);
        break;
    case SYS_LED_FAN_NOOP:
        assert_sys_fan_led(LED_MEM_NORMAL, false);
        assert_sys_fan_led(LED_MEM_FAULT, true);
        break;
    case SYS_LED_FAN_OPER:
        assert_sys_fan_led(LED_MEM_FAULT, false);
        assert_sys_fan_led(LED_MEM_NORMAL, true);
        break;
    }
    return 0;
}

int update_sys_fan_led(int status)
{
    if( sys_fan_led != status ){
        sys_fan_led = status;
        set_system_fan_led(sys_fan_led);
    }
    return 0;
}

/********************************************************
 * Function: get_sensor_hwmon_idx
 * Return value: val = hwmon index
 *                -1 = failed case
 * Date: 2020/03/10
*********************************************************/
int get_sensor_hwmon_idx(int i2c_bus, int i2c_sensor_addr)
{
    char  path[80];
    sprintf(path, SYS_I2C_DEV_PATH_FMT, i2c_bus, i2c_sensor_addr);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    DIR  *dirPtr;
    struct dirent *dir;
    dirPtr = opendir(path);
    int hwmIdx;
    if( dirPtr ){
        while ((dir = readdir(dirPtr)) != NULL){
            if( strstr(dir->d_name, "hwmon") ){
                sscanf(dir->d_name, "hwmon%d", &hwmIdx);
                closedir(dirPtr);
                fclose(io);
                return hwmIdx;
            }
        }
        closedir(dirPtr);
        fclose(io);
        return -1;
    }
    fclose(io);
    return -1;
}

/****************************************************************
 * Function: set_fan_pwm
 * Return value: val = 0 ~ 15
 * HW Spec val := FAN_RPM_REG_PERCENT_50_VAL  ( 50% duty-cycle)
 *                FAN_RPM_REG_PERCENT_75_VAL  ( 75% duty-cycle)
 *                FAN_RPM_REG_PERCENT_100_VAL (100% duty-cycle)
 * Date: 2020/03/10
*****************************************************************/
int set_fan_id_pwm(int hwmIdx, int fan_idx, int pwm_reg)
{
    char fan_pwm_s[20];
    sprintf(fan_pwm_s, "fan%d_pwm_reg", fan_idx + 1);
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], fan_pwm_s,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "w");
    if( !io ){
        return -1;
    }
    int ret = fprintf(io, "%d\n", pwm_reg);
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -2;
    }
    return 0;
}

int set_fan_pwm(int hwmIdx, int pwm_reg)
{
    int i = 0, ret;
    while( i < (2*FAN_NUMBER_MAX) ){
        set_fan_id_pwm(hwmIdx, i++, pwm_reg);
    }
    return 0;
}

int get_temp_timestamp(int hwmIdx, int& timestamp)
{
    int value;

    timestamp = 0;
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], "temp_stamp",
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        return -1;
    }
    int ret = fscanf(io, "%d\n", &value);
    fclose(io);
    if( ret > 0 ){
        timestamp = value;
        return 0;
    }
    else{
        return -2;
    }
}

long get_machine_uptime()
{
    struct sysinfo s_info;
    int error = sysinfo(&s_info);
    if(error == 0)
    {
        return s_info.uptime;
    }
    return 0;
}

int get_fan_pwm(int& hwmIdx, int& pwm_reg)
{
    int value;
    const int fan_idx = 0;
    char fan_pwm_s[20];
    sprintf(fan_pwm_s, "fan%d_pwm_reg", fan_idx + 1);
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], fan_pwm_s,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        hwmIdx = -1;
        return -1;
    }
    int ret = fscanf(io, "%d\n", &value);
    fclose(io);
    if( ret > 0 ){
        pwm_reg = value;
        return 0;
    }
    else{
        hwmIdx = -1;
        return -2;
    }
}

static char *time_the_current(void)
{
    static char time_stamp_str[80];

    struct timeval tv;
    time_t t;
    int len = 0;
    struct tm *info;

    gettimeofday(&tv, NULL);
    t = tv.tv_sec;

    info = localtime(&t);
    sprintf(time_stamp_str, "%s", asctime (info));

    len = strlen(time_stamp_str);
    if( time_stamp_str[len-1] == '\n' ||
        time_stamp_str[len-1] == '\r' ) {
        time_stamp_str[len-1] = '\0';
    }

    return time_stamp_str;
}

int save_critical_data(int type)
{
    FILE *io = fopen(EC_CRITICAL_DATA_FILE, "a");
    char messag[40];
    if( !io ){
        return -1;
    }
    switch( type ){
    case PERSISTENT_DATA_START_FAN_CTRL:
        strcpy(messag, "ec-fan-ctrl: daemon started");
        break;
    case PERSISTENT_DATA_STOP_FAN_CTRL:
        strcpy(messag, "ec-fan-ctrl: daemon stopped");
        break;
    default:
        return -1;
    }

    fprintf(io, "%s %s\n", time_the_current(), messag);
    fclose(io);
    return 0;
}

/****************************************************************
 * Function: set_watchdog_enable
 * Return value:
 * Date: 2020/09/01
*****************************************************************/
int set_watchdog_enable(int enable, int timeout)
{
    int ret = 0;
    char magic;

    if( enable ){
        wtd_fd = open(WATCHDOG_DEV, O_RDWR);
        if (wtd_fd == -1) {
            phosphor::logging::log<phosphor::logging::level::ERR>("/dev/watchdog0 device open fail!");
            return -1;
        }
        ioctl(wtd_fd, WDIOC_SETTIMEOUT, &timeout);
        magic = '1';
        ret = write(wtd_fd, &magic, 1);
        if( ret != 1 ){
            phosphor::logging::log<phosphor::logging::level::ERR>("/dev/watchdog0 enable fail!");
            return -1;
        }
    }
    else{
        if( wtd_fd == -1 ){
            return -1;
        }
        magic = 'V';
        ret = write(wtd_fd, &magic, 1);
        if( ret != 1 ){
            phosphor::logging::log<phosphor::logging::level::ERR>("/dev/watchdog0 disable fail!");
            return -1;
        }
        close(wtd_fd);
    }

    return 0;
}

/****************************************************************
 * Function: ping_watchdog
 * Return value:
 * Date: 2020/09/01
*****************************************************************/
int ping_watchdog(void)
{
    if( wtd_fd != -1 ){
        ioctl(wtd_fd, WDIOC_KEEPALIVE, 0);
    }
    return 0;
}

/********************************************************
 * Function: fan_module_present
 * Return value: 1 = insert
 *               0 = no insert
 *              -1 = error case
 * Date: 2020/03/10
*********************************************************/
int fan_module_present(int& hwmIdx, int fanIdx)
{
    int present = 1;
    char field[20];
    sprintf(field, "fan%d_Presence", fanIdx);
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], field,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        hwmIdx = -1;
        return 0;
    }
    int ret = fscanf(io, "%d", &present);
    fclose(io);
    if( ret > 0 ){
        return present;
    }
    else{
        return 0;
    }
}

/********************************************************
 * Function: fan_mask_present
 * Return value: 1 = insert
 *               0 = no insert
 *              -1 = error case
 * Date: 2020/03/10
*********************************************************/
int fan_mask_present(int& hwmIdx)
{
    int present = 0;
    const char field[20] = "mask_Presence";
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], field,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        hwmIdx = -1;
        return 0;
    }
    int ret = fscanf(io, "0x%x", &present);
    fclose(io);
    if( ret > 0 ){
        return present;
    }
    else{
        return 0;
    }
}

/********************************************************
 * Function: fan_module_speed
 * Return value: Get fan speed(RPM) value
 *               ex: 5500 rpm
 * Date: 2020/03/10
*********************************************************/
int fan_module_speed(int hwmIdx, int fanid)
{
    int speed = 0;
    char field[20];
    sprintf(field, "fan%d_input", fanid);
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], field,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        return 0;
    }
    int ret = fscanf(io, "%d", &speed);
    fclose(io);
    if( ret > 0 ){
        return speed;
    }
    else{
        return 0;
    }
}

/********************************************************
 * Function: fan_module_pgd_status
 * Return value: Get fan power good status
 *               1: good, 0: bad
 * Date: 2021/12/20
*********************************************************/
int fan_module_pgd_status(int hwmIdx, int fanid)
{
    int status = 0;
    char field[20];
    sprintf(field, "fan%d_pgd", fanid);
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], field,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        return 0;
    }
    int ret = fscanf(io, "%d", &status);
    fclose(io);
    if( ret > 0 ){
        return status;
    }
    else{
        return 0;
    }
}

/********************************************************
 * Function: fan_mask_pgd_status
 * Return value: Get fan power good status
 *               1: good, 0: bad
 * Date: 2021/12/20
*********************************************************/
int fan_mask_pgd_status(int hwmIdx)
{
    int status = 0;
    const char field[20] = "mask_pgd";
    ec_strcpy_assert(&fan_hwm_path[fan_hwm_sysfs_Idx], field,
        sizeof(fan_hwm_path) - fan_hwm_sysfs_Idx);
    FILE *io = fopen(fan_hwm_path, "r");
    if( !io ){
        return 0;
    }
    int ret = fscanf(io, "0x%x", &status);
    fclose(io);
    if( ret > 0 ){
        return status;
    }
    else{
        return 0;
    }
}

/********************************************************
 * Function: fan_board_pgd_status
 * Return value: Get fan power good status
 *               1: good, 0: bad
 * Date: 2021/12/20
*********************************************************/
int fan_board_pgd_status(int hwmIdx)
{
    const int status = 1;

    return status;
}

/********************************************************
 * Function: get_fan_inventory_dbus_present
 * Return value: Get present by dbus fan inventory index,
 *               ex: 0(=absent)
 *               -1: Get present failed.
 * Date: 2022/04/14
*********************************************************/
int get_fan_inventory_dbus_present(int modIdx)
{
    auto bus = sdbusplus::bus::new_default();
    try
    {
        fanModulePresent[modIdx] = getboolProperty(bus, fanInventoryDbusPath[modIdx], objInventoryInt, EC_INV_PRESENT_PROP);
    }
    catch (std::exception& e)
    {
        phosphor::logging::log<phosphor::logging::level::ERR>("Get fan module error.");
        return -1;
    }
    return 0;
}

/********************************************************
 * Function: get_temp_dbus_value
 * Return value: Get temperature by dbus sensor name,
 *               ex: 28000(=28 degree C)
 *               -1: Get temperature failed.
 * Date: 2020/03/10
*********************************************************/
int get_temp_dbus_value(char* sensorName, int& value)
{
    auto bus = sdbusplus::bus::new_default();
    ec_strcpy_assert(&temp_obj_path[temp_obj_Idx], sensorName,
        sizeof(temp_obj_path) - temp_obj_Idx);
    try
    {
        int value_d = static_cast<int>( std::get<double>(
			getProperty(bus, temp_obj_path, EC_SENSOR_VALUE_INTF, EC_SENSOR_VALUE_PROP)) );

        value = value_d;

    }
    catch (std::exception& e)
    {
        phosphor::logging::log<phosphor::logging::level::ERR>("Get temperature error.");
        return -1;
    }
    return 0;
}

static constexpr char const* ipmiSELPath = "/xyz/openbmc_project/Logging/IPMI";
static constexpr char const* ipmiSELAddInterface =
    "xyz.openbmc_project.Logging.IPMI";

static const std::string power_unit_path = "/xyz/openbmc_project/inventory/system/chassis/motherboard/power_unit";

/********************************************************
 * Function: mainboard shutdown create sel log function
 * Date: 2023/06/1
*********************************************************/
int mainboard_shutdown_sel_create()
{
    uint16_t generatorID=0x20;
    bool assert = true;
    std::string sensorPath=power_unit_path;
    std::string sensorType="PowerUnit";
    //uint8_t sensorType=0x9; // power unit
    uint8_t sensorNumber=0x1; // power unit id
    uint8_t data[3]={0};
    size_t count=3;
     char hex_string[20];

    std::vector<uint8_t> eventData(data, data+count);


    sprintf(hex_string, " #0x%02x", sensorNumber);
    std::string type_str = sensorType+hex_string;
    auto bus = sdbusplus::bus::new_default();
    std::string service =
        getService(bus, ipmiSELPath, ipmiSELAddInterface);

    auto method = bus.new_method_call(service.c_str(), ipmiSELPath,
                                      ipmiSELAddInterface, "IpmiSelAdd");
    method.append(type_str, sensorPath, eventData, assert,
                    generatorID);

    try
    {
        bus.call(method);
    }
    catch (sdbusplus::exception_t& e)
    {
        phosphor::logging::log<phosphor::logging::level::ERR>(e.what());
        return -1;
    }
    return 0;

}

/********************************************************
 * Function: mainboard_shutdown
 * Shutdown set value: 0 = shutdown mainboard power
 *                     1 = no shutdown mainboard power
 * Comment: Set 0 to FPGA offset 0x4, bit1
 * Date: 2021/12/23
*********************************************************/
const char *shutdown_reason[4] = {
    "Invalid", "Sensor_Error", "High_Temp", "Low_Temp"
};

int shutdown_mainboard(int& retry, int const type, int sensorIdx)
{
    const int value = 0;
    int ret = 0, now_data;
    int hwmIdx = -1, shutdown_val = 0;
    char path[30]={0};
    char shutdown_sysfs[20];
    char sysfs[50]={0};
    FILE *io = NULL;

    if( shutdown_type[sensorIdx] != type ){
        if( type == SHUTDOWN_TYPE_NO_SENSOR ){ /* consider the case hi-temp shutdown retry, suddenly detect no sensors */
            retry = 0;
        }
        shutdown_type[sensorIdx] = type;
    }

    if( shutdown_sled_idx[sensorIdx] == -1 ){
        return 1;
    }

// modify retry count
    if( retry < SHUTDOWN_RETRY_TIMES ){
        retry++;
    }
    if( retry != SHUTDOWN_RETRY_TIMES ){
        return 1;
    }

#ifdef _WITH_SHUTDOWN_
// do reset action
    hwmIdx = get_sensor_hwmon_idx(fpga_i2c_bus, fpga_i2c_addr);
    if(hwmIdx < 0) {
        return -1;
    }

    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(shutdown_sysfs, "sled%d_power", sensorIdx + 1);
    sprintf(sysfs, "%s%s", path, shutdown_sysfs);
    io = fopen(sysfs, "r");
    if( !io ){
        return -1;
    }
    ret = fscanf(io, "%d\n", &now_data);
    fclose(io);
    if( ret > 0 ){
        if( now_data == value ){
            return 0;
        }
    }
    else{
        return -1;
    }

    char log_str[72];
    sprintf(log_str, "SLED%d is shutdowned by fan controller(%s).", sensorIdx+1, shutdown_reason[type]);
    phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
    fprintf(stdout, "\nSLED%d will shutdown(%s) after %d seconds...\n", sensorIdx+1, shutdown_reason[type], SLEEP_TIME);
    mainboard_shutdown_sel_create();

    sleep(SLEEP_TIME);
    io = fopen(sysfs, "w");
    if( !io ){
        return -1;
    }
    ret = fprintf(io, "%d\n", 0);
    fclose(io);
    // virtual_sensor_set_interval = 0;
    sensor_sled_shutdown_status[sensorIdx] = 1;
    shutdown_sled_idx[sensorIdx] = -1;
    retry = 0;
    shutdown_retry[sensorIdx] = 0;
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
#else
    return 0;
#endif /* _WITH_SHUTDOWN_ */
}

int shutdown_reset_flag(int type, int sensorIdx)
{
    if( type == SHUTDOWN_TYPE_ABSOLUTE ){
        shutdown_retry[sensorIdx] = 0;
        shutdown_type[sensorIdx] = 0;
    }
    else if( shutdown_type[sensorIdx] == type ){
        shutdown_retry[sensorIdx] = 0;
        shutdown_type[sensorIdx] = 0;
    }
    return 0;
}

/***********************************************************************
 * Function: thermal_sensor_check_policy
 * Return value: 0 = All sensor is good.
 *               1 = Thermal sensor(LM75), at least one sensor is good.
 *              -1 = Thermal sensor(LM75), all sensor read error,
 *                   need to shutdown mainboard power immediately.
 * Date: 2020/03/10
************************************************************************/
int thermal_sensor_check_policy(int level, int hwmonIdx)
{
    int i = 0, degree = 0, error_flag = 0, ret = 0;
    int timestamp, machine_uptime;
    char log_str[200];
    temp_sensor_threshold_t *pThreshold = NULL;

    pThreshold = temp_sensor_threshold_plan;

    aboveThreshold = belowThreshold = 0;
    machine_uptime = get_machine_uptime();
    get_temp_timestamp(hwmonIdx, timestamp);

    for(i=0; i<thermal_chk_num; i++) {
        ret = get_temp_dbus_value(pThreshold[i].sensorName, degree);
        if(ret < 0) {
            if( __ec_fan_dbg__ ) {
                printf("idx:%d thermal %s get value error!\n", i, pThreshold[i].sensorName);
            }
            if( !sensorError_logFlag[i] ){
                sensorError_logFlag[i] = 1;
                sprintf(log_str, "idx:%d get sensor %s error.", i, pThreshold[i].sensorName);
                phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
            }
            error_flag++;
            continue;
        }
        if( !timestamp ){ /*  */
            if( __ec_fan_dbg__ ) {
                printf("idx:%d thermal %s temperature not set yet!\n", i, pThreshold[i].sensorName);
            }
            if( !sensorError_logFlag[i] ){
                sensorError_logFlag[i] = 1;

                sprintf(log_str, "idx:%d sensor %s temperature not set.", i, pThreshold[i].sensorName);
                phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
            }
            error_flag++;
            continue;
        }
        if( machine_uptime && ((machine_uptime - timestamp) > virtual_sensor_set_interval) ){
            if( __ec_fan_dbg__ ) {
                printf("idx:%d thermal %s get value out of timestamp:%d, now:%d, temp:%d!\n",
                       i, pThreshold[i].sensorName, timestamp, machine_uptime, degree);
            }
            if( !sensorError_logFlag[i] ){
                sensorError_logFlag[i] = 1;

                sprintf(log_str, "idx:%d sensor %s get value out of timestamp:%d, now:%d, temp:%d",
                    i, pThreshold[i].sensorName, timestamp, machine_uptime, degree);
                phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
            }
            error_flag++;
            continue;
        }
        sensorError_logFlag[i] = 0;

        if( __ec_fan_dbg__ ) {
            if( degree > pThreshold[i].level_threshold[level].rise_temp ){
                printf("idx:%d thermal %s get value:%d, top temp(%d), level:%d.\n", i,
                    pThreshold[i].sensorName, degree, pThreshold[i].level_threshold[level].rise_temp, level);
            }
            if( degree < pThreshold[i].level_threshold[level].fall_temp ){
                printf("idx:%d thermal %s get value:%d, bottom temp(%d), level:%d.\n", i,
                    pThreshold[i].sensorName, degree, pThreshold[i].level_threshold[level].fall_temp, level);
            }
        }
        if( degree > pThreshold[i].level_threshold[level].rise_temp ){
            if( !sensorAbove_logFlag[i] ){
                sensorAbove_logFlag[i] = 1;

                sprintf(log_str, "idx:%d sensor %s get temp:%d out of top value:%d, level:%d.",
                    i, pThreshold[i].sensorName, degree, pThreshold[i].level_threshold[level].rise_temp, level);
                phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
            }
            if( level == (LevelNumber-1) ){
                if( shutdown_sled_idx[i] == -1 ){
                    if( !sensor_sled_shutdown_status[i] ){
                        shutdown_sled_idx[i] = i;
                    }
                }
                shutdown_mainboard(shutdown_retry[i], SHUTDOWN_TYPE_HI_TEMP, i); /* high temperature shutdown */
            }
        }
        else{
            sensorAbove_logFlag[i] = 0;
            if( level == (LevelNumber-1) ){
                shutdown_reset_flag(SHUTDOWN_TYPE_HI_TEMP, i);
            }
        }
        aboveThreshold += (degree > pThreshold[i].level_threshold[level].rise_temp);

	if( degree < pThreshold[i].level_threshold[level].fall_temp ){
            if( !sensorBelow_logFlag[i] ){
                sensorBelow_logFlag[i] = 1;

                sprintf(log_str, "idx:%d sensor %s get temp:%d beneath of bottom value:%d, level:%d.",
                    i, pThreshold[i].sensorName, degree, pThreshold[i].level_threshold[level].fall_temp, level);
                phosphor::logging::log<phosphor::logging::level::ERR>(log_str);
            }
            if( level == 0 ){
                if( shutdown_sled_idx[i] == -1 ){
                    if( !sensor_sled_shutdown_status[i] ){
                        shutdown_sled_idx[i] = i;
                    }
                }
                shutdown_mainboard(shutdown_retry[i], SHUTDOWN_TYPE_LO_TEMP, i); /* low temperature shutdown */
            }
        }
        else{
            sensorBelow_logFlag[i] = 0;
            if( level == 0 ){
                shutdown_reset_flag(SHUTDOWN_TYPE_LO_TEMP, i);
            }
        }
        belowThreshold += (degree < pThreshold[i].level_threshold[level].fall_temp);
    }

    if(!error_flag) {
        return THERMAL_SENSOR_NORMAL;
    }
    else if( error_flag == thermal_chk_num ){
        return THERMAL_SENSOR_ERROR;
    }
    else {
        return THERMAL_SENSOR_ABNORMAL;
    }
}

void terminateHandler(int sig)
{
    terminating = 1;
}

int load_fanctrl_conf(void)
{
    int i, j;
    char field_na[28];
    std::ifstream ctrlFile("/usr/share/edgecore/ec-fan-ctrl.json");
    if (!ctrlFile.is_open() ){
        phosphor::logging::log<phosphor::logging::level::ERR>("/usr/share/edgecore/ec-fan-ctrl.json is not existed.");
        return 1;
    }
    auto data = nlohmann::json::parse(ctrlFile, nullptr, false);
    if (data.is_discarded()) {
        phosphor::logging::log<phosphor::logging::level::ERR>("/usr/share/edgecore/ec-fan-ctrl.json is not Json format.");
        return 1;
    }
    __ec_fan_dbg__ = data.value("debug", 0);
    virtual_sensor_set_interval = data.value("virt_sensor_interval", 300);
    LevelNumber = data.value("pwm_Num", 0);
    if( (LevelNumber <= 1) || (LevelNumber > LEVEL_MAX) ){
        phosphor::logging::log<phosphor::logging::level::ERR>("level number is not correct in /usr/share/edgecore/ec-fan-ctrl.json");
        return 1;
    }
    for( i=0; i<LevelNumber; i++ ){
        sprintf(field_na, "pwm_%d", i);
        PwmLevel[i] = data.value(field_na, 0);

        if( !PwmLevel[i] || (PwmLevel[i] > PWM_MAX) ){
            return 1;
        }
        if( i && (PwmLevel[i] <= PwmLevel[i-1]) ){
            return 1;
        }
    }
    fanFullPwm = PwmLevel[LevelNumber-1];
    for( ; i<LEVEL_MAX; i++ ){
        PwmLevel[i] = -1;
    }

    thermal_chk_num = data.value("sensorNum", 0);
    if( thermal_chk_num <= 0 ){
        phosphor::logging::log<phosphor::logging::level::ERR>("sensor number is not correct in /usr/share/edgecore/ec-fan-ctrl.json");
        return 1;
    }
    temp_sensor_threshold_plan = (temp_sensor_threshold_t*)malloc(sizeof(temp_sensor_threshold_t) * thermal_chk_num);
    if( temp_sensor_threshold_plan == NULL ){
        phosphor::logging::log<phosphor::logging::level::ERR>("sensor threshold plan ptr allocate fail!");
        return 1;
    }
    for( i=0; i<thermal_chk_num; i++ ){
        char field_na[20];

        sprintf(field_na, "sensorName_%d", i);
        ec_strcpy_assert(temp_sensor_threshold_plan[i].sensorName, data.value(field_na, "").c_str(),
            sizeof(temp_sensor_threshold_plan[i].sensorName));

        for( j=0; j<LevelNumber; j++ ){
            temp_sensor_threshold_plan[i].level_threshold[j].id = i;
            sprintf(field_na, "tFall%c_%d", 'A'+j, i);
            temp_sensor_threshold_plan[i].level_threshold[j].fall_temp = data.value(field_na, -100) * TEMP_SCALE;
            sprintf(field_na, "tRise%c_%d", 'A'+j, i);
            temp_sensor_threshold_plan[i].level_threshold[j].rise_temp = data.value(field_na, -100) * TEMP_SCALE;

            if( !j && (temp_sensor_threshold_plan[i].level_threshold[j].fall_temp == (-100*TEMP_SCALE)) ){
                sprintf(field_na, "tShutDown_lo_%d", i);
                temp_sensor_threshold_plan[i].level_threshold[j].fall_temp = data.value(field_na, -100) * TEMP_SCALE;
            }
            if( j==(LevelNumber-1) && (temp_sensor_threshold_plan[i].level_threshold[j].rise_temp == (-100*TEMP_SCALE)) ){
                sprintf(field_na, "tShutDown_hi_%d", i);
                temp_sensor_threshold_plan[i].level_threshold[j].rise_temp = data.value(field_na, -100) * TEMP_SCALE;
            }
            if( temp_sensor_threshold_plan[i].level_threshold[j].rise_temp == (-100*TEMP_SCALE) ){
                return 1;
            }
            if( temp_sensor_threshold_plan[i].level_threshold[j].fall_temp == (-100*TEMP_SCALE) ){
                return 1;
            }
        }
        for( ; j<LEVEL_MAX; j++ ){
            temp_sensor_threshold_plan[i].level_threshold[j].fall_temp = -100 * TEMP_SCALE;
            temp_sensor_threshold_plan[i].level_threshold[j].rise_temp = -100 * TEMP_SCALE;
        }

        if( !strcmp(temp_sensor_threshold_plan[i].sensorName, "") ){
            return 1;
        }
    }
    return 0;
}

int init_fan_pwm(int hwmIdx, int& pwm_reg, int& level, int Pwms[], int levelNumber)
{
    int i = 0;
    for( i=levelNumber-1; i>=0; i-- ){
        if( pwm_reg < Pwms[i] ){
            continue;
        }
        set_fan_pwm(hwmIdx, Pwms[i]);
        break;
    }
    pwm_reg = Pwms[i];
    level = i;
    return 0;
}

/********************************************************
 * Function: main function
 * Date: 2020/03/10
*********************************************************/
int main(int argc, char const *argv[])
{
    int i = 0, present = 0, speed = 0, ret = 0, error_flag = 0, status;
    int keep_chk_flag = 1;
    int f_hwmIdx = -1, run_level = 0, memI = 0;
    int prePercentage = 0, newPercentage = 0;

    signal(SIGTERM, terminateHandler);
    if( !load_fanctrl_conf() ){
        prePercentage = fanFullPwm;
        run_level = 0;

        for( memI=0; memI<MAX_LED_MEM; memI++ ){
            sprintf(fanSysLedDbusPath[memI], ledGroupPath_fan_fmt, fan_sys_led_member[memI]);
        }
        for(i=0; i < FAN_NUMBER_MAX; i++){
            sprintf(fanInventoryDbusPath[i], objInvPath_fan_fmt, i);
            get_fan_inventory_dbus_present(i);
        }
        set_system_fan_led(SYS_LED_FAN_OFF);
        set_watchdog_enable(1, WTD_TIMEOUT);
        ec_strcpy_assert(temp_obj_path, EC_SENSOR_TEMP_PATH,
            sizeof(temp_obj_path));
        temp_obj_Idx = strlen(temp_obj_path);
        f_hwmIdx = get_sensor_hwmon_idx(fan_i2c_bus, fan_i2c_addr);
        if( f_hwmIdx >= 0 ){
            fan_hwm_sysfs_Idx = sprintf(fan_hwm_path, SYS_HWMON_PATH_FMT, f_hwmIdx);
            get_fan_pwm(f_hwmIdx, prePercentage);
            init_fan_pwm(f_hwmIdx, prePercentage, run_level, PwmLevel, LevelNumber);
            newPercentage = prePercentage;
        }
        phosphor::logging::log<phosphor::logging::level::INFO>("edgecore fan-ctrl started");
        save_critical_data(PERSISTENT_DATA_START_FAN_CTRL);
    }
    else{
        terminating = 1;
        phosphor::logging::log<phosphor::logging::level::ERR>("loading json file fail!");
    }
    while( !terminating ) {
        /* get pwm at this point, ec-fan-ctrl can use it for initial condition
           or pwm maybe modified by other method, ec-fan-ctrl can use this value to control the fan behavior
        */
        if(f_hwmIdx < 0) {
            f_hwmIdx = get_sensor_hwmon_idx(fan_i2c_bus, fan_i2c_addr);
            if( f_hwmIdx >= 0 ){
                fan_hwm_sysfs_Idx = sprintf(fan_hwm_path, SYS_HWMON_PATH_FMT, f_hwmIdx);
                get_fan_pwm(f_hwmIdx, prePercentage);
                init_fan_pwm(f_hwmIdx, prePercentage, run_level, PwmLevel, LevelNumber);
                // shutdown_reset_flag(SHUTDOWN_TYPE_ABSOLUTE);
            }
            else{
                update_sys_fan_led(SYS_LED_FAN_OFF);
            }
            if( __ec_fan_dbg__ ) {
                printf("fancpld driver is lost, regain index:%d, pwm:%d, level:%d\n", f_hwmIdx, prePercentage, run_level);
            }
            ping_watchdog();
            sleep(SLEEP_TIME);
            continue;
        }

        /*1-1. Fan Policy: If fan board power is not good, fan speed to Max*/
        status = fan_board_pgd_status(f_hwmIdx);
        if(!status) {
            if(prePercentage != fanFullPwm) {
                /*syslog: fan is off*/
                if( __ec_fan_dbg__ ) {
                    printf("fan board power is not good, set to pwm:%d\n", fanFullPwm);
                }
                set_fan_pwm(f_hwmIdx, fanFullPwm);
                newPercentage = fanFullPwm;
                run_level = LevelNumber - 1;
            }
            update_sys_fan_led(SYS_LED_FAN_NOOP);
            for( i=0; i<FAN_NUMBER_MAX; i++ ){
                update_fan_present_dbus(i, 0);
            }
            keep_chk_flag = 0;
        }
        /*1-2. Fan Policy: If fan is not present, fan speed to Max*/
        if(keep_chk_flag) {
            present = fan_mask_present(f_hwmIdx);
            for(i=0; i < FAN_NUMBER_MAX; i++) {
                if( !(present & (1<< i)) ) {
                    if(prePercentage != PwmLevel[LevelNumber-1]) {
                        if( __ec_fan_dbg__ ) {
                            printf("fan %d is absent, set to pwm:%d\n", i, fanFullPwm);
                        }
                        set_fan_pwm(f_hwmIdx, fanFullPwm);
                        newPercentage = fanFullPwm;
                        run_level = LevelNumber - 1;
                    }
                    if( keep_chk_flag ){
                        update_sys_fan_led(SYS_LED_FAN_NOOP);
                        keep_chk_flag = 0;
                    }
                    update_fan_present_dbus(i, 0);
                }
                else{
                    update_fan_present_dbus(i, 1);
                }
            }
        }
        /*1-3. If any fan power is not good, fan speed to Max*/
        if(keep_chk_flag) {
            status = fan_mask_pgd_status(f_hwmIdx);
            for(i=0; i < FAN_NUMBER_MAX; i++) {
                if( !(status & (1 << i)) ) {
                    if(prePercentage != fanFullPwm) {
                        /*syslog: fan is not operational*/
                        if( __ec_fan_dbg__ ) {
                            printf("fan %d power is not good, set to pwm:%d\n", i, fanFullPwm);
                        }
                        set_fan_pwm(f_hwmIdx, fanFullPwm);
                        newPercentage = fanFullPwm;
                        run_level = LevelNumber - 1;
                    }
                    update_sys_fan_led(SYS_LED_FAN_NOOP);
                    keep_chk_flag = 0;
                    break;
                }
            }
        }
        /*1-4. Fan Policy: If any fan is not operational, fan speed to Max*/
        if(keep_chk_flag) {
            for(i=1; i <= (FAN_NUMBER_MAX*2); i++) {
                speed = fan_module_speed(f_hwmIdx, i);
                if(!speed) {
                    if(prePercentage != fanFullPwm) {
                        /*syslog: fan is not operational*/
                        if( __ec_fan_dbg__ ) {
                            printf("fan %d is not operational, set to pwm:%d\n", i, fanFullPwm);
                        }
                        set_fan_pwm(f_hwmIdx, fanFullPwm);
                        newPercentage = fanFullPwm;
                        run_level = LevelNumber - 1;
                    }
                    update_sys_fan_led(SYS_LED_FAN_NOOP);
                    keep_chk_flag = 0;
                    break;
                }
            }
        }
        if(keep_chk_flag) {
            update_sys_fan_led(SYS_LED_FAN_OPER);
        }
        /*2. Thermal sensor Policy: temperature rules*/
        ret = thermal_sensor_check_policy(run_level, f_hwmIdx);
#if 0
        if( ret == THERMAL_SENSOR_ERROR ) {
            shutdown_mainboard(shutdown_retry, SHUTDOWN_TYPE_NO_SENSOR);
            keep_chk_flag = 0;
        }
        else{
            shutdown_reset_flag(SHUTDOWN_TYPE_NO_SENSOR);
        }
#endif
        if( ret != THERMAL_SENSOR_NORMAL ) {
            if( prePercentage != fanFullPwm ) {
                set_fan_pwm(f_hwmIdx, fanFullPwm);
                newPercentage = fanFullPwm;
                run_level = LevelNumber - 1;
            }
            keep_chk_flag = 0;
        }

        if( aboveThreshold ){
            if( run_level < (LevelNumber-1) ){
                if( !run_level ){
                    // shutdown_reset_flag(SHUTDOWN_TYPE_LO_TEMP); /* consider the case shutdown low temp retrying, this time there is sensor above threshold, reset the flag */
                }
                if( keep_chk_flag ){
                    run_level++;
                    newPercentage = PwmLevel[run_level];
                }
            }
            else{
                // shutdown_mainboard(shutdown_retry, SHUTDOWN_TYPE_HI_TEMP); /* high temperature shutdown */
            }
        }
        else{ /* no sensor above threshold */
            if( run_level == (LevelNumber-1) ){
                // shutdown_reset_flag(SHUTDOWN_TYPE_HI_TEMP);
            }
            if( belowThreshold == thermal_chk_num ){ /* all sensors below threshold low */
                if( run_level ){
                    if( keep_chk_flag ){
                        run_level--;
                        newPercentage = PwmLevel[run_level];
                    }
                }
                else{
                    // shutdown_mainboard(shutdown_retry, SHUTDOWN_TYPE_LO_TEMP); /* low temperature shutdown */
                }
            }
            else if( !run_level ){
                // shutdown_reset_flag(SHUTDOWN_TYPE_LO_TEMP);
            }
        }

        if(keep_chk_flag) {
            if(prePercentage != newPercentage){
                if( __ec_fan_dbg__ ) {
                    printf("%s, pre Pwm:%d, new Pwm:%d; rise cnt:%d, fall cnt:%d\n",
                        __FUNCTION__, prePercentage, newPercentage, aboveThreshold, belowThreshold);
                }
                set_fan_pwm(f_hwmIdx, newPercentage);
            }
        }

        ping_watchdog();
        keep_chk_flag = 1;
        sleep(SLEEP_TIME);
        get_fan_pwm(f_hwmIdx, prePercentage);
    }
    if( f_hwmIdx >= 0 ){
        set_fan_pwm(f_hwmIdx, fanFullPwm);
    }
    set_watchdog_enable(0, -1);
    // set_system_fan_led(SYS_LED_FAN_ERROR);
    phosphor::logging::log<phosphor::logging::level::INFO>("edgecore fan-ctrl stopped");
    save_critical_data(PERSISTENT_DATA_STOP_FAN_CTRL);
    if( temp_sensor_threshold_plan ){
        free(temp_sensor_threshold_plan);
    }
    return 0;
}
