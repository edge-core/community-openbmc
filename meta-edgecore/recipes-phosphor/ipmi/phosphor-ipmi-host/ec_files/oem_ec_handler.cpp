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
#define  I2C_MUX_DRIVER            "pca954x"
#define  SYS_I2C_DEV_PATH_FMT	  "/sys/bus/i2c/devices/%d-00%x/hwmon/"
#define  SYS_I2C_BUS_DRV	"/sys/bus/i2c/drivers/%s/"
#define  SYS_I2C_EEPROM_FMT  "/sys/bus/i2c/devices/%d-%04x/eeprom"
#define  BMC_UPDATE_DIR  "/tmp/images"
//
//#define  PMBUS_STATUS_BIT_CML		1
//#define  PMBUS_STATUS_BIT_TEMP		2
//#define  PMBUS_STATUS_BIT_VIN_UV	3
//#define  PMBUS_STATUS_BIT_IOUT_OC	4
//#define  PMBUS_STATUS_BIT_VOUT_OV	5
//#define  PMBUS_STATUS_BIT_OFF		6
//#define  PMBUS_STATUS_BIT_FANS		10
//#define  PMBUS_STATUS_BIT_POWER_GOOD	11
//#define  PMBUS_STATUS_BIT_INPUT	13
//#define  PMBUS_STATUS_BIT_POUT		14
//#define  PMBUS_STATUS_BIT_VOUT		15
#define  EEPROM_MAX_LEN		128
#define  EEPROM_BLOCK_SIZE             256
#define  HWMON_ATTR_MAXLEN             48

#ifndef EEPROM_I2C_BUS
#define EEPROM_I2C_BUS 30
#endif
#ifndef EEPROM_I2C_ADDR
#define EEPROM_I2C_ADDR 0x56
#endif

#ifndef BMC_EEPROM_I2C_BUS
#define BMC_EEPROM_I2C_BUS 8
#endif
#ifndef BMC_EEPROM_I2C_ADDR
#define BMC_EEPROM_I2C_ADDR 0x56
#endif

//static const int cpld_i2c_bus_array[CPLD_DEVS_NUM_MAX] = {3, 3, 27, 28, 24};
//static const int cpld_i2c_addr_array[CPLD_DEVS_NUM_MAX] = {0x65, 0x68, 0x61, 0x62, 0x66};
//static const int psu_i2c_bus[PSU_NUMBER_MAX] = {17, 16};    //PSU1: 15-0059, PSU2: 14-0058
//static const int psu_i2c_addr[PSU_NUMBER_MAX] = {0x59, 0x58};
//static const int thermal_i2c_bus = 25;
//static const int thermal_i2c_reg[TEMP_NUMBER_MAX] = {0x48, 0x49, 0x4a, 0x4b,
//                                 0x4c, 0x4e, 0x4f};
//static const int eeprom_psu_bus[PSU_NUMBER_MAX] = {17, 16};
//static const int eeprom_psu_addr[PSU_NUMBER_MAX] = {0x51, 0x50};
//
//int get_cpld_hwmon_idx(int cpld_index)
//{
//    int cpld_i2c_bus, cpld_i2c_addr;
//
//    if( (cpld_index < 0) || (cpld_index >= CPLD_DEVS_NUM_MAX) ){
//        return -1;
//    }
//
//    cpld_i2c_bus = cpld_i2c_bus_array[cpld_index];
//    cpld_i2c_addr = cpld_i2c_addr_array[cpld_index];
//    char  path[80];
//    sprintf(path, SYS_I2C_DEV_PATH_FMT, cpld_i2c_bus, cpld_i2c_addr);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    DIR  *dirPtr;
//    struct dirent *dir;
//    dirPtr = opendir(path);
//    int hwmIdx;
//    if( dirPtr ){
//        while ((dir = readdir(dirPtr)) != NULL){
//            if( strstr(dir->d_name, "hwmon") ){
//                sscanf(dir->d_name, "hwmon%d", &hwmIdx);
//                closedir(dirPtr);
//                fclose(io);
//                return hwmIdx;
//            }
//        }
//        closedir(dirPtr);
//        fclose(io);
//        return -1;
//    }
//    fclose(io);
//    return -1;
//}
//
//int set_chassis_onoff(int value)
//{
//    char fpgapath[80];
//    char cpldpath[80];
//    if( (value < 0) || (value > 2) ){
//        return -1;
//    }
//    int fpgaHwmid = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( fpgaHwmid == -1 ){
//        return fpgaHwmid;
//    }
//    int cpldHwmid = get_cpld_hwmon_idx(CPLD_CPU_CPLD_IDX);
//    if( cpldHwmid == -1 ){
//        return cpldHwmid;
//    }
//    sprintf(fpgapath, SYS_HWMON_PATH_FMT, fpgaHwmid);
//    sprintf(cpldpath, SYS_HWMON_PATH_FMT, cpldHwmid);
//    if( value == 0 ){ /* chassis power off */
//        strcat(fpgapath, "lock_fpga");
//        strcat(cpldpath, "power_cpu");
//        FILE *fpgaio = fopen(fpgapath, "w");
//        if( !fpgaio ){
//            return -1;
//        }
//        int ret = std::fprintf(fpgaio, "%d\n", 1);
//        fclose(fpgaio);
//        if( ret <= 0 ){
//            return -1;
//        }
//        FILE *cpldio = fopen(cpldpath, "w");
//        if( !cpldio ){
//            return -1;
//        }
//        ret = std::fprintf(cpldio, "%d\n", 0);
//        fclose(cpldio);
//        if( ret <= 0 ){
//            return -1;
//        }
//    }
//    else if( value == 1 ){ /* chassis power on */
//        strcat(cpldpath, "power_cpu");
//        strcat(fpgapath, "lock_fpga");
//        FILE *cpldio = fopen(cpldpath, "w");
//        if( !cpldio ){
//            return -1;
//        }
//        int ret = std::fprintf(cpldio, "%d\n", 1);
//        fclose(cpldio);
//        if( ret <= 0 ){
//            return -1;
//        }
//        FILE *fpgaio = fopen(fpgapath, "w");
//        if( !fpgaio ){
//            return -1;
//        }
//        ret = std::fprintf(fpgaio, "%d\n", 0);
//        fclose(fpgaio);
//        if( ret <= 0 ){
//            return -1;
//        }
//    }
//    else{ /* value = 2, chassis power cycle/reset, run system cold start */
//        strcat(fpgapath, "mb_cold_start");
//        strcat(cpldpath, "reset_cpu_cold");
//        FILE *fpgaio = fopen(fpgapath, "w");
//        if( !fpgaio ){
//            return -1;
//        }
//        int ret = std::fprintf(fpgaio, "%d\n", 0);
//        fclose(fpgaio);
//        if( ret <= 0 ){
//            return -1;
//        }
//        FILE *cpldio = fopen(cpldpath, "w");
//        if( !cpldio ){
//            return -1;
//        }
//        ret = std::fprintf(cpldio, "%d\n", 0);
//        fclose(cpldio);
//        if( ret <= 0 ){
//            return -1;
//        }
//    }
//    return 0;
//}
//
//int get_qsfp_sfp_info(int hwmIdx, int portIdx, char *sysfs_name)
//{
//    int value = 1;
//    char path[80];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    strcat(path, sysfs_name);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &value);
//    fclose(io);
//    if( ret > 0 ){
//        return value;
//    }
//    else{
//        return -1;
//    }
//}
//
//int set_qsfp_reset(int hwmIdx, int port, int reset_val)
//{
//    char path[64];
//    char field[20];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "qsfp%d_Reset", port);
//    strcat(path, field);
//    FILE *io = fopen(path, "w");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fprintf(io, "%d\n", reset_val);
//    fclose(io);
//    if( ret > 0 ){
//        return 0;
//    }
//    else{
//        return -1;
//    }
//}
//
//int set_sfp_txdisable(int hwmIdx, int port, int set_val)
//{
//    char path[64];
//    char field[20];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "sfp%d_TxDisable", port);
//    strcat(path, field);
//    FILE *io = fopen(path, "w");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fprintf(io, "%d\n", set_val);
//    fclose(io);
//    if( ret > 0 ){
//        return 0;
//    }
//    else{
//        return -1;
//    }
//}
//
//namespace ipmi
//{
//namespace sensor
//{
//extern const IdInfoMap sensors;
//} // namespace sensor
//} // namespace ipmi
//static std::map<std::string, ipmi::sensor::Id> name2IDs;
//
//static int find_sdr_by_idString(const std::string ids,
//		ipmi::sensor::Id &sid, ipmi::sensor::Info &info)
//{
//	/* Check local mapper first.*/
//	auto it = name2IDs.find(ids);
//	if (it != name2IDs.end()) {
//            auto iter = ipmi::sensor::sensors.find(it->second);
//            if (iter == ipmi::sensor::sensors.end())
//            {
//                return IPMI_CC_UNSPECIFIED_ERROR;
//            }
//            sid = iter->first;
//            info = iter->second;
//
//        } else { /* Scan SDRs for idSting*/
//            auto iter = ipmi::sensor::sensors.begin();
//            for (iter = ipmi::sensor::sensors.begin(); iter != ipmi::sensor::sensors.end(); iter++){
//                auto tinfo = &iter->second;
//                auto id_string = tinfo->sensorNameFunc(*tinfo);
//                if (ids.compare(id_string) == 0) {
//                    sid = iter->first;
//                    info = iter->second;
//                    name2IDs[id_string] = iter->first;
//                    name2IDs.insert(std::pair<std::string, ipmi::sensor::Id>
//                                   (id_string, iter->first));
//                    break;
//                }
//            }
//
//            if (iter == ipmi::sensor::sensors.end()) {
//                std::fprintf(stderr,"%s: find no SDR:%s\n",__func__, ids.c_str());
//                return IPMI_CC_UNSPECIFIED_ERROR;
//            }
//        }
//	return IPMI_CC_OK;
//}
//
///*Follow section 36.3 of IPMI spec 2.0.*/
//static int rawData2Real(ipmi::sensor::Info sinfo, int raw)
//{
//	double y, x;
//	ipmi::sensor::Multiplier m = sinfo.coefficientM;
//	ipmi::sensor::OffsetB b = sinfo.coefficientB;
//	ipmi::sensor::Exponent k1 = sinfo.exponentB;
//	ipmi::sensor::Exponent k2 = sinfo.exponentR;
//
//	x = raw;
//	y = x * m + b * std::pow(10, k1);
//	y = y * std::pow(10, k2);
//	return y;
//}
//
//static int get_sdr_reading(ipmi::sensor::Id sid, int& value)
//{
//        ipmi::sensor::GetSensorResponse getResponse;
//        const auto iter = ipmi::sensor::sensors.find(sid);
//        if (iter == ipmi::sensor::sensors.end()) {
//                return IPMI_CC_SENSOR_INVALID;
//        }
//
//        try{
//                getResponse = iter->second.getFunc(iter->second);
//                value = getResponse.reading;
//                return IPMI_CC_OK;
//        }
//#ifdef UPDATE_FUNCTIONAL_ON_FAIL
//        catch (const SensorFunctionalError& e)
//        {
//            return IPMI_CC_SENSOR_INVALID;
//        }
//#endif
//        catch (const std::exception& e){
//                std::cout << "[EC/OEM] Caught exception \"" << e.what() << "\"\n";
//        }
//        return IPMI_CC_OK;
//}
//static int get_dbus_reading(const std::string ids, int& value)
//{
//	int ret;
//	ipmi::sensor::Info sinfo = ipmi::sensor::sensors.begin()->second;
//	ipmi::sensor::Id sid;
//
//	ret = find_sdr_by_idString(ids, sid, sinfo);
//	if (ret != IPMI_CC_OK) {
//		std::fprintf(stderr,"Failed to find SDR for %s(%d)\n",ids.c_str(), ret);
//		return ret;
//	}
//
//	ret = get_sdr_reading(sid, value);
//	if (ret != IPMI_CC_OK) {
//		std::fprintf(stderr,"Failed to get_sensor_reading(%d)\n", ret);
//		return ret;
//	}
//
//	value = rawData2Real(sinfo, value);
//	return ret;
//}
//
//ipmi_ret_t ipmi_app_get_qsfp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int cpld2_hwmIdx = -1, cpld3_hwmIdx = -1;
//    int i = 0, ret = 0;
//    char sysfs_name[20] = {0};
//    size_t respLen = 0;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    oem_ec_system_qsfp_t resp = {0};
//
//    if (*dataLen != 1){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    cpld2_hwmIdx = get_cpld_hwmon_idx(CPLD_SYS2_CPLD_IDX);
//    cpld3_hwmIdx = get_cpld_hwmon_idx(CPLD_SYS3_CPLD_IDX);
//    if( (cpld2_hwmIdx == -1) || (cpld3_hwmIdx == -1) ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    uint8_t  get_type = *(reqData);
//    switch( get_type )
//    {
//        case IPMI_QSFP_PRESENT_STATUS:
//            for(i=0; i<QSFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "qsfp%d_Presence", (i+1));
//                if(i < 16) /*port1~16 at cpld2*/
//                    ret = get_qsfp_sfp_info(cpld2_hwmIdx, (i+1), sysfs_name);
//                else /*port17~24 at cpld3*/
//                    ret = get_qsfp_sfp_info(cpld3_hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.qsfp_info[i] = ret;
//            }
//            break;
//        case IPMI_QSFP_RESET_STATUS:
//            for(i=0; i<QSFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "qsfp%d_Reset", (i+1));
//                if(i < 16) /*port1~16 at cpld2*/
//                    ret = get_qsfp_sfp_info(cpld2_hwmIdx, (i+1), sysfs_name);
//                else /*port17~24 at cpld3*/
//                    ret = get_qsfp_sfp_info(cpld3_hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.qsfp_info[i] = ret;
//            }
//            break;
//        default:
//            *dataLen = 0;
//            return IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//
//    respLen = sizeof(resp);
//    std::memcpy(response, &resp, sizeof(resp));
//    *dataLen = respLen;
//
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_qsfp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret, hwmIdx;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//
//    if (*dataLen != 3){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    uint8_t  port = *reqData;
//    uint8_t  get_type = *(reqData+1);
//    uint8_t  reset_val = *(reqData+2);
//
//    if( (port < 1) || (port > QSFP_PORT_NUMBER) ) {
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID ;
//    }
//    if( (reset_val < 0) || (reset_val > 1) ) {
//        *dataLen = 0;
//        return IPMI_CC_PARM_OUT_OF_RANGE ;
//    }
//
//    if(port>16)
//        hwmIdx = get_cpld_hwmon_idx(CPLD_SYS3_CPLD_IDX);
//    else
//        hwmIdx = get_cpld_hwmon_idx(CPLD_SYS2_CPLD_IDX);
//
//    switch(get_type)
//    {
//        case IPMI_QSFP_RESET_STATUS:
//            ret = set_qsfp_reset(hwmIdx, port, reset_val);
//            if( ret == -1 ) {
//                *dataLen = 0;
//                return IPMI_CC_SENSOR_INVALID;
//            }
//            break;
//        default:
//            *dataLen = 0;
//            return IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//
//    *dataLen = 0;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_get_sfp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int hwmIdx = -1;
//    int i = 0, ret = 0;
//    char sysfs_name[20] = {0};
//    size_t respLen = 0;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    oem_ec_system_sfp_t resp = {0};
//
//    if (*dataLen != 1){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    hwmIdx = get_cpld_hwmon_idx(CPLD_SYS3_CPLD_IDX);
//    if(hwmIdx == -1){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    uint8_t  get_type = *(reqData);
//    switch( get_type )
//    {
//        case IPMI_SFP_PRESENT_STATUS:
//            for(i=0; i<SFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "sfp%d_Presence", (i+1));
//                ret = get_qsfp_sfp_info(hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.sfp_info[i] = ret;
//            }
//            break;
//        case IPMI_SFP_TXDISABLE_STATUS:
//            for(i=0; i<SFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "sfp%d_TxDisable", (i+1));
//                ret = get_qsfp_sfp_info(hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.sfp_info[i] = ret;
//            }
//            break;
//        case IPMI_SFP_TXFAULT_STATUS:
//            for(i=0; i<SFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "sfp%d_TxFault", (i+1));
//                ret = get_qsfp_sfp_info(hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.sfp_info[i] = ret;
//            }
//            break;
//        case IPMI_SFP_RXLOSS_STATUS:
//            for(i=0; i<SFP_PORT_NUMBER; i++) {
//                sprintf(sysfs_name, "sfp%d_RxLoss", (i+1));
//                ret = get_qsfp_sfp_info(hwmIdx, (i+1), sysfs_name);
//                if(ret == -1) {
//                    *dataLen = 0;
//                    return IPMI_CC_SENSOR_INVALID;
//                }
//                resp.sfp_info[i] = ret;
//            }
//            break;
//        default:
//            *dataLen = 0;
//            return  IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//
//    respLen = sizeof(resp);
//    std::memcpy(response, &resp, sizeof(resp));
//    *dataLen = respLen;
//
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_sfp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret, hwmIdx;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//
//    if (*dataLen != 3){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    uint8_t  port = *reqData;
//    uint8_t  get_type = *(reqData+1);
//    uint8_t  set_val = *(reqData+2);
//
//    if( (port < 1) || (port > SFP_PORT_NUMBER) ) {
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID ;
//    }
//    if( (set_val < 0) || (set_val > 1) ) {
//        *dataLen = 0;
//        return IPMI_CC_PARM_OUT_OF_RANGE ;
//    }
//
//    hwmIdx = get_cpld_hwmon_idx(CPLD_SYS3_CPLD_IDX);
//    if(hwmIdx == -1){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//
//    switch(get_type)
//    {
//        case IPMI_SFP_TXDISABLE_STATUS:
//            ret = set_sfp_txdisable(hwmIdx, port, set_val);
//            if( ret == -1 ) {
//                *dataLen = 0;
//                return IPMI_CC_SENSOR_INVALID;
//            }
//            break;
//        default:
//            *dataLen = 0;
//            return IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//
//    *dataLen = 0;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_get_temp_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int i, ret, degree, status;
//    oem_ec_temp_get_t resp = {0};
//
//    if (*dataLen != 0){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    for (i = 0; i < TEMP_NUMBER_MAX; i++) {
//        char propS[HWMON_ATTR_MAXLEN];
//
//        resp.temp_data[i].i2c_addr = thermal_i2c_reg[i];
//        status = 1;
//        sprintf(propS, "LM75_%02x", resp.temp_data[i].i2c_addr);
//        ret = get_dbus_reading(propS, degree);
//        if( ret != IPMI_CC_OK ){
//            *dataLen = 0;
//            return IPMI_CC_SENSOR_INVALID;
//        }
//        resp.temp_data[i].status = status;
//        resp.temp_data[i].degree = degree;
//    }
//    std::memcpy(response, &resp, sizeof(resp));
//    *dataLen = sizeof(resp);
//    return IPMI_CC_OK;
//}
//
//int fan_module_present(int hwmIdx, int fanIdx)
//{
//    int present = 1;
//    char path[64];
//    char field[24];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "fan%d_Presence", fanIdx+1);
//    strcat(path, field);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &present);
//    fclose(io);
//    if( ret > 0 ){
//        return present;
//    }
//    else{
//        return 0xff;
//    }
//}
//
//int fan_module_dir(int hwmIdx, int fanIdx)
//{
//    int present = 1;
//    char path[64];
//    char field[24];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "fan%d_dir", fanIdx+1);
//    strcat(path, field);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &present);
//    fclose(io);
//    if( ret > 0 ){
//        return present;
//    }
//    else{
//        return -1;
//    }
//}
//
//int get_fan_pwm(int hwmIdx)
//{
//    int pwm = 0;
//    char path[64];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    strcat(path, "pwm_reg");
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &pwm);
//    fclose(io);
//    if( ret > 0 ){
//        return pwm;
//    }
//    else{
//        return 0xff;
//    }
//}
//
//int set_fan_pwm(int hwmIdx, unsigned char pwm_reg)
//{
//    char path[64];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    strcat(path, "pwm_reg");
//    FILE *io = fopen(path, "w");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fprintf(io, "%d\n", pwm_reg);
//    fclose(io);
//    if( ret > 0 ){
//        return 0;
//    }
//    else{
//        return -2;
//    }
//}
//
//static int get_fan_module_speed(int fanid)
//{
//    int speed;
//    char idString[HWMON_ATTR_MAXLEN];
//
//    sprintf(idString, "FAN%d_%s", (fanid%FAN_NUMBER_MAX)+1,
//			(fanid < FAN_NUMBER_MAX)? "FRONT":"REAR");
//    if (get_dbus_reading(idString, speed) == IPMI_CC_OK ){
//        return speed;
//    } else {
//        return 0xffff;
//    }
//}
//
//ipmi_ret_t ipmi_app_get_fan_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    size_t respLen = 0;
//    int i, hwmIdx, dir_flag=0;
//    int speed=0, present=0;
//    oem_ec_fan_get_t  resp = {0};
//
//    if (*dataLen != 0){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    std::memset(&resp, 0x56, sizeof(resp));
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
//    if( hwmIdx == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    int pwm = get_fan_pwm(hwmIdx);
//    if( pwm == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    for( i=0; i < FAN_NUMBER_MAX; i++ ){
//        present = fan_module_present(hwmIdx, i % FAN_NUMBER_MAX);
//        if( present == -1 ){
//            *dataLen = 0;
//            return IPMI_CC_SENSOR_INVALID;
//        }
//        resp.fan_data[i].present = present;
//        resp.fan_data[i].pwm = pwm;
//        if(present){
//            speed = get_fan_module_speed(i);
//            if( speed == -1 ){
//                *dataLen = 0;
//                return IPMI_CC_SENSOR_INVALID;
//            }
//            resp.fan_data[i].speed[0] = speed & 0xff;
//            resp.fan_data[i].speed[1] = (speed >> 8) & 0xff;
//        }else{
//            resp.fan_data[i].speed[0] = 0;
//            resp.fan_data[i].speed[1] = 0;
//        }
//    }
//    for( i=FAN_NUMBER_MAX; i < (2*FAN_NUMBER_MAX); i++)
//    {
//        resp.fan_data[i].present = 0xff;
//        resp.fan_data[i].pwm = 0xff;
//        if(resp.fan_data[i-FAN_NUMBER_MAX].present){
//            speed = get_fan_module_speed(i);
//            if( speed == -1 ){
//                *dataLen = 0;
//                return IPMI_CC_SENSOR_INVALID;
//            }
//            resp.fan_data[i].speed[0] = speed & 0xff;
//            resp.fan_data[i].speed[1] = (speed >> 8) & 0xff;
//        } else{
//            resp.fan_data[i].speed[0] = 0;
//            resp.fan_data[i].speed[1] = 0;
//        }
//    }
//    resp.fan_dir[0]=0;
//    resp.fan_dir[1]=0;
//    for(i=0; i<FAN_NUMBER_MAX;i++)
//    {
//        dir_flag = fan_module_dir(hwmIdx, i);
//        if(FAN_NUMBER_MAX <= 8) {
//            if( i < 8 )
//                resp.fan_dir[0] |= dir_flag << i;
//        }else{
//            if( i < 8 )
//                resp.fan_dir[0] |= dir_flag << i;
//            if( i >= 8 )
//                resp.fan_dir[1] |= dir_flag << (i-8);
//        }
//    }
//
//    respLen = sizeof(resp);
//    std::memcpy(response, &resp, sizeof(resp));
//    *dataLen = respLen;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_fan_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret, hwmIdx;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//
//    if (*dataLen != 3){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    int fan_id = *reqData;
//    if( (fan_id < 1) || (fan_id > FAN_NUMBER_MAX) ) {
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    if( *(reqData+1) != 2 ){
//        *dataLen = 0;
//        return IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//    unsigned char  pwm = *(reqData+2);
//
//    if( pwm >= 16 ){
//        *dataLen = 0;
//        return IPMI_CC_PARM_OUT_OF_RANGE;
//    }
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
//    if( hwmIdx == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    ret = set_fan_pwm(hwmIdx, pwm);
//    if( ret == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    else if( ret == -2 ){
//        *dataLen = 0;
//        return IPMI_CC_INVALID;
//    }
//    *dataLen = 0;
//    return IPMI_CC_OK;
//}
//
//int psu_pmbus_status(int psuHwmid)
//{
//    int status = 0;
//    char path[80];
//    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
//    strcat(path, "/psu_status_word");
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "0x%04x", &status);
//    fclose(io);
//    if( ret > 0 ){
//        return status;
//    }
//    else{
//        return 0xffff;
//    }
//}
//
//int psu_volt_out_mode(int psuHwmid)
//{
//    int mode = 0;
//    char path[80];
//    sprintf(path, SYS_HWMON_PATH_FMT, psuHwmid);
//    strcat(path, "/psu_out_mode");
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "0x%02x", &mode);
//    fclose(io);
//    if( ret > 0 ){
//        return mode;
//    }
//    else{
//        return 0xff;
//    }
//}
//
//int get_psu_hwmon_idx(int psuidx)
//{
//    char  path[80];
//    sprintf(path, SYS_I2C_DEV_PATH_FMT, psu_i2c_bus[psuidx-1], psu_i2c_addr[psuidx-1]);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    DIR  *d;
//    struct dirent *dir;
//    d = opendir(path);
//    int hwmIdx;
//    if( d ){
//        while ((dir = readdir(d)) != NULL){
//            if( strstr(dir->d_name, "hwmon") ){
//                sscanf(dir->d_name, "hwmon%d", &hwmIdx);
//                closedir(d);
//                fclose(io);
//                return hwmIdx;
//            }
//        }
//        closedir(d);
//        fclose(io);
//        return -1;
//    }
//    fclose(io);
//    return -1;
//}
//
//int psu_present_from_fpga(int psuid)    //psuid = 1 or 2
//{
//    int hwmIdx = 0;
//    int psu_present = 0;
//    char path[80] = {0};
//    char field[16]= {0};
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( hwmIdx == -1 )
//        return -1;
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "psu%d_present", psuid);
//    strcat(path, field);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &psu_present);
//    fclose(io);
//    if( ret > 0 ){
//        return psu_present;
//    }
//    else{
//        return 0xff;
//    }
//}
//
//int psu_pg_from_fpga(int psuid)
//{
//    int hwmIdx = 0;
//    int psu_pg = 0;
//    char path[80] = {0};
//    char field[16]= {0};
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( hwmIdx == -1 )
//        return -1;
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    sprintf(field, "psu%d_power_good", psuid);
//    strcat(path, field);
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "%d", &psu_pg);
//    fclose(io);
//    if( ret > 0 ){
//        return psu_pg;  //0: fail, 1: find
//    }
//    else{
//        return -1;
//    }
//}
//
//static constexpr auto oem2_psu_dbus_srv = "xyz.openbmc_project.State.PWM";
//static constexpr auto oem2_psu_dbus_obj = "/xyz/openbmc_project/state/pwm0";
//static constexpr auto oem2_psu_dbus_intf = "xyz.openbmc_project.State.PWM";
//
//int get_psu_info(int psuidx, oem_ec_psu_get_t *psu_info)
//{
//    int hwmonIdx, present, pg_fpga, status, mode;
//    int volt_in, volt_out, ivolt_out, power_out, fan_speed, temp;
//    //int ivolt_in, power_in;
//
//    memset(psu_info, 0xff, sizeof(oem_ec_psu_get_t));
//
//    hwmonIdx = get_psu_hwmon_idx(psuidx);
//    if( hwmonIdx == -1 ){
//        return 0;
//    }
//
//    ipmi::PropertyMap properties;
//    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
//    uint64_t  psu_prop = 0;
//    char propS[32];
//
//    sprintf(propS, "PSU%dVIN", psuidx);
//    auto propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    volt_in = (int)psu_prop;
//
//    sprintf(propS, "PSU%dVOUT", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    volt_out = (int)psu_prop;
///* Not support now, until power management add item in dbus
//    sprintf(propS, "PSU%dIIN", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    ivolt_in = (int)psu_prop;
//*/
//    sprintf(propS, "PSU%dIOUT", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    ivolt_out = (int)psu_prop;
///* Not support now, until power management add item in dbus
//    sprintf(propS, "PSU%dPIN", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    power_in = (int)psu_prop;
//*/
//    sprintf(propS, "PSU%dPOUT", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    power_out = (int)psu_prop;
//
//    sprintf(propS, "PSU%dFANSPEED", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    fan_speed = (int)psu_prop;
//
//    sprintf(propS, "PSU%dTHERMAL", psuidx);
//    propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//    psu_prop = static_cast<uint64_t>(std::get<uint64_t>(propValue));
//    temp = (int)psu_prop;
//
//    present = psu_present_from_fpga(psuidx);
//    if( present == -1 )
//        return 0;
//    pg_fpga = psu_pg_from_fpga(psuidx);
//    if( pg_fpga == -1 )
//        return 0;
//    status = psu_pmbus_status(hwmonIdx);
//    if( status == -1 )
//        return 0;
//    mode = psu_volt_out_mode(hwmonIdx);
//    if( mode == -1 )
//        return 0;
//
//    psu_info->present = present;
//    if( present == 1 ) {
//        psu_info->temp_fault = (status & (1 << PMBUS_STATUS_BIT_TEMP)) ? 1 : 0; /*0:normal, 1:temp fault*/
//        psu_info->pg_from_fpga = pg_fpga; /*0: fault, 1: OK*/
//        psu_info->pg_from_pmbus = (status & (1 << PMBUS_STATUS_BIT_POWER_GOOD)) ? 0 : 1; /*0:fail, 1:ok*/
//        psu_info->volt_over = (status & (1 << PMBUS_STATUS_BIT_VOUT_OV)) ? 1 : 0; /*0:normal, 1:OK*/
//        psu_info->current_over = (status & (1 << PMBUS_STATUS_BIT_IOUT_OC)) ? 1 : 0; /*0:normal, 1:OK*/
//        psu_info->poweron = (status & (1 << PMBUS_STATUS_BIT_OFF)) ? 0 : 1; /*0:fail, 1:ok*/
//        psu_info->vin[0] = volt_in & 0xff;
//        psu_info->vin[1] = (volt_in >> 8) & 0xff;
//        psu_info->vin[2] = (volt_in >> 16) & 0xff;
//        psu_info->vout[0] = volt_out & 0xff;
//        psu_info->vout[1] = (volt_out >> 8) & 0xff;
//        psu_info->vout[2] = (volt_out >> 16) & 0xff;
//        psu_info->iin[0] = 0xff; //not support now, ivolt_in & 0xff;
//        psu_info->iin[1] = 0xff; //not support now, (ivolt_in >> 8) & 0xff;
//        psu_info->iin[2] = 0xff; //not support now, (ivolt_in >> 16) & 0xff;
//        psu_info->iout[0] = ivolt_out & 0xff;
//        psu_info->iout[1] = (ivolt_out >> 8) & 0xff;
//        psu_info->iout[2] = (ivolt_out >> 16) & 0xff;
//        psu_info->pin[0] = 0xff; //not support now, power_in & 0xff;
//        psu_info->pin[1] = 0xff; //not support now, (power_in >> 8) & 0xff;
//        psu_info->pin[2] = 0xff; //not support now, (power_in >> 16) & 0xff;
//        psu_info->pin[3] = 0xff; //not support now, (power_in >> 16) & 0xff;
//        psu_info->pout[0] = power_out & 0xff;
//        psu_info->pout[1] = (power_out >> 8) & 0xff;
//        psu_info->pout[2] = (power_out >> 16) & 0xff;
//        psu_info->pout[3] = (power_out >> 24) & 0xff;
//        psu_info->temperature[0] = temp & 0xff;
//        psu_info->temperature[1] = (temp >> 8) & 0xff;
//        psu_info->fan_speed[0] = fan_speed & 0xff;
//        psu_info->fan_speed[1] = (fan_speed >> 8) & 0xff;
//        psu_info->vout_mode = mode;
//    }
//    else {  //psu module no insert
//        psu_info->temp_fault = 0xff;
//        psu_info->pg_from_fpga = 0xff;
//        psu_info->pg_from_pmbus = 0xff;
//        psu_info->volt_over = 0xff;
//        psu_info->current_over = 0xff;
//        psu_info->poweron = 0xff;
//        psu_info->vin[0] = 0xff;
//        psu_info->vin[1] = 0xff;
//        psu_info->vin[2] = 0xff;
//        psu_info->vout[0] = 0xff;
//        psu_info->vout[1] = 0xff;
//        psu_info->vout[2] = 0xff;
//        psu_info->iin[0] = 0xff;
//        psu_info->iin[1] = 0xff;
//        psu_info->iin[2] = 0xff;
//        psu_info->iout[0] = 0xff;
//        psu_info->iout[1] = 0xff;
//        psu_info->iout[2] = 0xff;
//        psu_info->pin[0] = 0xff;
//        psu_info->pin[1] = 0xff;
//        psu_info->pin[2] = 0xff;
//        psu_info->pin[3] = 0xff;
//        psu_info->pout[0] = 0xff;
//        psu_info->pout[1] = 0xff;
//        psu_info->pout[2] = 0xff;
//        psu_info->pout[3] = 0xff;
//        psu_info->temperature[0] = 0xff;
//        psu_info->temperature[1] = 0xff;
//        psu_info->fan_speed[0] = 0xff;
//        psu_info->fan_speed[1] = 0xff;
//        psu_info->vout_mode = 0xff;
//    }
//
//    return 0;
//}
//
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

//int filter_garbage_byte(char *rd_sysfs)
//{
//    int  i = 0;
//    int  len_rd = 0;
//
//    len_rd = strlen(rd_sysfs);
//
//    for( i=0 ; i < len_rd ; i++ )
//    {
//        if( (rd_sysfs[i] < 48) || (rd_sysfs[i] > 122) ) { //valid char: 48(='0'), 65(='A'), 97(='a')
//            rd_sysfs[i] = '\0';
//            return i;
//        }
//    }
//
//    return len_rd;
//}
//
//int get_psu_model(int psuidx, uint8_t *model, int max_size)
//{
//    ipmi::PropertyMap properties;
//    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
//    std::string  psu_prop;
//    char propS[32];
//    int len = 0, ret = 0;
//    int filter_strlen = 0;
//    uint8_t  model_dbus[FRU_DATA_LEN] = {0};
//    uint8_t  eeprom_series_data[PSU_EEPROM_MODEL_SERIES_LEN+1] = {0}; //ex: 610G
//    ipmi_ret_t ret_eeprom = IPMI_CC_SENSOR_INVALID;
//
//    sprintf(propS, "PSU%dFRU", psuidx);
//
//    auto propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//
//    psu_prop = std::get<std::string>(propValue);
//
//    /*Note: "610G" eeprom offset is 0x29, and len is 4(bytes), these are hard-code*/
//    ret_eeprom = get_eeprom_hwmon_value(PSU_EEPROM_MODEL_SERIES_OFFSET, PSU_EEPROM_MODEL_SERIES_LEN,
//                                        eeprom_series_data, eeprom_psu_bus[psuidx-1], eeprom_psu_addr[psuidx-1]);
//    if(ret_eeprom != IPMI_CC_OK) {
//        return -1;
//    } else {
//        *(eeprom_series_data+PSU_EEPROM_MODEL_SERIES_LEN) = '\0';
//    }
//
//    len = psu_prop.length();
//    if( len >= 0 ){
//        ret = psu_prop.copy((char*)model_dbus, (len < max_size) ? len : (max_size-1), 0);
//
//        filter_strlen = filter_garbage_byte( (char *) model_dbus );
//        if( !filter_strlen ) {
//            return -1;
//        }
//        memset((char *)model, 0, max_size);
//        sprintf( (char *)model, "%s-%s", model_dbus, eeprom_series_data);
//        ret = max_size;
//    }
//    else{
//        ret = max_size;
//        memset(model, 0xff, ret);
//    }
//    return ret;
//}
//
//int get_psu_serial(int psuidx, uint8_t *serial, int max_size)
//{
//    int hwmonIdx;
//    char hwmon_path[96];
//    char sysfs[4][20] = { "psu_mfr_model", "psu_mfr_date",
//                          "psu_mfr_serial", "psu_mfr_revision" };
//    int i = 0, path_len;
//    char rd_sysfs[FRU_DATA_LEN] = {0};
//    int err_flg = 0;
//    int ret = 0, len = 0, left_len = 0;
//    int filter_str_len = 0;
//    FILE *io = NULL;
//
//    hwmonIdx = get_psu_hwmon_idx(psuidx);
//    if( hwmonIdx == -1 ){
//        return -1;
//    }
//    path_len = sprintf(hwmon_path, SYS_HWMON_PATH_FMT, hwmonIdx);
//
//    for( i=0 ; i < (int) sizeof(sysfs) / (int) sizeof(sysfs[0]) ; i++ )
//    {
//        memset(&hwmon_path[path_len], 0, sizeof(hwmon_path) - path_len);
//        strcat(hwmon_path, sysfs[i]);
//
//        io = fopen(hwmon_path, "r");
//        if(!io) {
//            err_flg = 1;
//            break;
//        }
//
//        ret = std::fread(rd_sysfs, 1, sizeof(rd_sysfs), io);
//        if(!ret) {
//            err_flg = 1;
//            fclose(io);
//            break;
//        }
//        fclose(io);
//
//        left_len = FRU_DATA_LEN - len;
//        filter_str_len = filter_garbage_byte(rd_sysfs);
//
//        if( (left_len - filter_str_len) >= 0) {
//            len += sprintf((char *)(serial+len), "%s", rd_sysfs);
//        } else {
//            *(rd_sysfs + left_len)='\0';
//            len += sprintf((char *)(serial+len), "%s", rd_sysfs);
//            break;
//        }
//
//    }
//
//    if(err_flg) {
//        ret = max_size;
//        memset(serial, 0xff, max_size);
//    }
//    else {
//        ret = max_size;
//    }
//
//    return ret;
//}
//
//int get_psu_mfrid(int psuidx, uint8_t *mfrid, int max_size)
//{
//    ipmi::PropertyMap properties;
//    sdbusplus::bus::bus buus{ipmid_get_sd_bus_connection()};
//    std::string  psu_prop;
//    char propS[32];
//    int len = 0, ret = 0;
//    int filter_strlen = 0;
//    uint8_t  mfrid_dbus[FRU_DATA_LEN] = {0};
//
//    sprintf(propS, "PSU%dID", psuidx);
//    auto propValue =
//        ipmi::getDbusProperty(buus, oem2_psu_dbus_srv, oem2_psu_dbus_obj,
//                              oem2_psu_dbus_intf, propS);
//
//    psu_prop = std::get<std::string>(propValue);
//    len = psu_prop.length();
//    if( len >= 0 ){
//        ret = psu_prop.copy((char*)mfrid_dbus, (len < max_size) ? len : (max_size-1), 0);
//
//        filter_strlen = filter_garbage_byte((char *)mfrid_dbus);
//        if( !filter_strlen ) {
//            return -1;
//        }
//        memset((char *)mfrid, 0, max_size);
//        sprintf((char *)mfrid, "%s", mfrid_dbus);
//        ret = max_size;
//    }
//    else{
//        ret = max_size;
//        memset(mfrid, 0xff, ret);
//    }
//    return ret;
//}
//
//int get_psu_fandir(int psuidx, uint8_t *fandir, int max_size)
//{
//    char psu_path[80];
//    int ret, hwmonIdx;
//    uint8_t get_info[32] = {0};
//    hwmonIdx = get_psu_hwmon_idx(psuidx);
//    if( hwmonIdx == -1 ){
//        return -1;
//    }
//    sprintf(psu_path, SYS_HWMON_PATH_FMT, hwmonIdx);
//    strcat(psu_path, "psu_fan_dir");
//    FILE *io = fopen(psu_path, "r");
//    if( !io ){
//        return -1;
//    }
//    ret = std::fread(get_info, 1, max_size, io); //ex: F2B\n => ret(length)=4
//    fclose(io);
//    if( !ret ){
//        memset(fandir, 0xff, max_size);
//        ret = max_size;
//    }
//    else{
//        memcpy(fandir, get_info, ret-1); //Don't need last char: "\n"(= 0xa)
//        ret = max_size;
//    }
//
//    return ret;
//}
//
//int psu_fru_get(int psu_idx, int fru_type, uint8_t *fru_data, int max_size)
//{
//    int present = 0;
//
//    present = psu_present_from_fpga(psu_idx);
//    if( present != 1 ) {
//        return -1;
//    }
//
//    switch( fru_type ){
//    case IPMI_PSU_GET_MODEL:
//        return get_psu_model(psu_idx, fru_data, max_size);
//    case IPMI_PSU_GET_SERIAL:
//        return get_psu_serial(psu_idx, fru_data, max_size);
//    case IPMI_PSU_GET_MFRID:
//        return get_psu_mfrid(psu_idx, fru_data, max_size);
//    case IPMI_PSU_GET_FANDIR:
//        return get_psu_fandir(psu_idx, fru_data, max_size);
//    default:
//        break;
//    }
//    return -1;
//}
//
//ipmi_ret_t ipmi_app_get_psu_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    size_t respLen = 0;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//
//    if (*dataLen == 1) {
//        oem_ec_psu_get_t  resp_psu_info = {0};
//        int ret = 0;
//        uint8_t  psu_idx = *reqData;
//        if( (psu_idx < 1) || (psu_idx > PSU_NUMBER_MAX) ){
//            *dataLen = 0;
//            return IPMI_CC_SENSOR_INVALID;
//        }
//        ret = get_psu_info(psu_idx, &resp_psu_info);
//        if( ret == -1 ){
//            *dataLen = 0;
//            return IPMI_CC_SENSOR_INVALID;
//        }
//        respLen = sizeof(resp_psu_info);
//        std::memcpy(response, &resp_psu_info, sizeof(resp_psu_info));
//    }
//    else if (*dataLen == 2) {
//        uint8_t  fru_data[FRU_DATA_LEN] = {0};
//        int  fru_len = 0;
//        uint8_t  psu_idx = *reqData;
//        if( (psu_idx < 1) || (psu_idx > PSU_NUMBER_MAX) ){
//            *dataLen = 0;
//            return IPMI_CC_SENSOR_INVALID;
//        }
//        uint8_t  fru_type = *(reqData+1);
//        switch( fru_type ){
//        case IPMI_PSU_GET_MODEL:
//        case IPMI_PSU_GET_SERIAL:
//        case IPMI_PSU_GET_MFRID:
//        case IPMI_PSU_GET_FANDIR:
//            break;
//        default:
//            *dataLen = 0;
//            return IPMI_CC_INVALID_FIELD_REQUEST;
//        }
//        fru_len = psu_fru_get(psu_idx, fru_type, fru_data, sizeof(fru_data));
//        if( fru_len == -1 ){ //Error case(i2c disable or unpresent), show 32 number of 0xff
//            fru_len = sizeof(fru_data);
//            memset(&fru_data, 0xff, fru_len);
//        }
//        respLen = fru_len;
//        std::memcpy(response, &fru_data, fru_len);
//    }
//    else{
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    *dataLen = respLen;
//    return IPMI_CC_OK;
//}
//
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

//int get_sensor_cpld_version(int hwmIdx)
//{
//    int version = 0;
//    char path[80];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    strcat(path, "cpld_version");
//    FILE *io = fopen(path, "r");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fscanf(io, "0x%02x", &version);
//    fclose(io);
//    if( ret > 0 ){
//        return version;
//    }
//    else{
//        return 0xff;
//    }
//}
//
//ipmi_ret_t ipmi_app_get_cpld_version(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    unsigned char* respData = static_cast<unsigned char*>(response);
//
//    if (*dataLen != 1) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    uint8_t  reg_index = *reqData;
//    int hwmIdx = 0, reg_val;
//
//    switch( reg_index ){
//    case CPLD_CPU_CPLD_ADDR:
//        hwmIdx = get_cpld_hwmon_idx(CPLD_CPU_CPLD_IDX);
//        break;
//    case CPLD_FPGA_ADDR:
//        hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//        break;
//    case CPLD_SYS2_CPLD_ADDR:
//        hwmIdx = get_cpld_hwmon_idx(CPLD_SYS2_CPLD_IDX);
//        break;
//    case CPLD_SYS3_CPLD_ADDR:
//        hwmIdx = get_cpld_hwmon_idx(CPLD_SYS3_CPLD_IDX);
//        break;
//    case CPLD_FAN_CPLD_ADDR:
//        hwmIdx = get_cpld_hwmon_idx(CPLD_FAN_CPLD_IDX);
//        break;
//    default:
//        return IPMI_CC_INVALID_FIELD_REQUEST;
//    }
//    if( hwmIdx == -1 ){
//        return IPMI_CC_SENSOR_INVALID;
//    }
//
//    reg_val = get_sensor_cpld_version(hwmIdx);
//    if( reg_val == -1 ){
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    if( reg_val == 0xff ){
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    *respData = reg_val & 0xff;
//    *dataLen = 1;
//    return IPMI_CC_OK;
//}
//
//int sysfs_stop_i2c_scan(void)
//{
//    int ret = 0;
//    char command[35];
//    sprintf(command, "/usr/bin/i2c_mux72_76.sh unbind &");
//    ret = system(command);
//    if( ret != 0 )
//        return IPMI_CC_RESPONSE_ERROR;
//    else
//        return IPMI_CC_OK;
//}
//
//int sysfs_start_i2c_scan(void)
//{
//    int ret = 0;
//    char command[35];
//    sprintf(command, "/usr/bin/i2c_mux72_76.sh bind &");
//    ret = system(command);
//    if( ret != 0 )
//        return IPMI_CC_RESPONSE_ERROR;
//    else
//        return IPMI_CC_OK;
//}
//
//using sdbusplus::exception::SdBusError;
//constexpr auto SYSTEMD_SERVICE = "org.freedesktop.systemd1";
//constexpr auto SYSTEMD_OBJ_PATH = "/org/freedesktop/systemd1";
//constexpr auto SYSTEMD_INTERFACE = "org.freedesktop.systemd1.Manager";
//constexpr auto SYSTEMD_PROPERTY_IFACE = "org.freedesktop.DBus.Properties";
//constexpr auto SYSTEMD_INTERFACE_UNIT = "org.freedesktop.systemd1.Unit";
//constexpr auto ACTIVE_STATE = "active";
//constexpr auto ACTIVATING_STATE = "activating";
//
constexpr auto FRU_EEPROM_SRV = "fru-eeprom.service";
constexpr auto PWM_STATE_MANAGE_SRV = "pwm-state-manage.service";
constexpr auto PWM_POWER_STATE_SRV = "pwm-power-state.service";
constexpr auto EC_FAN_CTRL_SRV = "ec-fan-ctrl.service";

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

int sysfs_status_i2c_scan(uint8_t *err_srv)
{

    int i = 0, ret = 0;
    const char *srv_name[4] = { FRU_EEPROM_SRV, PWM_STATE_MANAGE_SRV,
                                PWM_POWER_STATE_SRV, EC_FAN_CTRL_SRV };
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

//ipmi_ret_t ipmi_app_stop_i2c_scan(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret = 0;
//    *dataLen = 0;
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    ret = sysfs_stop_i2c_scan();
//
//    return ret;
//}
//
//ipmi_ret_t ipmi_app_start_i2c_scan(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret = 0;
//    *dataLen = 0;
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    ret = sysfs_start_i2c_scan();
//
//    return ret;
//}
//
//ipmi_ret_t ipmi_app_power_cmd(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//
//    if (*dataLen != 1) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    *dataLen = 0;
//
//    uint8_t  cmd_index = *reqData;
//    switch( cmd_index ){
//    case 1:
//        set_chassis_onoff(0);
//        sleep(1);
//        set_chassis_onoff(1);
//        break;
//    case 2:
//        set_chassis_onoff(0);
//        break;
//    default:
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    return IPMI_CC_OK;
//}
//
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

//ipmi_ret_t ipmi_app_bmc_halt(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//
//    int ret = 0;
//    char command[28];
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    sprintf(command, "/usr/bin/bmchalt.sh &");
//    ret = system(command);
//    if( ret != 0 )
//        return IPMI_CC_RESPONSE_ERROR;
//    else
//        return IPMI_CC_OK;
//}
//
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

//int soc_switch_flash_id(void)
//{
//    int flash_id = soc_get_flash_id();
//
//    if( !flash_id ){
//        /* Current boot source is master. Switch to slave */
//        system("boot_info.sh bmc reset slave");
//    }
//    else{
//        /* Current boot source is slave. Switch to master */
//        system("boot_info.sh bmc reset master");
//    }
//    return 0;
//}
//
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

//ipmi_ret_t ipmi_app_switch_flash(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    if (*dataLen != 0) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    int ret = soc_switch_flash_id();
//    if( ret == -1 ){
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//    return IPMI_CC_OK;
//}
//
//int get_sys_led_status(int hwmIdx, int select)
//{
//    int value = 0;
//    char path[48];
//    char field[16];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    if( select == 0 )
//        sprintf(field, "sysled_loc");
//    else if( select == 1 )
//        sprintf(field, "sysled_diag");
//
//    strcat(path, field);
//    FILE *io = fopen(path, "r");
//    if( !io ) {
//        return -1;
//    }
//    int ret = std::fscanf(io, "%x", &value);
//    fclose(io);
//
//    if( ret > 0 )
//    {
//        return value;
//    }
//    else
//    {
//        return -1;
//    }
//}
//
//int set_sys_led_status(int hwmIdx, int select, int led_value)
//{
//    char path[48];
//    char field[16];
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    if( select ==0 )
//        sprintf(field, "sysled_loc");
//    else if( select ==1 )
//        sprintf(field, "sysled_diag");
//
//    strcat(path, field);
//    FILE *io = fopen(path, "w");
//    if( !io ){
//        return -1;
//    }
//    int ret = std::fprintf(io, "%d\n", led_value);
//    fclose(io);
//    if( ret > 0 ){
//        return 0;
//    }
//    else{
//        return -1;
//    }
//}
//
//ipmi_ret_t ipmi_app_get_led_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    size_t respLen = 0;
//    int hwmIdx = 0;
//    int led_loc = 0, led_diag = 0;
//    oem_ec_system_led_t  resp = {0};
//
//    if (*dataLen != 0) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( hwmIdx == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    led_loc = get_sys_led_status(hwmIdx, 0);
//    led_diag = get_sys_led_status(hwmIdx, 1);
//    if( (led_loc == -1) || (led_diag == -1) ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    if( led_loc == 0 )
//        resp.led_loc = SYSTEM_LED_OFF;
//    else
//        resp.led_loc = SYSTEM_LED_AMBER_BLINK;
//
//    if( led_diag == 0 )
//        resp.led_diag = SYSTEM_LED_AMBER;
//    else if( led_diag == 1 )
//        resp.led_diag = SYSTEM_LED_GREEN_BLINK;
//    else if( led_diag == 2 )
//        resp.led_diag = SYSTEM_LED_GREEN;
//
//    respLen = sizeof(resp);
//    std::memcpy(response, &resp, sizeof(resp));
//    *dataLen = respLen;
//
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_led_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    int ret = 0;
//    int hwmIdx = 0;
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    if (*dataLen != 2) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( hwmIdx == -1 ){
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    unsigned char set_led_loc = *(reqData+0);
//    unsigned char set_led_diag = *(reqData+1);
//    if( ((set_led_loc != SYSTEM_LED_OFF) && (set_led_loc != SYSTEM_LED_AMBER_BLINK)) ||
//        ((set_led_diag != SYSTEM_LED_AMBER) &&
//         (set_led_diag != SYSTEM_LED_GREEN) &&
//         (set_led_diag != SYSTEM_LED_GREEN_BLINK)) ) {
//        *dataLen = 0;
//        return IPMI_CC_PARM_OUT_OF_RANGE;
//    }
//
//    /*LED LOC*/
//    ret = set_sys_led_status(hwmIdx, 0, (set_led_loc==SYSTEM_LED_AMBER_BLINK) ? 1 : 0 );
//    if( ret < 0 ) {
//        *dataLen = 0;
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    /*LED DIAG*/
//    if( set_led_diag == SYSTEM_LED_AMBER )
//        ret = set_sys_led_status(hwmIdx, 1, 0);
//    else if( set_led_diag == SYSTEM_LED_GREEN_BLINK ) {
//        ret = set_sys_led_status(hwmIdx, 1, 1);
//    }
//    else if(set_led_diag==SYSTEM_LED_GREEN) {
//        ret = set_sys_led_status(hwmIdx, 1, 2);
//    }
//    if( ret < 0 ){
//        *dataLen = 0;
//        return IPMI_CC_INVALID;
//    }
//    *dataLen = 0;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_get_eeprom_mac(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *eeprom_data = (uint8_t *)response;
//
//    if (*dataLen != 0){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    int ret = get_eeprom_hwmon_value(EEPROM_MAC_OFFSET, 6, eeprom_data,
//                                     BMC_EEPROM_I2C_BUS, BMC_EEPROM_I2C_ADDR);
//    if( ret != IPMI_CC_OK ){
//        return ret;
//    }
//    *dataLen = 6;
//    //std::memcpy(response, &eeprom_data, eeprom_len);
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_eeprom_mac(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *eeprom_data = static_cast<uint8_t*>(request);
//    if (*dataLen != 6){
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    *dataLen = 0;
//
//    return set_eeprom_hwmon_value(EEPROM_MAC_OFFSET, 6, eeprom_data);
//}
//
//ipmi_ret_t ipmi_app_set_dbus_updater_status(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    DIR *dp;
//    struct dirent *dirp;
//    char dirname[30]={0};
//    int count=0;
//    char image_id[10]={0};
//    char dbus_cmd[300]={0};
//
//    sprintf(dirname, BMC_UPDATE_DIR);
//    if((dp = opendir(dirname)) == NULL)
//        return IPMI_CC_SENSOR_INVALID;
//
//    while((dirp = readdir(dp)) != NULL) {
//        count++;
//        if(strlen(dirp->d_name) == 8) {
//            strncpy(image_id, dirp->d_name, strlen(dirp->d_name)+1);
//            break;
//        }
//    }
//    closedir(dp);
//
//    /*Default dir include: "." and ".."
//      image_id is a is a hash value of 8 hexadecimal numbers*/
//    if( (count == 2) || (strlen(image_id) == 0) )
//        return IPMI_CC_INVALID;
//
//    sprintf(dbus_cmd, "busctl set-property xyz.openbmc_project.Software.BMC.Updater \
//    /xyz/openbmc_project/software/%s \
//    xyz.openbmc_project.Software.Activation RequestedActivation s \
//    xyz.openbmc_project.Software.Activation.RequestedActivations.Active", image_id);
//
//    system(dbus_cmd);
//    return IPMI_CC_OK;
//}
//
//int get_post_code_value(void)
//{
//    char cpldpath[80];
//    int value = 0, cpldHwmid = 0, ret = 0;
//    FILE *io = NULL;
//
//    cpldHwmid = get_cpld_hwmon_idx(CPLD_CPU_CPLD_IDX);
//    if( cpldHwmid == -1 ){
//        return cpldHwmid;
//    }
//    sprintf(cpldpath, SYS_HWMON_PATH_FMT, cpldHwmid);
//    strcat(cpldpath, "post_code");
//    io = fopen(cpldpath, "r");
//    if( !io ){
//        return -1;
//    }
//    ret = std::fscanf(io, "%x", &value);
//    fclose(io);
//    if( ret > 0 ){
//        return value;
//    }
//    else{
//        return -1;
//    }
//}
//
//ipmi_ret_t ipmi_app_get_post_code_value(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *post_code = (uint8_t *)response;
//
//    if (*dataLen != 0){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    int ret = get_post_code_value();
//    if( ret < 0 ){
//        return IPMI_CC_SENSOR_INVALID;
//    }
//    *dataLen = 1;
//    *post_code = ret & 0xFF;
//    return IPMI_CC_OK;
//}

ipmi_ret_t ipmi_app_spi_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *spi_ret = (uint8_t *)response;
    char command[50];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/spi_test > /tmp/spi_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *spi_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_i2c_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *i2c_ret = (uint8_t *)response;
    char command[100];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/i2c_test > /tmp/i2c_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *i2c_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_jtag_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *jtag_ret = (uint8_t *)response;
    char command[100];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/jtag_test > /tmp/jtag_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *jtag_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

//ipmi_ret_t ipmi_app_psu_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *psu_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    sprintf(command, "/usr/local/bin/psu_test > /tmp/psu_log 2>&1");
//    ret = system(command);
//
//    *dataLen = 1;
//    *psu_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_tmp_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *tmp_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    sprintf(command, "/usr/local/bin/tmp_test > /tmp/tmp_log 2>&1");
//    ret = system(command);
//
//    *dataLen = 1;
//    *tmp_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_set_fan_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    uint8_t  *fan_ret = (uint8_t *)response;
//
//    if (*dataLen != 1) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    *dataLen = 0;
//
//    uint8_t  pwm_reg = *reqData;
//    char command[100];
//    int ret;
//
//    sprintf(command, "/usr/local/bin/fan_test -s %d > /tmp/fan_log 2>&1", pwm_reg);
//    ret = system(command);
//
//    *dataLen = 1;
//    *fan_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_get_fan_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *fan_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    sprintf(command, "/usr/local/bin/fan_test -g > /tmp/fan_log 2>&1");
//    ret = system(command);
//
//    *dataLen = 1;
//    *fan_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_fan_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *fan_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    sprintf(command, "/usr/local/bin/fan_test > /tmp/fan_log 2>&1 &");
//    ret = system(command);
//
//    *dataLen = 1;
//    *fan_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
ipmi_ret_t ipmi_app_power_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *ucd_ret = (uint8_t *)response;
    char command[100];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/power_test > /tmp/power_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *ucd_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_get_bmc_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *bmc_ret = (uint8_t *)response;
    char command[100];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/bmc_info > /tmp/bmc_info_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *bmc_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_ddr_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    uint8_t  ddr_size = *reqData;
    uint8_t  ddr_loop = *(reqData + 1);
    char command[100];

    if (*dataLen != 2) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    /* Due to IPMI timeout mechanism, so execute ddr_test on background */
    snprintf(command, sizeof(command), "/usr/local/bin/ddr_test %d %d > /tmp/ddr_test_log 2>&1 &", ddr_size, ddr_loop);
    system(command);

    *dataLen = 0;
    return IPMI_CC_OK;
}

//ipmi_ret_t ipmi_app_button_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *button_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    /* Due to IPMI timeout mechanism, so execute ddr_test on background */
//    sprintf(command, "/usr/local/bin/button_test > /tmp/button_log 2>&1 &");
//    ret = system(command);
//
//    *dataLen = 1;
//    *button_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_traffic_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t  *traffic_ret = (uint8_t *)response;
//    char command[100];
//    int ret;
//
//    if (*dataLen != 0) {
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    /* Due to IPMI timeout mechanism, so execute ddr_test on background */
//    sprintf(command, "/usr/local/bin/traffic_test > /tmp/traffic_log 2>&1 &");
//    ret = system(command);
//
//    *dataLen = 1;
//    *traffic_ret = WEXITSTATUS(ret) & 0xff;
//    return IPMI_CC_OK;
//}
//
ipmi_ret_t ipmi_app_i2c_read_byte(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    uint8_t  *i2c_ret = (uint8_t *)response;
    char command[200];
    int ret;

    if (*dataLen != 3) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    snprintf(command, sizeof(command), "i2cget -y -f %d 0x%x 0x%x > /tmp/i2c_get_value", reqData[0], reqData[1], reqData[2]);
    ret = system(command);

    if (ret) {
        return IPMI_CC_RESPONSE_ERROR;
    }

    snprintf(command, sizeof(command), "tail -c +3 /tmp/i2c_get_value > /tmp/i2c_tmp_value");
    system(command);

    char path[30];
    unsigned int value;
    sprintf(path, "/tmp/i2c_tmp_value");
    FILE *io = fopen(path, "r");
    if( !io ){
        return IPMI_CC_RESPONSE_ERROR;
    }

    std::fscanf(io, "%x", &value);
    fclose(io);

    snprintf(command, sizeof(command), "rm -rf /tmp/i2c_get_value /tmp/i2c_tmp_value");
    system(command);

    *dataLen = 1;
    *i2c_ret = value & 0xff;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_i2c_read_word(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    uint8_t  *i2c_ret = (uint8_t *)response;
    char command[200];
    int ret;

    if (*dataLen != 3) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    snprintf(command, sizeof(command), "var=`i2cget -y -f %d 0x%x 0x%x w` && echo ${var:0-4:2} > /tmp/hi_value ", reqData[0], reqData[1], reqData[2]);
    ret = system(command);

    if (ret) {
        return IPMI_CC_RESPONSE_ERROR;
    }

    snprintf(command, sizeof(command), "var=`i2cget -y -f %d 0x%x 0x%x w` && echo ${var:0-2:2} > /tmp/lo_value ", reqData[0], reqData[1], reqData[2]);
    ret = system(command);

    if (ret) {
        return IPMI_CC_RESPONSE_ERROR;
    }

    char path[30];
    unsigned int hi_value;
    sprintf(path, "/tmp/hi_value");
    FILE *io1 = fopen(path, "r");
    if( !io1 ){
        return IPMI_CC_RESPONSE_ERROR;
    }

    std::fscanf(io1, "%x", &hi_value);
    fclose(io1);

    unsigned int lo_value;
    sprintf(path, "/tmp/lo_value");
    FILE *io2 = fopen(path, "r");
    if( !io2 ){
        return IPMI_CC_RESPONSE_ERROR;
    }

    std::fscanf(io2, "%x", &lo_value);
    fclose(io2);

    //snprintf(command, sizeof(command), "rm -rf /tmp/i2c_get_value /tmp/i2c_tmp_value");
    //system(command);

    *dataLen = 2;
    *i2c_ret = hi_value & 0xff;
    i2c_ret++;
    *i2c_ret = lo_value & 0xff;

    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_i2c_write_byte(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    char command[200];
    int ret;

    if (*dataLen != 4) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    snprintf(command, sizeof(command), "i2cset -y -f %d 0x%x 0x%x 0x%x", reqData[0], reqData[1], reqData[2], reqData[3]);
    ret = system(command);

    if (ret) {
        return IPMI_CC_RESPONSE_ERROR;
    }

    *dataLen = 0;
    return IPMI_CC_OK;
}

ipmi_ret_t ipmi_app_i2c_write_word(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    unsigned char* reqData = static_cast<unsigned char*>(request);
    char command[200];
    int ret;

    if (*dataLen != 5) {
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    snprintf(command, sizeof(command), "i2cset -y -f %d 0x%x 0x%x 0x%x 0x%x", reqData[0], reqData[1], reqData[2], reqData[3], reqData[4]);
    ret = system(command);

    if (ret) {
        return IPMI_CC_RESPONSE_ERROR;
    }

    *dataLen = 0;
    return IPMI_CC_OK;
}

//ipmi_ret_t ipmi_app_phytool_read(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    uint8_t  *mdcmdio_ret = (uint8_t *)response;
//    char command[200];
//    int ret;
//
//    if (*dataLen != 3) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    snprintf(command, sizeof(command), "var=`phytool read eth%d/0x%x/0x%x` && echo ${var:0-4:2} > /tmp/hi_value ", reqData[0], reqData[1], reqData[2]);
//    ret = system(command);
//
//    if (ret) {
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    snprintf(command, sizeof(command), "var=`phytool read eth%d/0x%x/0x%x` && echo ${var:0-2:2} > /tmp/lo_value ", reqData[0], reqData[1], reqData[2]);
//    ret = system(command);
//
//    if (ret) {
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    char path[30];
//    unsigned int hi_value;
//    sprintf(path, "/tmp/hi_value");
//    FILE *io1 = fopen(path, "r");
//    if( !io1 ){
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    std::fscanf(io1, "%x", &hi_value);
//    fclose(io1);
//
//    unsigned int lo_value;
//    sprintf(path, "/tmp/lo_value");
//    FILE *io2 = fopen(path, "r");
//    if( !io2 ){
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    std::fscanf(io2, "%x", &lo_value);
//    fclose(io2);
//
//    *dataLen = 2;
//    *mdcmdio_ret = hi_value & 0xff;
//    mdcmdio_ret++;
//    *mdcmdio_ret = lo_value & 0xff;
//
//    return IPMI_CC_OK;
//}
//
//ipmi_ret_t ipmi_app_phytool_write(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    char command[200];
//    uint16_t phydata=0;
//    int ret;
//
//    if (*dataLen != 5) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    phydata = (reqData[3] << 8) | reqData[4];
//    snprintf(command, sizeof(command), "phytool write eth%d/0x%x/0x%x 0x%x", reqData[0], reqData[1], reqData[2], phydata);
//    ret = system(command);
//
//    if (ret) {
//        return IPMI_CC_RESPONSE_ERROR;
//    }
//
//    *dataLen = 0;
//    return IPMI_CC_OK;
//}
//
ipmi_ret_t ipmi_app_pcie_test(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t  *pcie_ret = (uint8_t *)response;
    char command[100];
    int ret;

    if (*dataLen != 0) {
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }
    sprintf(command, "/usr/local/bin/pcie_test > /tmp/pcie_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *pcie_ret = WEXITSTATUS(ret) & 0xff;
    return IPMI_CC_OK;
}

//#define COLD_START             0
//#define WARM_START             1
//
//static int reset_mac(int reset_type)
//{
//    int hwmIdx = 0;
//    char path[80] = {0};
//    hwmIdx = get_cpld_hwmon_idx(CPLD_FPGA_IDX);
//    if( hwmIdx == -1 )
//        return -1;
//    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//    if( reset_type == WARM_START ){
//        strcat(path, "rst_mac_switch");
//        FILE *io = fopen(path, "w");
//        if( !io ){
//            return -1;
//        }
//        int ret = std::fprintf(io, "%d", 0);
//        fclose(io);
//        if( ret <= 0 ){
//            return -1;
//        }
//        sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
//        strcat(path, "rst_mac_pcie");
//        io = fopen(path, "w");
//        if( !io ){
//            return -1;
//        }
//        ret = std::fprintf(io, "%d", 0);
//        fclose(io);
//        if( ret <= 0 ){
//            return -1;
//        }
//    }
//    else{
//        strcat(path, "brcm_cold_start");
//        FILE *io = fopen(path, "w");
//        if( !io ){
//            return -1;
//        }
//        int ret = std::fprintf(io, "%d", 1);
//        fclose(io);
//        if( ret <= 0 ){
//            return -1;
//        }
//        sleep(0.5);
//        io = fopen(path, "w");
//        if( !io ){
//            return -1;
//        }
//        ret = std::fprintf(io, "%d", 0);
//        fclose(io);
//        if( ret <= 0 ){
//            return -1;
//        }
//    }
//    return 0;
//}
//
//#define MAGIC_NUM_INVALID       -1
//#define DEV_RNG_HW              "/dev/random"
//#define RESERVOIR_NUM          4096
//
//static uint16_t reset_magic_num = (uint16_t)MAGIC_NUM_INVALID;
//static int magi_num_idx = 0;
//static int magi_reservoir_initialized = 0;
//static uint16_t magic_num_reservoir[RESERVOIR_NUM] = {(uint16_t)MAGIC_NUM_INVALID};
//
//static int get_rst_magic_reservoir(uint16_t *magic_num_reservoir)
//{
//    int ret = 0, size = 0, off = 0;
//    uint8_t *buffer = NULL;
//    int rng_fd = open(DEV_RNG_HW, O_RDONLY);
//    if( rng_fd == -1 ){
//        return -1;
//    }
//    size = sizeof(magic_num_reservoir[0]) * RESERVOIR_NUM;
//    buffer = (uint8_t *)&magic_num_reservoir[0];
//
//    while (size > 0) {
//        do {
//            ret = read(rng_fd, buffer + off, size);
//        } while ((ret == -1) && (errno == EINTR));
//        if (ret <= 0)
//            break;
//        off += ret;
//        size -= ret;
//    }
//    close(rng_fd);
//    if( ret <= 0 ){
//        return -1;
//    }
//    magi_reservoir_initialized = 1;
//    return 0;
//}
//
//static int get_rst_magic_num(void)
//{
//    magi_num_idx %= RESERVOIR_NUM;
//    if( !magi_reservoir_initialized ){
//        get_rst_magic_reservoir(magic_num_reservoir);
//    }
//    return magic_num_reservoir[magi_num_idx++];
//}
//
//static void reset_magicnum_handler(void)
//{
//    reset_magic_num = (uint16_t)MAGIC_NUM_INVALID;
//}
//
//ipmi_ret_t ipmi_app_reset_cmd(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    unsigned char* reqData = static_cast<unsigned char*>(request);
//    int ret = 0;
//    uint16_t magic_num_get = 0;
//
//    if(*dataLen == 0) { /* get magnic number */
//        *dataLen = sizeof(reset_magic_num);
//        reset_magic_num = get_rst_magic_num();
//        memcpy(response, &reset_magic_num, sizeof(reset_magic_num));
//        return IPMI_CC_OK;
//    }
//    if (*dataLen != 6) {
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//    *dataLen = 0;
//    if( reset_magic_num == (uint16_t)MAGIC_NUM_INVALID ){
//        return IPMI_CC_INVALID;
//    }
//
//    uint8_t  bmc_reset = *reqData; /* for cold start, it cold start mainboard & cpu */
//    uint8_t  cpu_reset = *(reqData + 1);
//    uint8_t  brcm_reset = *(reqData + 2);
//    uint8_t  reset_type = *(reqData + 3);
//    magic_num_get = (*(reqData + 4))  + ((*(reqData + 5)) << 8);
//
//    if( magic_num_get != reset_magic_num ){
//        return IPMI_CC_ILLEGAL_COMMAND;
//    }
//    if( reset_type == WARM_START ){
//        if( !( (!bmc_reset && cpu_reset && brcm_reset) ||
//            (!bmc_reset && cpu_reset && !brcm_reset) ||
//            (!bmc_reset && !cpu_reset && brcm_reset) ||
//            (bmc_reset && !cpu_reset && !brcm_reset) ||
//            (bmc_reset && cpu_reset && brcm_reset) )
//        ){ /* not in the valid reset command combination */
//            return IPMI_CC_ILLEGAL_COMMAND;
//        }
//        if( brcm_reset ){
//            ret = reset_mac(WARM_START);
//            if( ret != 0 ) goto FX_ERROR;
//        }
//        if( cpu_reset ){
//            run_power_reset(WARM_RESTART_CPU);
//        }
//        if( bmc_reset ){
//            ret = get_cpld_hwmon_idx(CPLD_CPU_CPLD_IDX); /* check system file exists */
//            if( ret == -1 ) goto FX_ERROR;
//            system("reset_myself.sh &");
//        }
//        reset_magicnum_handler();
//    }
//    else if (reset_type == COLD_START){
//        if( !( (!bmc_reset && cpu_reset && !brcm_reset) ||
//            (!bmc_reset && !cpu_reset && brcm_reset) ||
//            (!bmc_reset && cpu_reset && brcm_reset) )
//        ){ /* not in the valid reset command combination */
//            return IPMI_CC_ILLEGAL_COMMAND;
//        }
//
//        if( cpu_reset && brcm_reset ){
//            run_power_reset(COLD_START_SYSTEM);
//        }
//        if( cpu_reset && !brcm_reset ){
//            run_power_reset(COLD_START_CPU);
//        }
//        if( brcm_reset && !cpu_reset ){
//            ret = reset_mac(COLD_START);
//            if( ret == -1 ) goto FX_ERROR;
//        }
//        reset_magicnum_handler();
//    }
//    else{
//        return IPMI_CC_ILLEGAL_COMMAND;
//    }
//    return IPMI_CC_OK;
//
//FX_ERROR:
//    return IPMI_CC_SENSOR_INVALID;
//}
//
//ipmi_ret_t ipmi_app_check_peci_status(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
//                                    ipmi_request_t request,
//                                    ipmi_response_t response,
//                                    ipmi_data_len_t dataLen,
//                                    ipmi_context_t context)
//{
//    uint8_t *respData = static_cast<uint8_t*>(response);
//    char command[50];
//    int ret;
//
//    if (*dataLen != 0){
//        *dataLen = 0;
//        return IPMI_CC_REQ_DATA_LEN_INVALID;
//    }
//
//    snprintf(command, sizeof(command), "/usr/local/bin/peci_test > /tmp/peci_log 2>&1");
//    ret = system(command);
//
//    *dataLen = 1;
//    *respData = WEXITSTATUS(ret) & 0xff;
//
//    return IPMI_CC_OK;
//}
//
ipmi_ret_t ipmi_app_get_board_info(ipmi_netfn_t netfn, ipmi_cmd_t cmd,
                                    ipmi_request_t request,
                                    ipmi_response_t response,
                                    ipmi_data_len_t dataLen,
                                    ipmi_context_t context)
{
    uint8_t *respData = static_cast<uint8_t*>(response);
    char command[50];
    int ret;

    if (*dataLen != 0){
        *dataLen = 0;
        return IPMI_CC_REQ_DATA_LEN_INVALID;
    }

    snprintf(command, sizeof(command), "/usr/local/bin/eeprom_test > /tmp/eeprom_log 2>&1");
    ret = system(command);

    *dataLen = 1;
    *respData = WEXITSTATUS(ret) & 0xff;

    return IPMI_CC_OK;
}

void register_netfn_oem3_functions(void)
{
//    // <get QSFP info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_QSFP_DATA, nullptr,
//                           ipmi_app_get_qsfp_info, PRIVILEGE_USER);
//    // <set QSFP value>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_QSFP_DATA, nullptr,
//                           ipmi_app_set_qsfp_info, PRIVILEGE_USER);
//    // <get SFP info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_SFP_DATA, nullptr,
//                           ipmi_app_get_sfp_info, PRIVILEGE_USER);
//    // <set SFP value>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_SFP_DATA, nullptr,
//                           ipmi_app_set_sfp_info, PRIVILEGE_USER);
//    // <oem get thermal info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_THERMAL_DATA, nullptr,
//                           ipmi_app_get_temp_info, PRIVILEGE_USER);
//
//    // <oem get fan info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_FAN_DATA, nullptr,
//                           ipmi_app_get_fan_info, PRIVILEGE_USER);
//
//    // <oem set fan pwm>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_FAN_PWM, nullptr,
//                           ipmi_app_set_fan_info, PRIVILEGE_OPERATOR);
//
//    // <oem get psu info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_PSU_DATA, nullptr,
//                           ipmi_app_get_psu_info, PRIVILEGE_USER);
//
    // <oem get eeprom info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_EEPROM_DATA, nullptr,
                           ipmi_app_get_eeprom_info, PRIVILEGE_USER);

    // <oem set eeprom info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_EEPROM_DATA, nullptr,
                           ipmi_app_set_eeprom_info, PRIVILEGE_OPERATOR);

//    // <oem get front panel led info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_STATUS_LED, nullptr,
//                           ipmi_app_get_led_info, PRIVILEGE_USER);
//
//    // <oem set front panel led info>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_STATUS_LED, nullptr,
//                           ipmi_app_set_led_info, PRIVILEGE_OPERATOR);
//
//    // <oem get cpld version>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_CPLD_VERSION, nullptr,
//                           ipmi_app_get_cpld_version, PRIVILEGE_USER);
//
//    // <oem stop scan i2c bus>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_STOP_I2C_SCAN, nullptr,
//                           ipmi_app_stop_i2c_scan, PRIVILEGE_USER);
//
//    // <oem start scan i2c bus>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_START_I2C_SCAN, nullptr,
//                           ipmi_app_start_i2c_scan, PRIVILEGE_USER);
//
//    // <oem bmc halt>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_BMC_HALT, nullptr,
//                           ipmi_app_bmc_halt, PRIVILEGE_USER);
//
//    // <oem reset machine>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_RESET_CMD, nullptr,
//                           ipmi_app_reset_cmd, PRIVILEGE_ADMIN);
//
    // <oem get flash ID>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_FLASH_ID, nullptr,
                           ipmi_app_get_flash_id, PRIVILEGE_USER);

//    // <oem switch flash>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SWITCH_FLASH, nullptr,
//                           ipmi_app_switch_flash, PRIVILEGE_USER);
//
//    // <oem set power commands>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_POWER_CMD, nullptr,
//                           ipmi_app_power_cmd, PRIVILEGE_USER);
//
    // <oem get i2c bus scan status>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_SCAN_STATUS, nullptr,
                           ipmi_app_status_i2c_oem, PRIVILEGE_USER);

//    // <oem get eeprom mac>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_EEPROM_MAC, nullptr,
//                           ipmi_app_get_eeprom_mac, PRIVILEGE_USER);
//
//    // <oem set eeprom mac>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_EEPROM_MAC, nullptr,
//                           ipmi_app_set_eeprom_mac, PRIVILEGE_OPERATOR);
//
//    // <oem set dbus updater status>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_DBUS_UPDATER_STATUS, nullptr,
//                           ipmi_app_set_dbus_updater_status, PRIVILEGE_USER);
//
//    // <oem get post code value>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_POST_CODE, nullptr,
//                           ipmi_app_get_post_code_value, PRIVILEGE_USER);
//
    // <oem test spi function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SPI_TEST, nullptr,
                           ipmi_app_spi_test, PRIVILEGE_USER);

//    // <oem check peci status>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_PECI_CHECK, nullptr,
//                           ipmi_app_check_peci_status, PRIVILEGE_USER);
//
    // <oem get board info>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_BOARD_INFO, nullptr,
                           ipmi_app_get_board_info, PRIVILEGE_USER);

    // <oem test i2c function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_I2C_TEST, nullptr,
                           ipmi_app_i2c_test, PRIVILEGE_USER);

    // <oem test jtag function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_JTAG_TEST, nullptr,
                           ipmi_app_jtag_test, PRIVILEGE_USER);

//    // <oem test psu function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_PSU_TEST, nullptr,
//                           ipmi_app_psu_test, PRIVILEGE_USER);
//
//    // <oem test tmp function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_TMP_TEST, nullptr,
//                           ipmi_app_tmp_test, PRIVILEGE_USER);
//
//    // <oem set fan function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_SET_FAN_TEST, nullptr,
//                           ipmi_app_set_fan_test, PRIVILEGE_USER);
//
//    // <oem get fan function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_FAN_TEST, nullptr,
//                           ipmi_app_get_fan_test, PRIVILEGE_USER);
//
//    // <oem test fan function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_FAN_TEST, nullptr,
//                           ipmi_app_fan_test, PRIVILEGE_USER);
//
    // <oem test power function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_POWER_TEST, nullptr,
                           ipmi_app_power_test, PRIVILEGE_USER);

    // <oem get soc version function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_GET_BMC_INFO, nullptr,
                           ipmi_app_get_bmc_info, PRIVILEGE_USER);

    // <oem test ddr function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_DDR_TEST, nullptr,
                           ipmi_app_ddr_test, PRIVILEGE_USER);

    // <oem i2c read byte function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_I2c_READ_BYTE, nullptr,
                           ipmi_app_i2c_read_byte, PRIVILEGE_USER);

    // <oem i2c read word function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_I2c_READ_WORD, nullptr,
                           ipmi_app_i2c_read_word, PRIVILEGE_USER);

    // <oem i2c write byte function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_I2c_WRITE_BYTE, nullptr,
                           ipmi_app_i2c_write_byte, PRIVILEGE_USER);

    // <oem i2c write word function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_I2c_WRITE_WORD, nullptr,
                           ipmi_app_i2c_write_word, PRIVILEGE_USER);

//    // <oem phytool read function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_PHYTOOL_READ, nullptr,
//                           ipmi_app_phytool_read, PRIVILEGE_USER);
//
//    // <oem phytool write function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_PHYTOOL_WRITE, nullptr,
//                           ipmi_app_phytool_write, PRIVILEGE_USER);
//
//    // <oem test button function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_BUTTON_TEST, nullptr,
//                           ipmi_app_button_test, PRIVILEGE_USER);
//
//    // <oem test traffic function>
//    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_TRAFFIC_TEST, nullptr,
//                           ipmi_app_traffic_test, PRIVILEGE_USER);
//    
    // <oem test pcie function>
    ipmi_register_callback(NETFUN_OEM_EC, IPMI_CMD_PCIE_TEST, nullptr,
                           ipmi_app_pcie_test, PRIVILEGE_USER);

    return;
}
