#include <arpa/inet.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <mapper.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <systemd/sd-bus.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ipmid/api.hpp>
#include <ipmid/types.hpp>
#include <ipmid/utils.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/message/types.hpp>
#include <string>
#include <oem_ec_handler.hpp>
#include <tuple>
#include <vector>
#include <xyz/openbmc_project/Common/error.hpp>
#include <xyz/openbmc_project/Control/Power/ACPIPowerState/server.hpp>
#include <xyz/openbmc_project/Software/Activation/server.hpp>
#include <xyz/openbmc_project/Software/Version/server.hpp>
#include <xyz/openbmc_project/State/BMC/server.hpp>
#include "sensordatahandler.hpp"

extern sd_bus* bus;

constexpr auto bmc_state_interface = "xyz.openbmc_project.State.BMC";
constexpr auto bmc_state_property = "CurrentBMCState";

static constexpr auto redundancyIntf =
    "xyz.openbmc_project.Software.RedundancyPriority";
static constexpr auto versionIntf = "xyz.openbmc_project.Software.Version";
static constexpr auto activationIntf =
    "xyz.openbmc_project.Software.Activation";
static constexpr auto softwareRoot = "/xyz/openbmc_project/software";

void register_netfn_oem3_functions() __attribute__((constructor));

using namespace phosphor::logging;
using namespace sdbusplus::xyz::openbmc_project::Common::Error;
using Version = sdbusplus::xyz::openbmc_project::Software::server::Version;
using Activation =
    sdbusplus::xyz::openbmc_project::Software::server::Activation;
using BMC = sdbusplus::xyz::openbmc_project::State::server::BMC;
namespace fs = std::filesystem;

#define  SYS_HWMON_PATH_FMT  "/sys/class/hwmon/hwmon%d/"
#define  SYS_HWMON_PSU_PATH_FMT  "/sys/kernel/debug/pmbus/hwmon%d/"
#define  PSU_DRIVER		"ir3570"
#define  SYS_LEDS_PATH_FMT  "/sys/class/leds/%s/brightness"
#define  SYS_LEDS_BLINK_PATH_FMT  "/sys/class/leds/%s/trigger"
#define  I2C_MUX_DRIVER            "pca954x"
#define  SYS_I2C_DEV_PATH_FMT	  "/sys/bus/i2c/devices/%d-00%x/hwmon/"
#define  SYS_I2C_BUS_DRV	"/sys/bus/i2c/drivers/%s/"
#define  SYS_I2C_EEPROM_FMT  "/sys/bus/i2c/devices/%d-%04x/eeprom"
#define  BMC_UPDATE_DIR  "/tmp/images"
#define  BMC_CRITICAL_FILE  "/run/initramfs/rw/cow/edgecore/critical_log"

#define  PMBUS_STATUS_BIT_CML		1
#define  PMBUS_STATUS_BIT_TEMP		2
#define  PMBUS_STATUS_BIT_VIN_UV	3
#define  PMBUS_STATUS_BIT_IOUT_OC	4
#define  PMBUS_STATUS_BIT_VOUT_OV	5
#define  PMBUS_STATUS_BIT_OFF		6
#define  PMBUS_STATUS_BIT_FANS		10
#define  PMBUS_STATUS_BIT_POWER_GOOD	11
#define  PMBUS_STATUS_BIT_INPUT	13
#define  PMBUS_STATUS_BIT_POUT		14
#define  PMBUS_STATUS_BIT_VOUT		15
#define  EEPROM_MAX_LEN		128
#define  EEPROM_BLOCK_SIZE             256
#define  HWMON_ATTR_MAXLEN             64

#ifndef EEPROM_I2C_BUS
#define EEPROM_I2C_BUS 8
#endif
#ifndef EEPROM_I2C_ADDR
#define EEPROM_I2C_ADDR 0x50
#endif

#ifndef BMC_EEPROM_I2C_BUS
#define BMC_EEPROM_I2C_BUS 8
#endif
#ifndef BMC_EEPROM_I2C_ADDR
#define BMC_EEPROM_I2C_ADDR 0x50
#endif

static const int cpld_i2c_bus_array[CPLD_DEVS_NUM_MAX] = {0, 1};
static const int cpld_i2c_addr_array[CPLD_DEVS_NUM_MAX] = {0x60, 0x33};
static const int psu_i2c_bus[PSU_NUMBER_MAX] = {6, 7};    //PSU1: 6-0058, PSU2: 7-0058
static const int psu_i2c_addr[PSU_NUMBER_MAX] = {0x58, 0x58};
static const int thermal_i2c_reg[TEMP_NUMBER_MAX] = {
     0x4a, 0x4b, 0x4d, 0x4e, 0x4c, 0x4c
};
static const char *thermal_dbus_name[TEMP_NUMBER_MAX] = {
     "LM75_0x4A", "LM75_0x4B", "LM75_0x4D", "LM75_0x4E", "SLED1_0x4C_PHY", "SLED2_0x4C_PHY"
};
static const char *psu_dbus_name[PSU_DATA_MAX] = {
     "/xyz/openbmc_project/sensors/voltage/PSU%d_VIN",
     "/xyz/openbmc_project/sensors/voltage/PSU%d_VOUT",
     "/xyz/openbmc_project/sensors/current/PSU%d_IIN",
     "/xyz/openbmc_project/sensors/current/PSU%d_IOUT",
     "/xyz/openbmc_project/sensors/power/PSU%d_PIN",
     "/xyz/openbmc_project/sensors/power/PSU%d_POUT",
     "/xyz/openbmc_project/sensors/temperature/PSU%d_TEMP1",
     "/xyz/openbmc_project/sensors/temperature/PSU%d_TEMP2",
     "/xyz/openbmc_project/sensors/temperature/PSU%d_TEMP3",
     "/xyz/openbmc_project/sensors/fan_tach/PSU%d_FAN"
};

static const int Front_Fan_Target[EC_FAN_PWM_FULL+1] = {
    4200, 4200, 4200, 4200, 4500, 5100, 6000, 6900,
    7650, 8550, 9300, 10200, 10800, 12000, 12000, 12000};
static const int Rear_Fan_Target[EC_FAN_PWM_FULL+1] = {
    4650, 4650, 4650, 4650, 4950, 5850, 6750, 7500,
    8550, 9600, 10350, 11400, 12150, 12900, 13650, 14850};

static int cycle_psu(void);
static int cycle_otp(void);

int get_cpld_hwmon_idx(int cpld_index)
{
    int cpld_i2c_bus, cpld_i2c_addr;

    if( (cpld_index < 0) || (cpld_index >= CPLD_DEVS_NUM_MAX) ){
        return -1;
    }

    cpld_i2c_bus = cpld_i2c_bus_array[cpld_index];
    cpld_i2c_addr = cpld_i2c_addr_array[cpld_index];
    char  path[80];
    sprintf(path, SYS_I2C_DEV_PATH_FMT, cpld_i2c_bus, cpld_i2c_addr);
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

namespace ipmi
{
namespace sensor
{
extern const IdInfoMap sensors;
} // namespace sensor
} // namespace ipmi
static std::map<std::string, ipmi::sensor::Id> name2IDs;

static int find_sdr_by_idString(const std::string ids,
		ipmi::sensor::Id &sid, ipmi::sensor::Info &info)
{
	/* Check local mapper first.*/
	auto it = name2IDs.find(ids);
	if (it != name2IDs.end()) {
            auto iter = ipmi::sensor::sensors.find(it->second);
            if (iter == ipmi::sensor::sensors.end())
            {
                return IPMI_CC_UNSPECIFIED_ERROR;
            }
            sid = iter->first;
            info = iter->second;

        } else { /* Scan SDRs for idSting*/
            auto iter = ipmi::sensor::sensors.begin();
            for (iter = ipmi::sensor::sensors.begin(); iter != ipmi::sensor::sensors.end(); iter++){
                auto tinfo = &iter->second;
                auto id_string = tinfo->sensorNameFunc(*tinfo);
                if (ids.compare(id_string) == 0) {
                    sid = iter->first;
                    info = iter->second;
                    name2IDs[id_string] = iter->first;
                    name2IDs.insert(std::pair<std::string, ipmi::sensor::Id>
                                   (id_string, iter->first));
                    break;
                }
            }

            if (iter == ipmi::sensor::sensors.end()) {
                std::fprintf(stderr,"%s: find no SDR:%s\n",__func__, ids.c_str());
                return IPMI_CC_UNSPECIFIED_ERROR;
            }
        }
	return IPMI_CC_OK;
}

/*Follow section 36.3 of IPMI spec 2.0.*/
static int rawData2Real(ipmi::sensor::Info sinfo, int raw)
{
	double y, x;
	ipmi::sensor::Multiplier m = sinfo.coefficientM;
	ipmi::sensor::OffsetB b = sinfo.coefficientB;
	ipmi::sensor::Exponent k1 = sinfo.exponentB;
	ipmi::sensor::Exponent k2 = sinfo.exponentR;

	x = raw;
	y = x * m + b * std::pow(10, k1);
	y = y * std::pow(10, k2);
	return y;
}

static int get_sdr_reading(ipmi::sensor::Id sid, int& value)
{
        const auto iter = ipmi::sensor::sensors.find(sid);
        if (iter == ipmi::sensor::sensors.end()) {
                return IPMI_CC_SENSOR_INVALID;
        }

        try{
#ifdef FEATURE_SENSORS_CACHE
                auto& sensorData = sensorCacheMap[sid];
                if (!sensorData.has_value())
                {
                    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
                    // No cached value, try read it
                    std::string service;
                    boost::system::error_code ec;
                    const auto& sensorInfo = iter->second;
                    try
                    {
                        service = ipmi::getService(buus, sensorInfo.sensorInterface,
                                          sensorInfo.sensorPath);
                    }
                    catch (std::exception& e)
                    {
                            return IPMI_CC_UNSPECIFIED_ERROR;
                    }
                    // ipmi::sensor::fillSensorIdServiceMap(sensorInfo.sensorPath,
                    //                        sensorInfo.propertyInterfaces.begin()->first,
                    //                        iter->first, service);

                    ipmi::PropertyMap props;
                    try
                    {
                        props = ipmi::getAllDbusProperties(
                                        buus, service, sensorInfo.sensorPath,
                                        sensorInfo.propertyInterfaces.begin()->first);
                    }
                    catch (std::exception& e)
                    {
                        value = 0;
                        return IPMI_CC_OK;
                    }
                    sensorInfo.getFunc(sid, sensorInfo, props);
                }
                value = sensorData->response.reading;
                return IPMI_CC_OK;
#else
                ipmi::sensor::GetSensorResponse getResponse;
                getResponse = iter->second.getFunc(iter->second);
                value = getResponse.reading;
                return IPMI_CC_OK;
#endif
        }
#ifdef UPDATE_FUNCTIONAL_ON_FAIL
        catch (const SensorFunctionalError& e)
        {
            return IPMI_CC_SENSOR_INVALID;
        }
#endif
        catch (const std::exception& e){
                std::cout << "[EC/OEM] Caught exception \"" << e.what() << "\"\n";
        }
        return IPMI_CC_OK;
}

static int get_dbus_reading(const std::string ids, int& value)
{
	int ret;
	ipmi::sensor::Info sinfo = ipmi::sensor::sensors.begin()->second;
	ipmi::sensor::Id sid;

	ret = find_sdr_by_idString(ids, sid, sinfo);
	if (ret != IPMI_CC_OK) {
		std::fprintf(stderr,"Failed to find SDR for %s(%d)\n",ids.c_str(), ret);
		return ret;
	}

	ret = get_sdr_reading(sid, value);
	if (ret != IPMI_CC_OK) {
		std::fprintf(stderr,"Failed to get_sensor_reading(%d)\n", ret);
		return ret;
	}

	value = rawData2Real(sinfo, value);

	return ret;
}

constexpr auto EC_SENSOR_VALUE_INTF = "xyz.openbmc_project.Sensor.Value";
constexpr auto EC_SENSOR_VALUE_PROP = "Value";
constexpr auto EC_SENSOR_SCALE_PROP = "Scale";
static int get_sensor_value(const std::string obj, int& value)
{
    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
    std::string service;
    try
    {
        service = ipmi::getService(buus, EC_SENSOR_VALUE_INTF, obj);

    }
    catch (std::exception& e)
    {
        log<level::INFO>("Failure to get service from D-Bus object",
                         entry("OBJECT_PATH=%s", obj.c_str()),
                         entry("INTERFACE=%s", EC_SENSOR_VALUE_INTF));
        return IPMI_CC_INVALID;
    }
    try
    {
        // Read the sensor value and scale properties
        auto value_d = ipmi::getDbusProperty(buus, service, obj,
                                    EC_SENSOR_VALUE_INTF, EC_SENSOR_VALUE_PROP);

		value = static_cast<int64_t>(std::round(std::get<double>(value_d)*1000)) & 0xffffffff;
		//value = std::get<int64_t>(value_d) & 0xffffffff;
		//value = std::get<double>(value_d);
    }
    catch (std::exception& e)
    {
        log<level::INFO>("Failure to read psu value from D-Bus object",
                         entry("OBJECT_PATH=%s", obj.c_str()),
                         entry("INTERFACE=%s", EC_SENSOR_VALUE_INTF));
        log<level::INFO>(service.c_str(),
                         entry("OBJECT_PATH=%s", obj.c_str()),
                         entry("INTERFACE=%s", EC_SENSOR_VALUE_INTF));
        log<level::INFO>(e.what(),
                         entry("OBJECT_PATH=%s", obj.c_str()),
                         entry("INTERFACE=%s", EC_SENSOR_VALUE_INTF));
        return IPMI_CC_SENSOR_INVALID;
    }
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_get_temp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int i, ret, status;
    int  degree;
    oem_ec_temp_get_t resp = {0};

    if (*dataLen != 0){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    for (i = 0; i < TEMP_NUMBER_MAX; i++) {
        char propS[HWMON_ATTR_MAXLEN];

        resp.temp_data[i].i2c_addr = thermal_i2c_reg[i];
        status = 1;
        strcpy(propS, thermal_dbus_name[i]);
        ret = get_dbus_reading(propS, degree);
        if( ret != IPMI_CC_OK ){
            resp.temp_data[i].status = 0;
            continue;
        }
        resp.temp_data[i].status = status;
        resp.temp_data[i].degree = (uint8_t)(degree & 0xff);
    }

    *dataLen = sizeof(resp);
    std::memcpy(response, &resp, *dataLen);

    return IPMI_CC_OK;
}

int set_temp_hwmon_value(std::vector<uint8_t>& temp_r_D)
{
    char path[80];
    char temp_sysfs[20];
    int fpgaHwmid, ret;
    FILE *io;

    fpgaHwmid = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
    if( fpgaHwmid == -1 ){
        return fpgaHwmid;
    }

    sprintf(path, SYS_HWMON_PATH_FMT, fpgaHwmid);
    sprintf(temp_sysfs, "temp_store");
    strcat(path, temp_sysfs);

    io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    ret = std::fprintf(io, "%d;%d\n", (signed char)temp_r_D[0] * 1000, (signed char)temp_r_D[1] * 1000);

    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -2;
    }
}

ipmi::RspType<> ipmi_app_set_temp_info(
    ipmi::Context::ptr ctx, std::vector<uint8_t> tempData)
{
    ipmi::ChannelInfo chInfo;
    int ret;

    if (ipmi::getChannelInfo(ctx->channel, chInfo) != ipmi::ccSuccess)
    {
        phosphor::logging::log<phosphor::logging::level::ERR>(
            "Failed to get Channel Info",
            phosphor::logging::entry("CHANNEL=%d", ctx->channel));
        return ipmi::responseUnspecifiedError();
    }

    if (chInfo.mediumType !=
        static_cast<uint8_t>(ipmi::EChannelMediumType::systemInterface))
    {
        phosphor::logging::log<phosphor::logging::level::ERR>(
            "Error - supported only in system interface");
        return ipmi::responseInsufficientPrivilege();
    }

    if( tempData.size() != 2 ){
        return ipmi::responseReqDataLenInvalid();
    }

    ret = set_temp_hwmon_value(tempData);
    if( ret == -1 ){
        return ipmi::responseDestinationUnavailable();
    }
    else if( ret == -2 ){
        return ipmi::response(IPMI_CC_SYSTEM_INFO_PARAMETER_SET_READ_ONLY);
    }

    return ipmi::responseSuccess();
}

int fan_module_present(int hwmIdx, int fanIdx)
{
    int present = 1;
    char path[64];
    char field[24];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(field, "fan%d_Presence", fanIdx+1);
    strcat(path, field);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &present);
    fclose(io);
    if( ret > 0 ){
        return present;
    }
    else{
        return -1;
    }
}

int fan_module_dir(int hwmIdx, int fanIdx)
{
    int present = 1;
    char path[64];
    char field[24];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(field, "fan%d_dir", fanIdx+1);
    strcat(path, field);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &present);
    fclose(io);
    if( ret > 0 ){
        return present;
    }
    else{
        return -1;
    }
}

int get_fan_pwm(int hwmIdx, int fan_id)
{
    int pwm = 0;
    char path[64];
    char pwm_str[16];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(pwm_str, "fan%d_pwm_reg", fan_id + 1);
    strcat(path, pwm_str);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &pwm);
    fclose(io);
    if( ret > 0 ){
        return pwm;
    }
    else{
        return 0xff;
    }
}

int set_fan_pwm(int hwmIdx, int fan_id, unsigned char pwm_reg)
{
    char path[64];
    char pwm_str[16];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(pwm_str, "fan%d_pwm_reg", fan_id + 1);
    strcat(path, pwm_str);
    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%d\n", pwm_reg);
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -2;
    }
}

static int get_fan_module_speed(int fanid)
{
    int speed;
    char idString[HWMON_ATTR_MAXLEN];
	
    sprintf(idString, "FAN%d_%s", (fanid % FAN_NUMBER_MAX) + 1,
                        (fanid < FAN_NUMBER_MAX)? "FRONT":"REAR");
    if (get_dbus_reading(idString, speed) == IPMI_CC_OK ){
        return speed;
    } else {
        return 0xffff;
    }
}

static int get_fan_target(int pwm, int fan_id)
{
    if( !(fan_id/FAN_NUMBER_MAX) ){
        return Front_Fan_Target[pwm];
    }
    else{
        return Rear_Fan_Target[pwm];
    }
}

static void get_fan_target_data(oem_ec_fan_target_t *fan_target_data)
{
    int pwm = 0, target_rpm = 0;
    int hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
    if( hwmIdx == -1 ){
        return;
    }
    
    for( int fan_id=0; fan_id<(FAN_NUMBER_MAX*2); fan_id++ ){
        pwm = get_fan_pwm(hwmIdx, fan_id);
        if( pwm == -1 ){
            return;
        }

        target_rpm = get_fan_target(pwm, fan_id);
        fan_target_data->data_target[fan_id].target[0] = target_rpm & 0xff;
        fan_target_data->data_target[fan_id].target[1] = (target_rpm >> 8) & 0xff;
        fan_target_data->data_target[fan_id].tolerance = EC_FAN_TARGET_TORANCE;
    }
}

ipmi_ret_t ipmi_app_get_fan_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
	size_t respLen = 0;
    int i, hwmIdx, dir_flag=0;
    int speed=0, present=0, pwm=0;
    oem_ec_fan_get_t  resp = {0};

    if (*dataLen == 1){
        unsigned char* reqData = static_cast<unsigned char*>(request);
        uint8_t  data_type = *(reqData);
        if( data_type == IPMI_FAN_PARAM_TARGET ){
            oem_ec_fan_target_t fan_target;
            memset(&fan_target, 0xff, sizeof(fan_target));
            get_fan_target_data(&fan_target);

            std::memcpy(response, &fan_target, sizeof(fan_target));
            *dataLen = sizeof(fan_target);
            return IPMI_CC_OK;
        }
        else{
            *dataLen = 0;
            return IPMI_CC_INVALID_FIELD_REQUEST;
        }
    }

    if (*dataLen != 0){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    
    std::memset(&resp, 0x56, sizeof(resp));
    hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
        if( hwmIdx == -1 ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        
        /* Front */
        for( i=0; i < FAN_NUMBER_MAX; i++ ){
            present = fan_module_present(hwmIdx, i);
            if( present == -1 ){
                *dataLen = 0;
                return IPMI_CC_SENSOR_INVALID;
            }
	    	
    	    pwm = get_fan_pwm(hwmIdx, i);
            if( pwm == -1 ){
                *dataLen = 0;
                return IPMI_CC_SENSOR_INVALID;
            }
            resp.fan_data[i].present = present;
            resp.fan_data[i].pwm = pwm;
            if(present){
                speed = get_fan_module_speed(i);
                if( speed == -1 ){
                    *dataLen = 0;
                    return IPMI_CC_SENSOR_INVALID;
                }
                resp.fan_data[i].speed[0] = speed & 0xff;
                resp.fan_data[i].speed[1] = (speed >> 8) & 0xff;
            }else{
                resp.fan_data[i].speed[0] = 0;
                resp.fan_data[i].speed[1] = 0;
            }
        }
        for( i=FAN_NUMBER_MAX; i < (2*FAN_NUMBER_MAX); i++)
        {
            resp.fan_data[i].present = resp.fan_data[i-FAN_NUMBER_MAX].present;
            pwm = get_fan_pwm(hwmIdx, i);
            if( pwm == -1 ){
                *dataLen = 0;
                return IPMI_CC_SENSOR_INVALID;
            }
            resp.fan_data[i].pwm = pwm;
            if(resp.fan_data[i-FAN_NUMBER_MAX].present){
                speed = get_fan_module_speed(i);
                if( speed == -1 ){
                    *dataLen = 0;
                    return IPMI_CC_SENSOR_INVALID;
                }
                resp.fan_data[i].speed[0] = speed & 0xff;
                resp.fan_data[i].speed[1] = (speed >> 8) & 0xff;
            } else{
                resp.fan_data[i].speed[0] = 0;
                resp.fan_data[i].speed[1] = 0;
        }
    }
    /* FAN Direction => 1: Back-to-Front or Not Present, 0: Front-to-back */
    //dir_flag = fan_module_dir(hwmIdx, 0);
    //resp.fan_dir = dir_flag ? 1 : 0;
    resp.fan_dir[0] = 0;
    resp.fan_dir[1] = 0;
    for(i=0; i<FAN_NUMBER_MAX;i++)
    {
        dir_flag = fan_module_dir(hwmIdx, i);
        if( i < 8 ){
            resp.fan_dir[0] |= dir_flag << i;
        }
        else if( i < 16 ){
            resp.fan_dir[1] |= dir_flag << (i-8);
        }
    }

    respLen = sizeof(resp);
    std::memcpy(response, &resp, sizeof(resp));
    *dataLen = respLen;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_set_fan_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int ret, hwmIdx;
    unsigned char* reqData = static_cast<unsigned char*>(request);

    if (*dataLen != 3){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    int fan_id = *reqData;
    if( (fan_id < 1) || (fan_id > FAN_NUMBER_MAX) ) {
        *dataLen = 0;
        return IPMI_CC_SENSOR_INVALID;
    }
    if( *(reqData+1) != 2 ){
        *dataLen = 0;
        return IPMI_CC_INVALID_FIELD_REQUEST;
    }
    unsigned char  pwm = *(reqData+2);

    if( pwm > EC_FAN_PWM_FULL ){
        *dataLen = 0;
        return IPMI_CC_PARM_OUT_OF_RANGE;
    }
    if( pwm < 4 ){
        *dataLen = 0;
        return IPMI_CC_PARM_OUT_OF_RANGE;
    }

    hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
    if( hwmIdx == -1 ){
        *dataLen = 0;
        return IPMI_CC_SENSOR_INVALID;
    }
	
    /* set all fans pwm */
    int i = 0;
    for( i=0; i<FAN_NUMBER_MAX; i++ ){
        ret = set_fan_pwm(hwmIdx, i, pwm); /* set front fan */
        if( ret == -1 ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        else if( ret == -2 ){
            *dataLen = 0;
            return IPMI_CC_INVALID;
        }
        ret = set_fan_pwm(hwmIdx, FAN_NUMBER_MAX + i, pwm); /* set rear fan */
        if( ret == -1 ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        else if( ret == -2 ){
            *dataLen = 0;
            return IPMI_CC_INVALID;
        }
    }
    *dataLen = 0;
    return IPMI_CC_OK;
}

int psu_pmbus_status(int psuHwmid)
{
    int status = 0;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
    strcat(path, "/psu_status_word");
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "0x%04x", &status);
    fclose(io);
    if( ret > 0 ){
        return status;
    }
    else{
        return 0xffff;
    }
}

int get_psu_pmbus_int_data(int psuHwmid, const char *sysfs_name)
{
    int value = 0;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
    strcat(path, sysfs_name);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &value);
    fclose(io);
    if( ret > 0 ){
        return value;
    }
    else{
        return -1;
    }
}

int64_t get_psu_pmbus_int64_data(int psuHwmid, const char *sysfs_name)
{
    int64_t value = 0;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
    strcat(path, sysfs_name);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%" PRId64 "", &value);
    fclose(io);
    if( ret > 0 ){
        return value;
    }
    else{
        return -1;
    }
}

int get_ec_psu_type(int psuHwmid)
{
    int psutype = -1;
    char path[80];
    int ret;
    FILE *io = NULL;

    ret = get_psu_pmbus_int_data(psuHwmid, "psu_type");
    if( ret == -1 ){
        return -1;
    }
    if( !ret ){
        return PSU_DC_TYPE;
    }

    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
    strcat(path, "psu_line_status");
    io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    ret = std::fscanf(io, "0x%x", &psutype);
    fclose(io);
    if( ret <= 0 ){
        return -1;
    }

    switch( psutype & 0x3){
    case 0:
    case 1:
        return PSU_AC_TYPE_LOW;
    case 2:
        return PSU_AC_TYPE_HIGH;
    case 3:
        return PSU_AC_TYPE_DC;
    }
    return -1;
}

int psu_volt_out_mode(int psuHwmid)
{
    int mode = 0;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
    strcat(path, "/psu_out_mode");
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "0x%02x", &mode);
    fclose(io);
    if( ret > 0 ){
        return mode;
    }
    else{
        return 0xff;
    }
}

int get_psu_hwmon_idx(int psuidx)
{
    char  path[80];
    sprintf(path, SYS_I2C_DEV_PATH_FMT, psu_i2c_bus[psuidx-1], psu_i2c_addr[psuidx-1]);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    DIR  *d;
    struct dirent *dir;
    d = opendir(path);
    int hwmIdx;
    if( d ){
        while ((dir = readdir(d)) != NULL){
            if( strstr(dir->d_name, "hwmon") ){
                sscanf(dir->d_name, "hwmon%d", &hwmIdx);
                closedir(d);
                fclose(io);
                return hwmIdx;
            }
        }
        closedir(d);
        fclose(io);
        return -1;
    }
    fclose(io);
    return -1;
}

int psu_present_from_fpga(int psuid)    //psuid = 1 or 2
{
    int hwmIdx = 0;
    int psu_present = 0;
    char path[80] = {0};
    char field[16]= {0};
    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
    if( hwmIdx == -1 )
        return -1;
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(field, "psu%d_present", psuid);
    strcat(path, field);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &psu_present);
    fclose(io);
    if( ret > 0 ){
        return psu_present ? 0 : 1;
    }
    else{
        return 0xff;
    }
}

int psu_pg_from_fpga(int psuid)
{
    int hwmIdx = 0;
    int psu_pg = 0;
    char path[80] = {0};
    char field[16]= {0};
    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
    if( hwmIdx == -1 )
        return -1;
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    sprintf(field, "psu%d_power_good", psuid);
    strcat(path, field);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &psu_pg);
    fclose(io);
    if( ret > 0 ){
        return psu_pg;  //0: fail, 1: find
    }
    else{
        return -1;
    }
}

static constexpr auto oem2_psu_dbus_srv = "xyz.openbmc_project.State.PWM";
static constexpr auto oem2_psu_dbus_obj = "/xyz/openbmc_project/state/pwm0";
static constexpr auto oem2_psu_dbus_intf = "xyz.openbmc_project.State.PWM";

int get_psu_info(int psuidx, oem_ec_psu_get_t *psu_info)
{
    int ret, hwmonIdx, dataIdx, tmpIdx, present, pg_fpga, status, mode;
    int psu_data[PSU_DATA_MAX];
    int psu_dd;

    memset(psu_info, 0xff, sizeof(oem_ec_psu_get_t));

    present = psu_present_from_fpga(psuidx);
    if( present == -1 ){
        return 0;
    }
    psu_info->present = present;
    if( present == 1 ) {
        hwmonIdx = get_psu_hwmon_idx(psuidx);
        if( hwmonIdx == -1 ){
            return 0;
        }

        ipmi::PropertyMap properties;
        sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
        char propS[HWMON_ATTR_MAXLEN];

        for( dataIdx=0; dataIdx<PSU_DATA_MAX; dataIdx++ ){
            sprintf(propS, psu_dbus_name[dataIdx], psuidx);
            ret = get_sensor_value(propS, psu_dd);
            if( ret != IPMI_CC_OK ){
                return -1;
            }
            psu_data[dataIdx] = psu_dd;
        }

        pg_fpga = psu_pg_from_fpga(psuidx);
        if( pg_fpga == -1 ){
            return 0;
        }
        status = psu_pmbus_status(hwmonIdx);
        if( status == -1 ){
            return 0;
        }
        mode = psu_volt_out_mode(hwmonIdx);
        if( mode == -1 ){
            return 0;
        }

        psu_info->temp_fault = (status & (1 << PMBUS_STATUS_BIT_TEMP)) ? 1 : 0; /*0:normal, 1:temp fault*/
        psu_info->pg_from_fpga = pg_fpga; /*0: fault, 1: OK*/
        psu_info->pg_from_pmbus = (status & (1 << PMBUS_STATUS_BIT_POWER_GOOD)) ? 0 : 1; /*0:fail, 1:ok*/
        psu_info->volt_over = (status & (1 << PMBUS_STATUS_BIT_VOUT_OV)) ? 1 : 0; /*0:normal, 1:OK*/
        psu_info->current_over = (status & (1 << PMBUS_STATUS_BIT_IOUT_OC)) ? 1 : 0; /*0:normal, 1:OK*/
        psu_info->poweron = (status & (1 << PMBUS_STATUS_BIT_OFF)) ? 0 : 1; /*0:fail, 1:ok*/
		
		/* VIN: miliVolt */
        psu_info->vin[0] = psu_data[PSU_VI_IDX] & 0xff;
        psu_info->vin[1] = (psu_data[PSU_VI_IDX] >> 8) & 0xff;
        psu_info->vin[2] = (psu_data[PSU_VI_IDX] >> 16) & 0xff;
		/* VOUT: miliVolt */
        psu_info->vout[0] = psu_data[PSU_VO_IDX] & 0xff;
        psu_info->vout[1] = (psu_data[PSU_VO_IDX] >> 8) & 0xff;
        psu_info->vout[2] = (psu_data[PSU_VO_IDX] >> 16) & 0xff;
		/* IIN: miliAmpere */
        psu_info->iin[0] = psu_data[PSU_II_IDX] & 0xff;
        psu_info->iin[1] = (psu_data[PSU_II_IDX] >> 8) & 0xff;
        psu_info->iin[2] = (psu_data[PSU_II_IDX] >> 16) & 0xff;
		/* IOUT: miliAmpere */
        psu_info->iout[0] = psu_data[PSU_IO_IDX] & 0xff;
        psu_info->iout[1] = (psu_data[PSU_IO_IDX] >> 8) & 0xff;
        psu_info->iout[2] = (psu_data[PSU_IO_IDX] >> 16) & 0xff;
		/* PIN: microWatt */
	 psu_data[PSU_PI_IDX] *= 1000;
        psu_info->pin[0] = psu_data[PSU_PI_IDX] & 0xff;
        psu_info->pin[1] = (psu_data[PSU_PI_IDX] >> 8) & 0xff;
        psu_info->pin[2] = (psu_data[PSU_PI_IDX] >> 16) & 0xff;
        psu_info->pin[3] = (psu_data[PSU_PI_IDX] >> 24) & 0xff;
		/* POUT: microWatt */
        psu_data[PSU_PO_IDX] *= 1000;
        psu_info->pout[0] = psu_data[PSU_PO_IDX] & 0xff;
        psu_info->pout[1] = (psu_data[PSU_PO_IDX] >> 8) & 0xff;
        psu_info->pout[2] = (psu_data[PSU_PO_IDX] >> 16) & 0xff;
        psu_info->pout[3] = (psu_data[PSU_PO_IDX] >> 24) & 0xff;
		
        for( tmpIdx=0; tmpIdx<PSU_TEMP_NUM; tmpIdx++ ){
            psu_data[PSU_TP_IDX + tmpIdx] /= 1000;
            psu_info->temperature[tmpIdx][0] = psu_data[PSU_TP_IDX + tmpIdx] & 0xff;
            psu_info->temperature[tmpIdx][1] = (psu_data[PSU_TP_IDX + tmpIdx] >> 8) & 0xff;
        }

	psu_data[PSU_FN_IDX] /= 1000;
        psu_info->fan_speed[0] = psu_data[PSU_FN_IDX] & 0xff;
        psu_info->fan_speed[1] = (psu_data[PSU_FN_IDX] >> 8) & 0xff;
        psu_info->vout_mode = mode;
    }
    else {  //psu module no insert
        psu_info->temp_fault = 0xff;
        psu_info->pg_from_fpga = 0xff;
        psu_info->pg_from_pmbus = 0xff;
        psu_info->volt_over = 0xff;
        psu_info->current_over = 0xff;
        psu_info->poweron = 0xff;
        psu_info->vin[0] = 0xff;
        psu_info->vin[1] = 0xff;
        psu_info->vin[2] = 0xff;
        psu_info->vout[0] = 0xff;
        psu_info->vout[1] = 0xff;
        psu_info->vout[2] = 0xff;
        psu_info->iin[0] = 0xff;
        psu_info->iin[1] = 0xff;
        psu_info->iin[2] = 0xff;
        psu_info->iout[0] = 0xff;
        psu_info->iout[1] = 0xff;
        psu_info->iout[2] = 0xff;
        psu_info->pin[0] = 0xff;
        psu_info->pin[1] = 0xff;
        psu_info->pin[2] = 0xff;
        psu_info->pin[3] = 0xff;
        psu_info->pout[0] = 0xff;
        psu_info->pout[1] = 0xff;
        psu_info->pout[2] = 0xff;
        psu_info->pout[3] = 0xff;
        for( tmpIdx=0; tmpIdx<PSU_TEMP_NUM; tmpIdx++ ){
            psu_info->temperature[tmpIdx][0] = 0xff;
            psu_info->temperature[tmpIdx][1] = 0xff;
        }
        psu_info->fan_speed[0] = 0xff;
        psu_info->fan_speed[1] = 0xff;
        psu_info->vout_mode = 0xff;
    }

    return 0;
}

#if 0
ipmi_ret_t get_eeprom_hwmon_value(int offset, unsigned char len, unsigned char *buffer, int eeprom_bus, int eeprom_addr)
{
    int ret, idx = 0;
    char path[80];
    sprintf(path, SYS_I2C_EEPROM_FMT, eeprom_bus, eeprom_addr);
    FILE *io = fopen(path, "r");
    if( !io ){
        return IPMI_CC_SENSOR_INVALID;
    }
    if( offset ) fseek(io, offset, SEEK_SET);
    do{
        ret = fread(&buffer[idx], 1, len, io);
        len -= ret;
        idx += ret;
    } while( (ret > 0) && (len > 0) );
    fclose(io);
    if( ret > 0 ){
        return IPMI_CC_OK;
    }
    else{
        return IPMI_CC_INVALID;
    }
}
#endif

int filter_garbage_byte(char *rd_sysfs)
{
    int  i = 0;
    int  len_rd = 0;

    len_rd = strlen(rd_sysfs);

    for( i=0 ; i < len_rd ; i++ )
    {
        if( (rd_sysfs[i] < 48) || (rd_sysfs[i] > 122) ) { //valid char: 48(='0'), 65(='A'), 97(='a')
            rd_sysfs[i] = '\0';
            return i;
        }
    }

    return len_rd;
}

int get_psu_model(int psuidx, uint8_t *model, int max_size)
{
    int hwmonIdx;
    char hwmon_path[96];
    const char *sysfs = "psu_mfr_model";
    int path_len;
    int ret = 0;
    FILE *io = NULL;

    hwmonIdx = get_psu_hwmon_idx(psuidx);
    if( hwmonIdx == -1 ){
        return -1;
    }
    path_len = sprintf(hwmon_path, SYS_HWMON_PATH_FMT, hwmonIdx);
    memset(&hwmon_path[path_len], 0, sizeof(hwmon_path) - path_len);
    strcat(hwmon_path, sysfs);

    io = fopen(hwmon_path, "r");
    if(!io) {
        return -1;
    }

    ret = std::fread(model, 1, max_size, io);
    fclose(io);

    if( ret > 0) {
        model[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)
        ret = max_size;
    }
    else{
        ret = max_size;
        memset(model, 0xff, max_size);
    }
    return ret;
}

int get_psu_serial(int psuidx, uint8_t *serial, int max_size)
{
    int hwmonIdx;
    char hwmon_path[96];
    const char *sysfs = "psu_mfr_serial";
    int path_len;
    int ret = 0;
    FILE *io = NULL;

    hwmonIdx = get_psu_hwmon_idx(psuidx);
    if( hwmonIdx == -1 ){
        return -1;
    }
    path_len = sprintf(hwmon_path, SYS_HWMON_PATH_FMT, hwmonIdx);
    memset(&hwmon_path[path_len], 0, sizeof(hwmon_path) - path_len);
    strcat(hwmon_path, sysfs);

    io = fopen(hwmon_path, "r");
    if(!io) {
        return -1;
    }

    ret = std::fread(serial, 1, max_size, io);
    fclose(io);

    if( ret > 0) {
        serial[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)
        ret = max_size;
    }
    else{
        ret = max_size;
        memset(serial, 0xff, max_size);
    }
    return ret;
}

int get_psu_mfrid(int psuidx, uint8_t *mfrid, int max_size)
{
    int hwmonIdx;
    char hwmon_path[96];
    const char *sysfs = "psu_mfr_id";
    int path_len;
    int ret = 0;
    FILE *io = NULL;

    hwmonIdx = get_psu_hwmon_idx(psuidx);
    if( hwmonIdx == -1 ){
        return -1;
    }
    path_len = sprintf(hwmon_path, SYS_HWMON_PATH_FMT, hwmonIdx);
    memset(&hwmon_path[path_len], 0, sizeof(hwmon_path) - path_len);
    strcat(hwmon_path, sysfs);

    io = fopen(hwmon_path, "r");
    if(!io) {
        return -1;
    }

    ret = std::fread(mfrid, 1, max_size, io);
    fclose(io);

    if( ret > 0) {
        mfrid[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)
        ret = max_size;
    }
    else{
        ret = max_size;
        memset(mfrid, 0xff, max_size);
    }
    return ret;
}

int get_psu_fandir(int psuidx, uint8_t *fandir, int max_size)
{
    char psu_path[80];
    int ret, hwmonIdx;
    hwmonIdx = get_psu_hwmon_idx(psuidx);
    if( hwmonIdx == -1 ){
        return -1;
    }
    sprintf(psu_path, SYS_HWMON_PATH_FMT, hwmonIdx);
    strcat(psu_path, "psu_fan_dir");
    FILE *io = fopen(psu_path, "r");
    if( !io ){
        return -1;
    }
    ret = std::fread(fandir, 1, max_size, io); //ex: F2B\n => ret(length)=4
    fclose(io);
    if( !ret ){
        memset(fandir, 0xff, max_size);
        ret = max_size;
    }
    else{
        fandir[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)
        ret = max_size;
    }

    return ret;
}

int get_psu_ver(int psuidx, uint8_t *psu_ver, int max_size)
{
    int hwmonIdx;
    char hwmon_path[96];
    const char *sysfs = "psu_mfr_revision";
    int path_len;
    int ret = 0;
    FILE *io = NULL;

    hwmonIdx = get_psu_hwmon_idx(psuidx);
    if( hwmonIdx == -1 ){
        return -1;
    }
    path_len = sprintf(hwmon_path, SYS_HWMON_PATH_FMT, hwmonIdx);
    memset(&hwmon_path[path_len], 0, sizeof(hwmon_path) - path_len);
    strcat(hwmon_path, sysfs);

    io = fopen(hwmon_path, "r");
    if(!io) {
        return -1;
    }

    ret = std::fread(psu_ver, 1, max_size, io);
    fclose(io);

    if( ret > 0) {
        psu_ver[ret-1] = '\0'; //Don't need last char: "\n"(= 0xa)
        ret = max_size;
    }
    else{
        ret = max_size;
        memset(psu_ver, 0xff, max_size);
    }
    return ret;
}

int psu_fru_get(int psu_idx, int fru_type, uint8_t *fru_data, int max_size)
{
    int present = 0;

    present = psu_present_from_fpga(psu_idx);
    if( present != 1 ) {
        return -1;
    }

    switch( fru_type ){
    case IPMI_PSU_GET_MODEL:
        return get_psu_model(psu_idx, fru_data, max_size);
    case IPMI_PSU_GET_SERIAL:
        return get_psu_serial(psu_idx, fru_data, max_size);
    case IPMI_PSU_GET_MFRID:
        return get_psu_mfrid(psu_idx, fru_data, max_size);
    case IPMI_PSU_GET_FANDIR:
        return get_psu_fandir(psu_idx, fru_data, max_size);
    case IPMI_PSU_GET_VER:
        return get_psu_ver(psu_idx, fru_data, max_size);
    default:
        break;
    }
    return -1;
}

int psu_info_get(int psu_idx, oem_ec_psu_data_t *psu_info)
{
    uint8_t fandir[8];
    char fs_name[16];
    int  hwmonIdx = 0, value = 0, i = 0;
    int64_t   value64 = 0;
    get_psu_fandir(psu_idx, fandir, sizeof(fandir));
    if( !strcmp((const char*)fandir, "F2B") ){
        psu_info->fandir = 1;
    }
    else if( !strcmp((const char*)fandir, "B2F") ){
        psu_info->fandir = 0;
    }

    hwmonIdx = get_psu_hwmon_idx(psu_idx);
    if( hwmonIdx == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    value = get_psu_pmbus_int_data(hwmonIdx, "psu_type");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->type = value ? 1 : 0;

    for( i=0; i<PSU_TEMP_NUM; i++ ){
        sprintf(fs_name, "temp%d_crit", i + 1);
        value = get_psu_pmbus_int_data(hwmonIdx, fs_name);
        if( value == -1 ){
            return sizeof(oem_ec_psu_data_t);
        }
        value /= 1000;
        psu_info->temp_thresold[i].crit[0] = value & 0xff;
        psu_info->temp_thresold[i].crit[1] = (value >> 8) & 0xff;

        sprintf(fs_name, "temp%d_lcrit", i + 1);
        value = get_psu_pmbus_int_data(hwmonIdx, fs_name);
        if( value == -1 ){
            return sizeof(oem_ec_psu_data_t);
        }
        value /= 1000;
        psu_info->temp_thresold[i].lcrit[0] = value & 0xff;
        psu_info->temp_thresold[i].lcrit[1] = (value >> 8) & 0xff;
    }

    value = get_psu_pmbus_int_data(hwmonIdx, "in1_crit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in1_crit[0] = value & 0xff;
    psu_info->in1_crit[1] = (value >> 8) & 0xff;
    psu_info->in1_crit[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "in1_lcrit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in1_lcrit[0] = value & 0xff;
    psu_info->in1_lcrit[1] = (value >> 8) & 0xff;
    psu_info->in1_lcrit[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "in1_max");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in1_max[0] = value & 0xff;
    psu_info->in1_max[1] = (value >> 8) & 0xff;
    psu_info->in1_max[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "in1_min");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in1_min[0] = value & 0xff;
    psu_info->in1_min[1] = (value >> 8) & 0xff;
    psu_info->in1_min[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "in2_crit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in2_crit[0] = value & 0xff;
    psu_info->in2_crit[1] = (value >> 8) & 0xff;
    psu_info->in2_crit[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "in2_lcrit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->in2_lcrit[0] = value & 0xff;
    psu_info->in2_lcrit[1] = (value >> 8) & 0xff;
    psu_info->in2_lcrit[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "curr1_crit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->curr1_crit[0] = value & 0xff;
    psu_info->curr1_crit[1] = (value >> 8) & 0xff;
    psu_info->curr1_crit[2] = (value >> 16) & 0xff;

    value = get_psu_pmbus_int_data(hwmonIdx, "curr2_crit");
    if( value == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->curr2_crit[0] = value & 0xff;
    psu_info->curr2_crit[1] = (value >> 8) & 0xff;
    psu_info->curr2_crit[2] = (value >> 16) & 0xff;

    value64 = get_psu_pmbus_int64_data(hwmonIdx, "power1_crit");
    if( value64 == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->power1_crit[0] = value64 & 0xff;
    psu_info->power1_crit[1] = (value64 >> 8) & 0xff;
    psu_info->power1_crit[2] = (value64 >> 16) & 0xff;
    psu_info->power1_crit[3] = (value64 >> 24) & 0xff;

    value64 = get_psu_pmbus_int64_data(hwmonIdx, "power2_crit");
    if( value64 == -1 ){
        return sizeof(oem_ec_psu_data_t);
    }
    psu_info->power2_crit[0] = value64 & 0xff;
    psu_info->power2_crit[1] = (value64 >> 8) & 0xff;
    psu_info->power2_crit[2] = (value64 >> 16) & 0xff;
    psu_info->power2_crit[3] = (value64 >> 24) & 0xff;

    return sizeof(oem_ec_psu_data_t);
}

ipmi_ret_t ipmi_app_get_psu_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    size_t respLen = 0;
    unsigned char* reqData = static_cast<unsigned char*>(request);

    if (*dataLen == 1) {
        oem_ec_psu_get_t  resp_psu_info = {0};
        int ret = 0;
        uint8_t  psu_idx = *reqData;
        if( (psu_idx < 1) || (psu_idx > PSU_NUMBER_MAX) ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        ret = get_psu_info(psu_idx, &resp_psu_info);
        if( ret == -1 ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        respLen = sizeof(resp_psu_info);
        std::memcpy(response, &resp_psu_info, sizeof(resp_psu_info));
    }
    else if (*dataLen == 2) {
        uint8_t  fru_data[FRU_DATA_LEN] = {0};
        int  fru_len = 0;
        uint8_t  psu_idx = *reqData;
        if( (psu_idx < 1) || (psu_idx > PSU_NUMBER_MAX) ){
            *dataLen = 0;
            return IPMI_CC_SENSOR_INVALID;
        }
        uint8_t  fru_type = *(reqData+1);
        switch( fru_type ){
        case IPMI_PSU_GET_MODEL:
        case IPMI_PSU_GET_SERIAL:
        case IPMI_PSU_GET_MFRID:
        case IPMI_PSU_GET_FANDIR:
        case IPMI_PSU_GET_VER:
        case IPMI_PSU_GET_DATA:
            break;
        default:
            *dataLen = 0;
            return IPMI_CC_INVALID_FIELD_REQUEST;
        }
        if( fru_type != IPMI_PSU_GET_DATA ){
            fru_len = psu_fru_get(psu_idx, fru_type, fru_data, sizeof(fru_data));
            if( fru_len == -1 ){ //Error case(i2c disable or unpresent), show 32 number of 0xff
                fru_len = sizeof(fru_data);
                memset(&fru_data, 0xff, fru_len);
            }
            respLen = fru_len;
            std::memcpy(response, &fru_data, fru_len);
        }
        else{
            oem_ec_psu_data_t psu_info;
            memset(&psu_info, 0xff, sizeof(psu_info));
            respLen = psu_info_get(psu_idx, &psu_info);
            std::memcpy(response, &psu_info, respLen);
        }
    }
    else{
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    *dataLen = respLen;
    return IPMI_CC_OK;
}

#if 0
int eeprom_write_protect(const char *fru, const char *compoment, const char *operation)
{
    char command[100];
    int ret;

    sprintf(command, "/usr/local/bin/eeprom-util %s --write_protect %s %s",
            fru, compoment, operation);
    ret = system(command);

    return ret;
}

ipmi_ret_t set_eeprom_hwmon_value(int offset, unsigned char len, unsigned char *buffer)
{
    int ret;
    //int ret_wp;
    int idx = 0;
    char path[80];

    //ret_wp = eeprom_write_protect("mb", "fru", "disable");
    //if (ret_wp) {
    //    return IPMI_CC_RESPONSE_ERROR;
    //}

    sprintf(path, SYS_I2C_EEPROM_FMT, EEPROM_I2C_BUS, EEPROM_I2C_ADDR);
    FILE *io = fopen(path, "w");
    if (!io) {
        return IPMI_CC_SENSOR_INVALID;
    }

    if (offset) fseek(io, offset, SEEK_SET);
    do {
        ret = fwrite(&buffer[idx], 1, len, io);
        len -= ret;
        idx += ret;
    } while ((ret > 0) && (len > 0));
    fclose(io);

    //ret_wp = eeprom_write_protect("mb", "fru", "enable");
    //if (ret_wp) {
    //    return IPMI_CC_RESPONSE_ERROR;
    //}

    if (ret) {
        return IPMI_CC_OK;
    } else {
        return IPMI_CC_INVALID;
    }
}

ipmi_ret_t ipmi_app_get_eeprom_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char offset, eeprom_len;
    uint8_t  *eeprom_data = (uint8_t *)response;
    unsigned char* reqData = static_cast<unsigned char*>(request);

    if (*dataLen != 2){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    offset = *reqData;
    eeprom_len = *(reqData+1);
    if (eeprom_len > EEPROM_MAX_LEN){
        *dataLen = 0;
        return IPMI_CC_REQUESTED_TOO_MANY_BYTES;
     }
     if ((offset + eeprom_len) > EEPROM_BLOCK_SIZE){
        *dataLen = 0;
        return IPMI_CC_PARM_OUT_OF_RANGE;
    }

    ipmi_ret_t ret = get_eeprom_hwmon_value(offset, eeprom_len, eeprom_data,
                                            EEPROM_I2C_BUS, EEPROM_I2C_ADDR);
    if( ret != IPMI_CC_OK ){
		*dataLen = 0;
    }
    *dataLen = eeprom_len;
    //std::memcpy(response, &eeprom_data, eeprom_len);
    return ret;
}

ipmi_ret_t ipmi_app_set_eeprom_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    size_t offset, eeprom_len;
    uint8_t  *eeprom_data;
    unsigned char* reqData = static_cast<unsigned char*>(request);
    if (*dataLen <= 2){
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    offset = *reqData;
    eeprom_len = *(reqData+1);
    if (eeprom_len > EEPROM_MAX_LEN){
        *dataLen = 0;
        return IPMI_CC_REQUESTED_TOO_MANY_BYTES;
    }
    if ((offset + eeprom_len) > EEPROM_BLOCK_SIZE){
        *dataLen = 0;
        return IPMI_CC_PARM_OUT_OF_RANGE;
    }
    if (*dataLen != (eeprom_len+2)){
	    *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    *dataLen = 0;
    eeprom_data = reqData + 2;

    return set_eeprom_hwmon_value(offset, eeprom_len, eeprom_data);
}
#endif

int get_sensor_cpld_version(int hwmIdx, int ver[])
{
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "cpld_version");
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "0x%02x 0x%02x", &ver[0], &ver[1]);
    fclose(io);
    if( ret <= 0 ){
        return -2;
    }
    return ret;
}

int get_sensor_cpld_reg_val(int hwmIdx, int reg)
{
    int value = 0;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "reg_offset");
    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%x", reg);
    fclose(io);
    if( ret <= 0 ){
        return -1;
    }
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "reg_value");
    io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    ret = std::fscanf(io, "%x", &value);
    fclose(io);
    if( ret > 0 ){
        return value;
    }
    else{
        return 0xff;
    }
}

int set_sensor_cpld_reg_val(int hwmIdx, int reg, int value)
{
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "reg_offset");
    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%x", reg);
    fclose(io);
    if( ret <= 0 ){
        return -1;
    }
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, "reg_value");
    io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    ret = std::fprintf(io, "%x", value);
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
}

static int get_cpld_capability(unsigned char* capData, ipmi_data_len_t cap_len)
{
    int i;
    for( i=0; i < CPLD_DEVS_NUM_MAX; i++ ){
        *(capData + i) = cpld_i2c_addr_array[i] & 0xff;
    }
    *cap_len = CPLD_DEVS_NUM_MAX;

    return 0;
}

ipmi_ret_t ipmi_app_get_cpld_version(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    unsigned char* respData = static_cast<unsigned char*>(response);
    int version[2] = {0};

    if (*dataLen == 0) {
        get_cpld_capability(respData, dataLen);
        return IPMI_CC_OK;
    }

    if (*dataLen != 1) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    uint8_t  reg_index = *reqData;
    int hwmIdx = 0, ver_num = 0, i = 0;

    switch( reg_index ){
    case CPLD_FPGA_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
        break;
    case CPLD_FAN_CPLD_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
        break;
    default:
        return IPMI_CC_INVALID_FIELD_REQUEST;
    }
    if( hwmIdx == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }

    ver_num = get_sensor_cpld_version(hwmIdx, version);
    if( ver_num == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }
    if( ver_num == -2 ){
        return IPMI_CC_RESPONSE_ERROR;
    }

    *dataLen = ver_num;
    for( i=0; i<ver_num; i++ ){
        *(respData+i) = version[i] & 0xff;
    }
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_get_cpld_reg(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    unsigned char* respData = static_cast<unsigned char*>(response);

    if (*dataLen != 2) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    uint8_t  reg_index = *reqData;
    uint8_t  reg_offset = *(reqData+1);
    int hwmIdx = 0, reg_val;

    switch( reg_index ){
    case CPLD_FPGA_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
        break;
    case CPLD_FAN_CPLD_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
		break;
    default:
        return IPMI_CC_INVALID_FIELD_REQUEST;
    }
    if( hwmIdx == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }

    reg_val = get_sensor_cpld_reg_val(hwmIdx, reg_offset);
    if( reg_val == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }

    *respData = reg_val & 0xff;
    *dataLen = 1;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_set_cpld_reg(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);

    if (*dataLen != 3) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    uint8_t  reg_index = *reqData;
    uint8_t  reg_offset = *(reqData+1);
    uint8_t  reg_value = *(reqData+2);
    int hwmIdx = 0, reg_val;

    switch( reg_index ){
    case CPLD_FPGA_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
        break;
    case CPLD_FAN_CPLD_ADDR:
        hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
		break;
    default:
        return IPMI_CC_INVALID_FIELD_REQUEST;
    }
    if( hwmIdx == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }

    reg_val = set_sensor_cpld_reg_val(hwmIdx, reg_offset, reg_value);
    if( reg_val == -1 ){
        return IPMI_CC_SENSOR_INVALID;
    }

    *dataLen = 0;
    return IPMI_CC_OK;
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

static void log_journal_persistent_data(int type)
{
    char messag[40];
    switch( type ){
    case PERSISTENT_DATA_START_I2C_SCAN:
        sprintf(messag, "%s", "ipmi/oem: acc i2c bus started");
        phosphor::logging::log<phosphor::logging::level::INFO>(
            "ipmi/oem: acc i2c bus started");
        break;
    case PERSISTENT_DATA_STOP_I2C_SCAN:
        sprintf(messag, "%s", "ipmi/oem: acc i2c bus stopped");
        phosphor::logging::log<phosphor::logging::level::INFO>(
            "ipmi/oem: acc i2c bus stopped");
        break;
    case PERSISTENT_DATA_START_FAN_CTRL:
        sprintf(messag, "%s", "ipmi/oem: acc fan-ctrl started");
        phosphor::logging::log<phosphor::logging::level::INFO>(
            "ipmi/oem: acc fan-ctrl started");
        break;
    case PERSISTENT_DATA_STOP_FAN_CTRL:
        sprintf(messag, "%s", "ipmi/oem: acc fan-ctrl stopped");
        phosphor::logging::log<phosphor::logging::level::INFO>(
            "ipmi/oem: acc fan-ctrl stopped");
        break;
    default:
        return;
    }

    FILE *io = fopen(BMC_CRITICAL_FILE, "a");
    if( !io ){
        return;
    }
    std::fprintf(io, "%s %s\n", time_the_current(), messag);
    fclose(io);

    return;
}

using sdbusplus::exception::SdBusError;
constexpr auto SYSTEMD_SERVICE = "org.freedesktop.systemd1";
constexpr auto SYSTEMD_OBJ_PATH = "/org/freedesktop/systemd1";
constexpr auto SYSTEMD_INTERFACE = "org.freedesktop.systemd1.Manager";
constexpr auto SYSTEMD_PROPERTY_IFACE = "org.freedesktop.DBus.Properties";
constexpr auto SYSTEMD_INTERFACE_UNIT = "org.freedesktop.systemd1.Unit";
constexpr auto ACTIVE_STATE = "active";
constexpr auto ACTIVATING_STATE = "activating";

constexpr auto FRU_EEPROM_SRV = "fru-eeprom.service";
constexpr auto PWM_STATE_MANAGE_SRV = "pwm-state-manage.service";
constexpr auto PWM_POWER_STATE_SRV = "pwm-power-state.service";
constexpr auto EC_FAN_CTRL_SRV = "ec-fan-ctrl.service";
constexpr auto PSU_STATE_MONITOR_SRV = "psu-state-monitor.service";
constexpr auto EC_OEM_RESET_SRV_fmt = "oem-reset-chip@%s.service";

int stateActive(const std::string& target)
{
    ////sdbusplus::message::variant<std::string> currentState;
    //std::variant<std::string> currentState;
    //sdbusplus::message::object_path unitTargetPath;
    //sdbusplus::bus::bus bus{ipmid_get_sd_bus_connection()};
    //
    /*
     * Return 1 indicated BMC installation.
     * So, when ONIE writes TLV EEPROM,
     * it'll also writes MB EEPROM (IPMI is supported) via BMC.
     * If not, ONIE writes MB EEPROM by I2C directly instead of BMC IPMI.
     */
    return 1;
    //auto method = bus.new_method_call(SYSTEMD_SERVICE, SYSTEMD_OBJ_PATH,
    //                                        SYSTEMD_INTERFACE, "GetUnit");
    //
    //method.append(target);
    //
    //try
    //{
    //    auto result = bus.call(method);
    //    result.read(unitTargetPath);
    //}
    //catch (const SdBusError& e)
    //{
    //    log<level::ERR>("Error in GetUnit call", entry("ERROR=%s", e.what()));
    //    return -1;
    //}
    //
    //method = bus.new_method_call(
    //    SYSTEMD_SERVICE,
    //    static_cast<const std::string&>(unitTargetPath).c_str(),
    //    SYSTEMD_PROPERTY_IFACE, "Get");
    //
    //method.append(SYSTEMD_INTERFACE_UNIT, "ActiveState");
    //
    //try
    //{
    //    auto result = bus.call(method);
    //    result.read(currentState);
    //}
    //catch (const SdBusError& e)
    //{
    //    log<level::ERR>("Error in ActiveState Get",
    //                    entry("ERROR=%s", e.what()));
    //    return -1;
    //}
    //
    //const auto& currentStateStr =
    //    //sdbusplus::message::variant_ns::get<std::string>(currentState);
    //    std::get<std::string>(currentState);
    //return currentStateStr == ACTIVE_STATE;
    //return 0;
}

int stateStop(const std::string& target)
{
    sdbusplus::message::object_path jobPath;
    sdbusplus::bus::bus bus{ipmid_get_sd_bus_connection()};

    auto method = bus.new_method_call(SYSTEMD_SERVICE, SYSTEMD_OBJ_PATH,
                                            SYSTEMD_INTERFACE, "StopUnit");

    method.append(target, "replace");

    try
    {
        auto result = bus.call(method);
        result.read(jobPath);
    }
    catch (const SdBusError& e)
    {
        log<level::ERR>("Error in GetUnit call", entry("ERROR=%s", e.what()));
        return -1;
    }

    return 0;
}

int stateStart(const std::string& target)
{
	sdbusplus::message::object_path jobPath;
    sdbusplus::bus::bus bus{ipmid_get_sd_bus_connection()};

    auto method = bus.new_method_call(SYSTEMD_SERVICE, SYSTEMD_OBJ_PATH,
                                            SYSTEMD_INTERFACE, "StartUnit");

    method.append(target, "replace");

    try
    {
		auto result = bus.call(method);
        result.read(jobPath);
    }
    catch (const SdBusError& e)
    {
		log<level::ERR>("Error in GetUnit call", entry("ERROR=%s", e.what()));
        return -1;
    }

    return 0;
}

int sysfs_status_i2c_scan(uint8_t *err_srv)
{

    int i = 0, ret = 0;
    const char *srv_name[3] = { FRU_EEPROM_SRV, PSU_STATE_MONITOR_SRV, EC_FAN_CTRL_SRV };
    for( i = 0; i < ( (int)sizeof(srv_name)/(int)sizeof(srv_name[0]) ); i++ )
    {
        ret = stateActive(srv_name[i]);
        if( ret < 1 ) {
            *err_srv |= ( 1 << i );
        }
    }
    if( *err_srv == SERVICE_ALL_INACTIVE ) {
        return 0;
    }
    else {
        return 1;
    }
}

int sysfs_stop_i2c_scan(void)
{
    int ret = 0;
    char command[36];
    sprintf(command, "/usr/bin/i2c_mux72_76.sh unbind &");
    ret = system(command);
    if( ret != 0 )
        return IPMI_CC_RESPONSE_ERROR;
    else
        return IPMI_CC_OK;
}

int sysfs_start_i2c_scan(void)
{
    int ret = 0;
    char command[36];
    sprintf(command, "/usr/bin/i2c_mux72_76.sh bind &");
    ret = system(command);
    if( ret != 0 )
        return IPMI_CC_RESPONSE_ERROR;
    else
        return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_stop_i2c_scan(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int ret = 0;
    *dataLen = 0;
    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    ret = sysfs_stop_i2c_scan();

    if( ret == IPMI_CC_OK ){
        log_journal_persistent_data(PERSISTENT_DATA_STOP_I2C_SCAN);
    }
    return ret;
}

ipmi_ret_t ipmi_app_start_i2c_scan(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int ret = 0;
    *dataLen = 0;
    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    ret = sysfs_start_i2c_scan();

    if( ret == IPMI_CC_OK ){
        log_journal_persistent_data(PERSISTENT_DATA_START_I2C_SCAN);
    }
    return ret;
}

ipmi_ret_t ipmi_app_power_cmd(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    return IPMI_CC_SENSOR_INVALID;
}

ipmi_ret_t ipmi_app_status_i2c_oem(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    size_t respLen = 0;
    uint8_t status_data[2];
    uint8_t err_srv = 0;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    int reg_val = sysfs_status_i2c_scan(&err_srv);

    if( reg_val == -1 ) {
        return IPMI_CC_RESPONSE_ERROR;
    }
    else if( reg_val == 0 ) {
        status_data[0] = 0x00;
    }
    else {
        status_data[0] = 0x01;
    }
    status_data[1] = err_srv;

    respLen = sizeof(status_data);
    std::memcpy(response, &status_data, sizeof(status_data));
    *dataLen = respLen;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_bmc_halt(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{

    int ret = 0;
    char command[28];
    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/bin/bmchalt.sh &");
    ret = system(command);
    if( ret != 0 )
        return IPMI_CC_RESPONSE_ERROR;
    else
        return IPMI_CC_OK;
}

int soc_get_flash_id(void)
{
    char  command[80];
    char  i2cbuf[20];
    char  *pchar;
    int   reg_val;
    int   ret;
    
    sprintf(command, "devmem 0x1E620064 8");
    FILE *fpRead;
    fpRead = popen(command, "r");
    if( !fpRead ){
        return -1;
    }
    pchar = fgets(i2cbuf, sizeof(i2cbuf), fpRead);
    pclose(fpRead);
    if( NULL == pchar ){
        return -1;
    }
    reg_val = strtol(i2cbuf, NULL, 16);
    ret = (reg_val & 0x10) >> 4;
    if( ret ){
        return 1;  /* Slave flash */
    }
    else{
        return 0;  /* Master flash */
    }
}

int soc_switch_flash_id(void)
{
    int flash_id = soc_get_flash_id();
    char  command[80];
    char  i2cbuf[20];
    char  *pchar;
    int   reg_val;
    /* get openbmc boot flash ID */
    sprintf(command, "devmem 0x1e620064 32");
    FILE *fpRead;
    fpRead = popen(command, "r");
    if( !fpRead ){
        return -1;
    }
    pchar = fgets(i2cbuf, sizeof(i2cbuf), fpRead);
    pclose(fpRead);
    if( NULL == pchar ){
        return -1;
    }
    reg_val = strtol(i2cbuf, NULL, 16);
    if( !flash_id ){
        reg_val = 0x01;  // enable WDT
    }
    else{
        reg_val = 0x09;
    }

    /* enable aspeed watchdog to boot from other flash */
    sprintf(command, "devmem  0x1e620064 32 0x%08x", reg_val);
    fpRead = popen(command, "r");
    if( !fpRead ){
        return -1;
    }
    pchar = fgets(i2cbuf, sizeof(i2cbuf), fpRead);
    pclose(fpRead);

    /* enter shutdown-shell to stop all services and deallocate resources */
    system("halt &");

    return 0;
}

ipmi_ret_t ipmi_app_get_flash_id(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* respData = static_cast<unsigned char*>(response);
    if (*dataLen != 0) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    int reg_val = soc_get_flash_id();
    if( reg_val == -1 ){
        return IPMI_CC_RESPONSE_ERROR;
    }
    *respData = (reg_val + 1) & 0xff;
    *dataLen = 1;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_switch_flash(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    if (*dataLen != 0) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    int ret = soc_switch_flash_id();
    if( ret == -1 ){
        return IPMI_CC_RESPONSE_ERROR;
    }
    return IPMI_CC_OK;
}

int get_sys_led_status(const char *led_type)
{
    int value = 0;
    char path[56];

    sprintf(path, SYS_LEDS_PATH_FMT, led_type);

    FILE *io = fopen(path, "r");
    if( !io ) {
        return -1;
    }
    int ret = std::fscanf(io, "%d", &value);
    fclose(io);

    if( ret > 0 )
    {
        return value;
    }
    else
    {
        return -1;
    }
}

int get_sys_led_blink_status(const char *led_type)
{
    char trigger_ch[256];
    char path[56];

    sprintf(path, SYS_LEDS_BLINK_PATH_FMT, led_type);

    FILE *io = fopen(path, "r");
    if( !io ) {
        return -1;
    }
    int ret = fread(&trigger_ch, 1, sizeof(trigger_ch) - 1, io);
    fclose(io);

    if( ret > 0 )
    {
        trigger_ch[sizeof(trigger_ch)-1] = '\0';
        if( strstr(trigger_ch, "[timer]") ){
            return 1;
        }
        else{
            return 0;
        }
    }
    else
    {
        return -1;
    }
}

int set_sys_led_status(const char *led_type, int led_value)
{
    char path[56];

    sprintf(path, SYS_LEDS_PATH_FMT, led_type);

    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%d\n", led_value);
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
}

int set_sys_led_blink(const char *led_type, int blink_value)
{
    char path[56];

    sprintf(path, SYS_LEDS_BLINK_PATH_FMT, led_type);

    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%s\n", blink_value ? "timer" : "none");
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
}

const char *system_led_type[ec_oem_led_max] = {
    "identify", "fan", "diag", "psu"
};

ipmi_ret_t ipmi_app_get_led_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    size_t respLen = 0;
    int led_val;
    oem_ec_system_led_t resp;

    if (*dataLen != 0) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    for( int i=0; i<ec_oem_led_max; i++ ){
        resp.led_value[i] = 0;
        led_val = get_sys_led_blink_status(system_led_type[i]);
        if( led_val == -1 ){
            return IPMI_CC_SENSOR_INVALID;
        }
        if( led_val & 1 ){
            resp.led_value[i] |= SYSTEM_LED_BLINK;
        }
        led_val = get_sys_led_status(system_led_type[i]);
        if( led_val == -1 ){
            return IPMI_CC_SENSOR_INVALID;
        }
        if( led_val >= 2 ){ /* generic: colors, amber, orange */
            resp.led_value[i] |= SYSTEM_LED_AMBER;
        }
        else{
            if( led_val & FPGA_COLOR_BLUE_BIT ){
                resp.led_value[i] |= SYSTEM_LED_BLUE;
            }
            if( led_val & FPGA_COLOR_GREEN_BIT ){
               resp.led_value[i] |= SYSTEM_LED_GREEN;
            }
            if( led_val & FPGA_COLOR_RED_BIT ){
                resp.led_value[i] |= SYSTEM_LED_RED;
            }
        }
    } /* of led types */

    respLen = sizeof(resp);
    std::memcpy(response, &resp, sizeof(resp));
    *dataLen = respLen;

    return IPMI_CC_OK;
}

static unsigned char leds_allowed_array[ec_oem_led_max][LED_COLOR_TYPE_NUM] = {
    {SYSTEM_LED_GREEN, SYSTEM_LED_AMBER_BLINK, SYSTEM_LED_OFF, 0xff, 0xff}, /* location */
    {SYSTEM_LED_GREEN, SYSTEM_LED_AMBER, SYSTEM_LED_OFF, 0xff, 0xff}, /* fan */
    {SYSTEM_LED_GREEN, SYSTEM_LED_AMBER, SYSTEM_LED_OFF, 0xff, 0xff}, /* diag */
    {SYSTEM_LED_GREEN, SYSTEM_LED_AMBER, SYSTEM_LED_OFF, 0xff, 0xff} /* psu */
};

ipmi_ret_t ipmi_app_set_led_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int ret = 0;
    unsigned char* reqData = static_cast<unsigned char*>(request);
    if (*dataLen != 2) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    unsigned char led_type = *reqData;
    unsigned char led_color = *(reqData+1);
    unsigned char led_value = 0, led_blink = 0;

    *dataLen = 0;
    if( (led_type > ec_oem_led_max) || !led_type){
        return IPMI_CC_PARM_OUT_OF_RANGE;
    }
    if( (led_type-1) != ec_oem_led_loc ){
        return IPMI_CC_SYSTEM_INFO_PARAMETER_NOT_SUPPORTED;
    }

    for( int i=0; i<LED_COLOR_TYPE_NUM; i++ ){
        if( leds_allowed_array[led_type-1][i] == 0xff ){
            return IPMI_CC_SYSTEM_INFO_PARAMETER_NOT_SUPPORTED;
        }
        else if( leds_allowed_array[led_type-1][i] == led_color ){
            break;
        }
    }

    led_blink = led_color & SYSTEM_LED_BLINK;

    /* check generic color first; these colors are ORed with other colors */
    if( led_color & SYSTEM_LED_AMBER ){
        led_value = FPGA_COLOR_AMBER_BIT;
    }
    else if( led_color & SYSTEM_LED_ORANGE ){
        led_value = FPGA_COLOR_ORANGE_BIT;
    }
    else{ /* check red/green/blue next, these colors can be ORed each other */
        if( led_color & SYSTEM_LED_RED ){
            led_value |= FPGA_COLOR_RED_BIT;
        }
        if( led_color & SYSTEM_LED_GREEN ){
            led_value |= FPGA_COLOR_GREEN_BIT;
        }
        if( led_color & SYSTEM_LED_BLUE ){ /* blue */
            led_value |= FPGA_COLOR_BLUE_BIT;
        }
    }

    set_sys_led_blink(system_led_type[led_type-1], 0); 

    ret = set_sys_led_status(system_led_type[led_type-1], led_value);
    if( ret < 0 ) {
        return IPMI_CC_SENSOR_INVALID;
    }

    if( led_blink ){
        set_sys_led_blink(system_led_type[led_type-1], 1); 
    }
    return IPMI_CC_OK;
}

constexpr auto BMC_UPDATER_INTERFACE_PATH = "xyz.openbmc_project.Common.FilePath";
constexpr auto PATH_PROPERTY = "Path";
constexpr auto BMC_UPDATER_SERVICE = "xyz.openbmc_project.Software.BMC.Updater";
constexpr auto BMC_UPDATER_INTERFACE_ACTIVE = "xyz.openbmc_project.Software.Activation";
constexpr auto REACTIVE_PROPERTY = "RequestedActivation";

ipmi_ret_t ipmi_app_get_dbus_updater_status(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    int count = 0;
    int hexstoi[BMC_UPDATER_IMG_ID_BYTE] = {0};
    int ret_bool=0;
    int temp_idx = 0;
    uint8_t temp[128] = {0}; /*ipmi max-length*/
    size_t respLen = 0;

    constexpr auto ROOT_PATH = "/";
    constexpr auto SETTINGS_MATCH = "software";

    if (*dataLen != 0) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    sdbusplus::bus::bus bus(ipmid_get_sd_bus_connection());
    std::vector<ipmi::DbusInterface> interfaces;
    interfaces.emplace_back(BMC_UPDATER_INTERFACE_ACTIVE);

    auto depth = 0;

    auto mapperCall = bus.new_method_call(ipmi::MAPPER_BUS_NAME, ipmi::MAPPER_OBJ,
                                          ipmi::MAPPER_INTF, "GetSubTree");

    mapperCall.append(ROOT_PATH, depth, interfaces);

    auto mapperReply = bus.call(mapperCall);
    if (mapperReply.is_method_error())
    {
        log<level::ERR>("Error in mapper call");
        elog<InternalFailure>();
    }

    ipmi::ObjectTree objectTree;
    mapperReply.read(objectTree);

    if (objectTree.empty())
    {
        log<level::ERR>("No Object has implemented the interface",
                        entry("INTERFACE=%s", BMC_UPDATER_INTERFACE_ACTIVE));
        elog<InternalFailure>();
    }

    ipmi::DbusObjectInfo objectInfo;

    auto next_obj = [&](auto beg) {
        return std::find_if(
            beg, objectTree.end(), [&SETTINGS_MATCH](const auto& object) {
            return (object.first.find(SETTINGS_MATCH) != std::string::npos);
        });
    };

    for ( auto obj = next_obj(objectTree.begin()); obj != objectTree.end(); ++obj )
    {
        auto match_object = obj->first;
        auto match_service = std::move(obj->second.begin()->first);

        ipmi::Value prop_Path  = ipmi::getDbusProperty(bus,
                                                       match_service,
                                                       match_object,
                                                       BMC_UPDATER_INTERFACE_PATH,
                                                       PATH_PROPERTY);
        ipmi::Value prop_Reactive = ipmi::getDbusProperty(bus,
                                                          match_service,
                                                          match_object,
                                                          BMC_UPDATER_INTERFACE_ACTIVE,
                                                          REACTIVE_PROPERTY);

        std::string ret;
        ret.assign( std::get<std::string>(prop_Reactive) );
        ret_bool = ( ret.substr(ret.length()-strlen("None"), strlen("None")).compare("None") ) ? 0x1 : 0x0;

        if(!std::get<std::string>(prop_Path).empty())
        {
            /*ex: 71b5a4cc*/
            hexstoi[0] = std::stoi(match_object.substr((match_object.length()-8), 2), 0, 16); /*get id(string) and switch to int ==> 71*/
            hexstoi[1] = std::stoi(match_object.substr((match_object.length()-6), 2), 0, 16); /*b5*/
            hexstoi[2] = std::stoi(match_object.substr((match_object.length()-4), 2), 0, 16); /*a4*/
            hexstoi[3] = std::stoi(match_object.substr((match_object.length()-2), 2), 0, 16); /*cc*/

            temp_idx = count * (BMC_UPDATER_IMG_ID_BYTE + 1);
            temp[temp_idx]   = hexstoi[0];
            temp[temp_idx+1] = hexstoi[1];
            temp[temp_idx+2] = hexstoi[2];
            temp[temp_idx+3] = hexstoi[3];
            temp[temp_idx+4] = ret_bool;

            count++;
            if( count > (int)(sizeof(temp)/5) ) {
                break;
            }
        }
    }

    if(count != 0) {
        respLen = count * 5;
        std::memcpy(response, &temp, (count * 5));
        *dataLen = respLen;
    }

    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_set_dbus_updater_status(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    DIR *dp;
    int count=0;
    char path_id[30]={0};
    struct dirent *dirp;
    struct stat time_status;

    std::vector <std::pair<long int, std::string>> sort_vec; /*<timestamp, image_id>*/
    unsigned char* reqData = static_cast<unsigned char*>(request);

    if ( (*dataLen != 0) && (*dataLen != BMC_UPDATER_IMG_ID_BYTE) ) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    if((dp = opendir(BMC_UPDATE_DIR)) == NULL) {
        return IPMI_CC_INVALID;
    }

    while((dirp = readdir(dp)) != NULL)
    {
        if(strlen(dirp->d_name) == BMC_UPDATER_IMG_ID_LEN)
        {
            sprintf(path_id, "%s/%s", BMC_UPDATE_DIR, dirp->d_name);
            if(stat(path_id, &time_status) == 0)
            {
                sort_vec.emplace_back(time_status.st_mtime, dirp->d_name);
                count++;
            }
        }
    }
    closedir(dp);

    if(count == 0) { /*Can not get any image_id*/
        return IPMI_CC_INVALID;
    }

    /*Sorting by timestamp*/
    struct sort_pred {
    bool operator()(const std::pair<long int, std::string> &left, const std::pair<long int, std::string> &right) {
        return left.first > right.first;}
    };
    std::sort( sort_vec.begin(), sort_vec.end(), sort_pred());

    std::string objPath;
    if(*dataLen == 0)
    {
        objPath = std::string(softwareRoot) + "/" + sort_vec.begin()->second;
    }
    else if(*dataLen == BMC_UPDATER_IMG_ID_BYTE)
    {
        int i = 0;
        uint8_t image_id[BMC_UPDATER_IMG_ID_BYTE] = {0};
        char image_id_str[BMC_UPDATER_IMG_ID_BYTE][3] = {0};
        char hex_char[BMC_UPDATER_IMG_ID_LEN+1] = {0};

        image_id[0] = *(reqData);
        image_id[1] = *(reqData+1);
        image_id[2] = *(reqData+2);
        image_id[3] = *(reqData+3);

        for(i=0; i<BMC_UPDATER_IMG_ID_BYTE; i++)
        {
            if(image_id[i] <= 0x0f) {
                sprintf(image_id_str[i], "0%x", image_id[i]); /*0x3 => 03*/
            } else {
                sprintf(image_id_str[i], "%x", image_id[i]);
            }
        }
        sprintf(hex_char, "%s%s%s%s",image_id_str[0],image_id_str[1],image_id_str[2],image_id_str[3]);
        std::string hex_string(hex_char);

        auto it = std::find_if(sort_vec.begin(),
                       sort_vec.end(),
                      [&hex_string](const std::pair<long int, std::string>& p)
                      { return p.second == hex_string; });

        if(it != sort_vec.end()) /*found*/
        {
            objPath = std::string(softwareRoot) + "/" + hex_string;
        } else {                 /*not found*/
            return IPMI_CC_INVALID;
        }
    }

    sdbusplus::bus::bus bus(ipmid_get_sd_bus_connection());
    ipmi::setDbusProperty(bus,
                          BMC_UPDATER_SERVICE,
                          objPath,
                          activationIntf,
                          REACTIVE_PROPERTY,
                          std::string("xyz.openbmc_project.Software.Activation.RequestedActivations.Active"));
    *dataLen = 0;
    return IPMI_CC_OK;
}

constexpr auto ACC_POST_CODE_SERV = "xyz.openbmc_project.State.Boot.Raw";
constexpr auto ACC_POST_CODE_OBJ = "/xyz/openbmc_project/state/boot/raw0";
constexpr auto ACC_POST_CODE_INTF = "xyz.openbmc_project.State.Boot.Raw";
constexpr auto ACC_POST_CODE_PROP = "Value";

int get_post_code_value(int& value)
{
    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
    //ipmi::Value value_d;
	using postcode_t = std::tuple<uint64_t, std::vector<uint8_t>>;
   
    try
    {
        auto method = buus.new_method_call(ACC_POST_CODE_SERV, ACC_POST_CODE_OBJ,"org.freedesktop.DBus.Properties", "Get");
        method.append(ACC_POST_CODE_INTF, ACC_POST_CODE_PROP);
        
        auto reply = buus.call(method);
        std::variant<postcode_t> postCode;
        reply.read(postCode);
        
        value = std::get<0>(std::get<postcode_t>(postCode)) & 0xffffffff;
    }
    catch (std::exception& e)
    {
        log<level::INFO>("Failure to read postcode value from D-Bus object",
                         entry("OBJECT_PATH=%s", ACC_POST_CODE_OBJ),
                         entry("INTERFACE=%s", ACC_POST_CODE_INTF));
        log<level::INFO>(ACC_POST_CODE_SERV,
                         entry("OBJECT_PATH=%s", ACC_POST_CODE_OBJ),
                         entry("INTERFACE=%s", ACC_POST_CODE_INTF));
        log<level::INFO>(e.what(),
                         entry("OBJECT_PATH=%s", ACC_POST_CODE_OBJ),
                         entry("INTERFACE=%s", ACC_POST_CODE_INTF));
        return IPMI_CC_SENSOR_INVALID;
    }

    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_get_post_code_value(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *post_code = (uint8_t *)response;
    int value;

    if (*dataLen != 0){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    int ret = get_post_code_value(value);
    if( ret != 0 ){
        return ret;
    }
    *dataLen = 1;
    *post_code = value & 0xFF;
    return IPMI_CC_OK;
}

#define COLD_START             0
#define WARM_START             1
#define MUX_RESET             2
#define CYCLE_PSU             3
#define CYCLE_OTP             4

template<typename ... Args>
static std::string string_format( const std::string& format, Args ... args )
{
    size_t size = snprintf( nullptr, 0, format.c_str(), args ... ) + 1; // Extra space for '\0'
    if( size <= 0 ){ throw std::runtime_error( "Error during formatting." ); }
    std::unique_ptr<char[]> buf( new char[ size ] );
    snprintf( buf.get(), size, format.c_str(), args ... );
    return std::string( buf.get(), buf.get() + size - 1 ); // We don't want the '\0' inside
}

static void indicate_oem_reset_type(int type, std::string& srv_name)
{
    std::vector<std::string> str_v = {
			"cold_start_mac",
            "warm_reset_mac",
            "reset_i2c_mux",
            "cold_psu",
            "cycle_otp"
    };

    srv_name.assign(string_format(EC_OEM_RESET_SRV_fmt, str_v[type].c_str()));
    return;
}

static int reset_mac(int reset_type)
{
	std::string service_name;
    int ret = 0;
    switch( reset_type ){
    case COLD_START:
    case WARM_START:
        indicate_oem_reset_type(reset_type, service_name);
        ret = stateStart(service_name);
        break;
    default:
        return 1;
    }
    return ret;
}

static int reset_i2c_mux(void)
{
    std::string service_name;
    int ret = 0;
    indicate_oem_reset_type(MUX_RESET, service_name);
    ret = stateStart(service_name);
    return ret;
}

static int cycle_psu(void)
{
    std::string service_name;
    int ret = 0;
    indicate_oem_reset_type(CYCLE_PSU, service_name);
    ret = stateStart(service_name);
    return ret;
}

static int cycle_otp(void)
{
    std::string service_name;
    int ret = 0;
    indicate_oem_reset_type(CYCLE_OTP, service_name);
    ret = stateStart(service_name);
    return ret;
}

#define MAGIC_NUM_INVALID       -1
#define DEV_RNG_HW              "/dev/random"
#define RESERVOIR_NUM          512

static uint16_t reset_magic_num = (uint16_t)MAGIC_NUM_INVALID;
static int magi_num_idx = 0;
static int magi_reservoir_initialized = 0;
static uint16_t magic_num_reservoir[RESERVOIR_NUM] = {(uint16_t)MAGIC_NUM_INVALID};

static int get_rst_magic_reservoir(uint16_t *magic_num_reservoir)
{
    int ret = 0, size = 0, off = 0;
    uint8_t *buffer = NULL;
    int rng_fd = open(DEV_RNG_HW, O_RDONLY);
    if( rng_fd == -1 ){
        return -1;
    }
    size = sizeof(magic_num_reservoir[0]) * RESERVOIR_NUM;
    buffer = (uint8_t *)&magic_num_reservoir[0];

    while (size > 0) {
        do {
            ret = read(rng_fd, buffer + off, size);
        } while ((ret == -1) && (errno == EINTR));
        if (ret <= 0)
            break;
        off += ret;
        size -= ret;
    }
    close(rng_fd);
    if( ret <= 0 ){
        return -1;
    }
    magi_reservoir_initialized = 1;
    return 0;
}

static int get_rst_magic_num(void)
{
    uint16_t  ret_val = 0;
    magi_num_idx %= RESERVOIR_NUM;
    if( !magi_reservoir_initialized ){
        get_rst_magic_reservoir(magic_num_reservoir);
    }
    ret_val = magic_num_reservoir[magi_num_idx];
    ++magi_num_idx;
    return ret_val;
}

static void reset_magicnum_handler(void)
{
    reset_magic_num = (uint16_t)MAGIC_NUM_INVALID;
}

ipmi_ret_t ipmi_app_reset_cmd(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    unsigned char* respData = static_cast<unsigned char*>(response);
    int ret = 0;
    uint16_t magic_num_get = 0;

    if(*dataLen == 0) { /* get magnic number */
        *dataLen = sizeof(reset_magic_num);
        reset_magic_num = get_rst_magic_num();
        std::memcpy(respData, &reset_magic_num, sizeof(reset_magic_num));
        return IPMI_CC_OK;
    }
	
    if (*dataLen != 6) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
	
    *dataLen = 0;
    if( reset_magic_num == (uint16_t)MAGIC_NUM_INVALID ){
        return IPMI_CC_INVALID;
    }

    uint8_t  bmc_reset = *reqData; /* for cold start, it cold start mainboard & cpu */
    uint8_t  cpu_reset = *(reqData + 1);
    uint8_t  brcm_reset = *(reqData + 2);
    uint8_t  reset_type = *(reqData + 3);
    memcpy(&magic_num_get, reqData + 4, sizeof(uint16_t));

    if( magic_num_get != reset_magic_num ){
		return IPMI_CC_ILLEGAL_COMMAND;
    }
    if( reset_type == WARM_START ){
        if( !( (!bmc_reset && cpu_reset && brcm_reset) ||
               (!bmc_reset && cpu_reset && !brcm_reset) ||
            (!bmc_reset && !cpu_reset && brcm_reset) ||
               (bmc_reset && !cpu_reset && !brcm_reset) ||
               (bmc_reset && cpu_reset && brcm_reset) ) 
        ){ /* not in the valid reset command combination */
			return IPMI_CC_ILLEGAL_COMMAND;
        }
        if( brcm_reset ){
            ret = get_cpld_hwmon_idx(CPLD_FPGA_IDX); /* check system file exists */
            if( ret == -1 ) goto FX_ERROR;

            ret = reset_mac(WARM_START);
            if( ret != 0 ) goto FX_ERROR;
        }
        if( cpu_reset ){
            run_power_reset(WARM_RESTART_CPU);
        }
        if( bmc_reset ){
            goto FX_ERROR;
        }
        reset_magicnum_handler();
    }
    else if (reset_type == COLD_START){
        if( !( (!bmc_reset && cpu_reset && !brcm_reset) ||
            (!bmc_reset && !cpu_reset && brcm_reset) ||
            (!bmc_reset && cpu_reset && brcm_reset) )
        ){ /* not in the valid reset command combination */
            return IPMI_CC_ILLEGAL_COMMAND;
        }

        if( cpu_reset && brcm_reset ){
            run_power_reset(COLD_START_SYSTEM);
        }
        if( cpu_reset && !brcm_reset ){
            run_power_reset(COLD_START_CPU);
        }
        if( brcm_reset && !cpu_reset ){
            ret = get_cpld_hwmon_idx(CPLD_FPGA_IDX); /* check system file exists */
            if( ret == -1 ) goto FX_ERROR;

            ret = reset_mac(COLD_START);
            if( ret == -1 ) goto FX_ERROR;
        }
        reset_magicnum_handler();
    }
    else {
        return IPMI_CC_ILLEGAL_COMMAND;
    }
    return IPMI_CC_OK;

FX_ERROR:
    return IPMI_CC_SENSOR_INVALID;
}

void register_netfn_oem3_functions(void)
{
    // <oem get thermal info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_THERMAL_DATA, nullptr,
                           ipmi_app_get_temp_info, PRIVILEGE_USER);

    // <oem set thermal info>
    // use this type call back template function, can get channel information
    // we need to constrain command from network interface channel to set temperatures.
    ipmi::registerHandler(ipmi::prioOpenBmcBase, NETFUN_OEM_EC,
                           IPMI_CMD_SET_THERMAL_DATA, ipmi::Privilege::Admin,
                           ipmi_app_set_temp_info);

    // <oem get fan info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_FAN_DATA, nullptr,
                           ipmi_app_get_fan_info, PRIVILEGE_USER);

    // <oem set fan pwm>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_FAN_PWM, nullptr,
                           ipmi_app_set_fan_info, PRIVILEGE_OPERATOR);

    // <oem get psu info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_PSU_DATA, nullptr,
                           ipmi_app_get_psu_info, PRIVILEGE_USER);

    // <oem get eeprom info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_EEPROM_DATA, nullptr,
//                           ipmi_app_get_eeprom_info, PRIVILEGE_USER);

    // <oem set eeprom info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_EEPROM_DATA, nullptr,
//                           ipmi_app_set_eeprom_info, PRIVILEGE_OPERATOR);

    // <oem get front panel led info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_STATUS_LED, nullptr,
                           ipmi_app_get_led_info, PRIVILEGE_USER);

    // <oem set front panel led info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_STATUS_LED, nullptr,
                           ipmi_app_set_led_info, PRIVILEGE_OPERATOR);

    // <oem get cpld version>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_CPLD_VERSION, nullptr,
                           ipmi_app_get_cpld_version, PRIVILEGE_USER);
    
    // <oem get cpld register value>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_CPLD_DATA, nullptr,
                           ipmi_app_get_cpld_reg, PRIVILEGE_USER);

    // <oem set cpld register value>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_CPLD_DATA, nullptr,
                           ipmi_app_set_cpld_reg, PRIVILEGE_USER);

    // <oem stop scan i2c bus>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_STOP_I2C_SCAN, nullptr,
                           ipmi_app_stop_i2c_scan, PRIVILEGE_USER);

    // <oem start scan i2c bus>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_START_I2C_SCAN, nullptr,
                           ipmi_app_start_i2c_scan, PRIVILEGE_USER);

    // <oem bmc halt>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_BMC_HALT, nullptr,
                           ipmi_app_bmc_halt, PRIVILEGE_USER);

    // <oem reset machine>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_RESET_CMD, nullptr,
                           ipmi_app_reset_cmd, PRIVILEGE_ADMIN);

    // <oem get flash ID>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_FLASH_ID, nullptr,
                           ipmi_app_get_flash_id, PRIVILEGE_USER);

    // <oem switch flash>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SWITCH_FLASH, nullptr,
                           ipmi_app_switch_flash, PRIVILEGE_USER);

    // <oem set power commands>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_POWER_CMD, nullptr,
                           ipmi_app_power_cmd, PRIVILEGE_USER);

    // <oem get i2c bus scan status>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_SCAN_STATUS, nullptr,
                           ipmi_app_status_i2c_oem, PRIVILEGE_USER);

    // <oem get dbus updater status>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_DBUS_UPDATER_STATUS, nullptr,
                        ipmi_app_get_dbus_updater_status, PRIVILEGE_USER);

    // <oem set dbus updater status>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_DBUS_UPDATER_STATUS, nullptr,
                        ipmi_app_set_dbus_updater_status, PRIVILEGE_USER);

    // <oem get post code value>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_POST_CODE, nullptr,
                           ipmi_app_get_post_code_value, PRIVILEGE_USER);

    return;
}
