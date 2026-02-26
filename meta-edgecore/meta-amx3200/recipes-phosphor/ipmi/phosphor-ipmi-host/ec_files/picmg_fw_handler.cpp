#include "config.h"
#include "picmg_fw_handler.hpp"
#include <bitset>
#include <cmath>
#include <fstream>
#include <iostream>
#include <unistd.h>
#include <dirent.h>
#include <ipmid/api.hpp>
#include <ipmid/utils.hpp>
#include <nlohmann/json.hpp>
#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/bus.hpp>
#include <variant>
#include <filesystem>
#include <xyz/openbmc_project/Common/error.hpp>

void register_netfn_picmg_function() __attribute__((constructor));

#define        COMP_GEN_PROPERTIES  0
#define        COMP_CURRENT_VERSION 1
#define        COMP_DESCRIPTION_STRING  2
#define        COMP_ROLLBACK_FIRMWARE_VERSION  3
#define        COMP_DEFERRED_FIRMWARE_VERSION 4
#define        COMP_RESERVED    5
#define        COMP_OEM_PROPERTIES   192

#define        COMPONENT_MAX        8
#define        CURR_VERSION_MAX     6

#define        HPM_UPG_IMG_FOLDER    "/tmp/hpm_images"
#define        HPM_UPG_STATUS_FILE   "/tmp/hpm_images/status"

ipmi::RspType<uint8_t, // hpmVersion
              uint8_t, // GlobalCapabilities
              uint8_t, // upgradeTimeout
              uint8_t, // selftestTimeout
              uint8_t, // rollbackTimeout
              uint8_t, // inaccessTimeout
              uint8_t  // componentsPresent
             >
    ipmiPicmgGetUpgradeCapabilities(ipmi::Context::ptr ctx)
{
    typedef struct _GetUpgradeCapabilities_s
    {
        unsigned char revision;
        unsigned char globalCap;
        unsigned char upgTimeout;
        unsigned char selfTestTimeout;
        unsigned char rollbackTimeout;
        unsigned char inaccessTimeout;
        unsigned char componentsPresent;
        uint8_t readFail;
    } __GetUpgradeCapabilities_t;
    static __GetUpgradeCapabilities_t picmg_cap_ec;
    static bool picmg_cap_initialized = false;
    const char* filename = "/usr/share/ipmi-providers/picmg_cap.json";
    if( !picmg_cap_initialized ){
        std::ifstream capFile(filename);
        if (capFile.is_open()) {
            auto data = nlohmann::json::parse(capFile, nullptr, false);
            if (!data.is_discarded()) {
                picmg_cap_ec.revision = data.value("revision", 1);
                picmg_cap_ec.globalCap = data.value("globalCapabilities", 0);
                picmg_cap_ec.upgTimeout = data.value("upgrade_timeout", 0);
                picmg_cap_ec.selfTestTimeout = data.value("selftest_timeout", 0);
                picmg_cap_ec.rollbackTimeout = data.value("rollback_timeout", 0);
                picmg_cap_ec.inaccessTimeout = data.value("inaccess_timeout", 0);
                picmg_cap_ec.componentsPresent = data.value("component_present", 0);
                picmg_cap_ec.readFail = 0;
            }
            else{
                picmg_cap_ec.readFail = 1;
                return ipmi::responseInvalidFieldRequest();
            }
        }
        else{
            picmg_cap_ec.readFail = 2;
            return ipmi::responseUnspecifiedError();
        }
        picmg_cap_initialized = true;
    }
    else{
        switch( picmg_cap_ec.readFail ){
        case 1:
            return ipmi::responseInvalidFieldRequest();
        case 2:
            return ipmi::responseUnspecifiedError();
        }
    }
    return ipmi::responseSuccess(picmg_cap_ec.revision, picmg_cap_ec.globalCap,
                          picmg_cap_ec.upgTimeout, picmg_cap_ec.selfTestTimeout,
                          picmg_cap_ec.rollbackTimeout, picmg_cap_ec.inaccessTimeout,
                          picmg_cap_ec.componentsPresent);
}

int get_gen_prop(uint8_t componentId, uint8_t &gen_prop)
{
    typedef struct _GeneralProperties_s
    {
        uint8_t property;
        uint8_t readFail;
    } __GeneralProperties_t;
    static __GeneralProperties_t  picmg_prop_ec[COMPONENT_MAX];
    static bool prop_id_initialized[COMPONENT_MAX] = {false};
    char filename[64];

    strcpy(filename, "/usr/share/ipmi-providers/picmg_prop.json");

    if ( !prop_id_initialized[componentId] ) {
        std::ifstream propFile(filename);
        if (propFile.is_open()) {
            auto data = nlohmann::json::parse(propFile, nullptr, false);
            if (!data.is_discarded()) {
                char field_na[20];
                picmg_prop_ec[componentId].property = 0;
                sprintf(field_na, "coldreset_%d", componentId);
                if ( data.value(field_na, 0) ) {
                    picmg_prop_ec[componentId].property |= 1 << 5;
                }
                sprintf(field_na, "activation_%d", componentId);
                if ( data.value(field_na, 0) ) {
                    picmg_prop_ec[componentId].property |= 1 << 4;
                }
                sprintf(field_na, "compare_%d", componentId);
                if ( data.value(field_na, 0) ) {
                    picmg_prop_ec[componentId].property |= 1 << 3;
                }
                sprintf(field_na, "prepare_%d", componentId);
                if ( data.value(field_na, 0) ) {
                    picmg_prop_ec[componentId].property |= 1 << 2;
                }
                picmg_prop_ec[componentId].property |= data.value("rollback", 0) & 0x03;
                picmg_prop_ec[componentId].readFail = 0;
            }
            else {
                picmg_prop_ec[componentId].readFail = 1;
            }
        }
        else {
            picmg_prop_ec[componentId].readFail = 2;
        }
    }

    gen_prop = picmg_prop_ec[componentId].property;
    return picmg_prop_ec[componentId].readFail;
}

#define  SYS_HWMON_PATH_FMT  "/sys/class/hwmon/hwmon%d/"

extern int get_cpld_hwmon_idx(int cpld_index);

int get_cpld_currVersion(uint8_t componentId, uint8_t ver[], int arr_size)
{
    char cpldpath[80];
    const char *ver_field = "cpld_version";
    int ret, i, cpldIdx = 0;
    int val_maj = 0, val_min = 0;

    switch( componentId ){
    case 1:
        cpldIdx = 2;
        break;
    case 2:
        cpldIdx = 4;
        break;
    case 3:
        cpldIdx = 6;
        break;
    }

    int cpldHwmIdx = get_cpld_hwmon_idx(cpldIdx);
    if( cpldHwmIdx < 0 ){
        return 1;
    }

    sprintf(cpldpath, SYS_HWMON_PATH_FMT, cpldHwmIdx);
    strcat(cpldpath, ver_field);

    FILE *cpldio = fopen(cpldpath, "r");
    if( !cpldio ){
        return 2;
    }
    ret = std::fscanf(cpldio, "0x%02x 0x%02x", &val_maj, &val_min);
    fclose(cpldio);
    if( ret <= 0 ){
        return 3;
    }
    ver[0] = val_maj & 0xff;

    i = 1;
    if( ret > 1 ){
        i = 2;
        ver[1] = val_min & 0xff;
    }
    for( ; i<arr_size; i++ ){
        ver[i] = 0xff;
    }

    return 0;
}

int get_bios_currVersion(uint8_t ver[], int arr_size)
{
    int i,ret;
    char  command[80],bios_version_filename[80];
    char  buf[80]= {0};
    char  *pchar=NULL;
    int   a=0,b=0,c=0,d=0;

    sprintf(command, "fw-util dcscm --version bios &> /tmp/bios_version");
    ret = system(command);
    if( ret != 0 ){
        return -1;
    }
    FILE *fpRead;
    sprintf(bios_version_filename, "/tmp/bios_version");
    fpRead = fopen(bios_version_filename, "r");
    if( !fpRead ){
        return -1;
    }
    pchar = fgets(buf, sizeof(buf), fpRead);
    fclose(fpRead);

    if( NULL == pchar ){
        return -1;
    }

    sscanf(pchar,"BIOS Version: %02x.%02x.%02x.%02x", &a,&b,&c,&d);
    ver[0] = a;
    ver[1] = b;
    ver[2] = c;
    ver[3] = d;

    /* static value*/
    for( i=4; i<arr_size; i++ ){
        ver[i] = 0xff;
    }

    return 0;
}

int get_dcscm_currVersion(uint8_t ver[], int arr_size)
{
    int i,ret;
    char  command[80],dcscm_version_filename[80];
    char  buf[80]= {0};
    char  *pchar=NULL;
    int   val_maj = 0, val_min = 0;

    sprintf(command, "fw-util dcscm --version dcscm_cpld &> /tmp/dcscm_version");
    ret = system(command);
    if( ret != 0 ){
        return -1;
    }
    FILE *fpRead;
    sprintf(dcscm_version_filename, "/tmp/dcscm_version");
    fpRead = fopen(dcscm_version_filename, "r");
    if( !fpRead ){
        return -1;
    }
    pchar = fgets(buf, sizeof(buf), fpRead);
    fclose(fpRead);

    if( NULL == pchar ){
        return -1;
    }

    sscanf(pchar,"DCSCM_CPLD Version: 0x%02x 0x%02x", &val_maj, &val_min);
    ver[0] = val_maj & 0xff;
    ver[1] = val_min & 0xff;

    for( i=2; i<arr_size; i++ ){
        ver[i] = 0xff;
    }

    return 0;
}

int get_currVersion_prop(uint8_t componentId, uint8_t ver[], int arr_size)
{
    int ret = 0;
    switch( componentId ){
    case 0:
	ret = get_dcscm_currVersion(ver, arr_size);
        break;
    case 1:
	ret = get_cpld_currVersion(componentId, ver, arr_size);
        break;
    case 2:
        ret = get_cpld_currVersion(componentId, ver, arr_size);
        break;
    case 3:
	ret = get_cpld_currVersion(componentId, ver, arr_size);
	break;
    }

    return ret;
}

int get_description_prop(uint8_t componentId, std::string &desc)
{
    typedef struct _DescProperties_s
    {
        std::string  desc;
        uint8_t readFail;
    } __DescProperties_t;
    static __DescProperties_t  prop_desc[COMPONENT_MAX];
    static bool prop_id_initialized[COMPONENT_MAX] = {false};
    char filename[64];

    strcpy(filename, "/usr/share/ipmi-providers/picmg_prop.json");

    if ( !prop_id_initialized[componentId] ) {
        std::ifstream propFile(filename);
        if (propFile.is_open()) {
            auto data = nlohmann::json::parse(propFile, nullptr, false);
            if (!data.is_discarded()) {
                char field_na[20];
                sprintf(field_na, "description_%d", componentId);
                prop_desc[componentId].desc = data.value(field_na, "");
                prop_desc[componentId].readFail = 0;
            }
            else{
                prop_desc[componentId].readFail = 1;
            }
        }
        else{
            prop_desc[componentId].readFail = 2;
        }
    }
    desc = prop_desc[componentId].desc;
    return prop_desc[componentId].readFail;
}

ipmi::RspType< std::vector<uint8_t>
             >
    ipmiPicmgGetUpgradeProperties(ipmi::Context::ptr ctx,
                                  uint8_t componentId,
                                  uint8_t selector)
{
    std::vector<uint8_t> rspProperties;
    int ret = 0, is_support = 1;

    if( componentId >= COMPONENT_MAX ){
        return ipmi::responseParmOutOfRange();
    }
    if( componentId >= 7 ){
        return ipmi::responseInvalidFieldRequest();
    }

    switch( selector ) {
        case COMP_GEN_PROPERTIES: {
            uint8_t genProp;
            ret = get_gen_prop(componentId, genProp);
            if( ret == 1 ){
                return ipmi::responseInvalidFieldRequest();
            }
            else if( ret == 2 ){
                return ipmi::responseUnspecifiedError();
            }
            rspProperties.push_back (genProp);
            break;
        }
        case COMP_CURRENT_VERSION: {
            uint8_t  versProp[CURR_VERSION_MAX];
            ret = get_currVersion_prop(componentId, versProp, CURR_VERSION_MAX);
            if( ret != 0 ){
                return ipmi::responseInvalidFieldRequest();
            }
            std::copy(&versProp[0], versProp + CURR_VERSION_MAX, std::back_inserter(rspProperties));
            break;
        }
        case COMP_DESCRIPTION_STRING: {
            std::string descProp;
            ret = get_description_prop(componentId, descProp);
            if( ret == 1 ){
                return ipmi::responseInvalidFieldRequest();
            }
            else if( ret == 2 ){
                return ipmi::responseUnspecifiedError();
            }
            std::copy(descProp.begin(), descProp.end(), std::back_inserter(rspProperties));
            rspProperties.push_back(0);
            break;
        }
        default : 
            is_support = 0;
    }

    if (is_support == 1)
        return ipmi::responseSuccess(rspProperties);
    else
        return ipmi::responseInvalidFieldRequest();
}

namespace fs = std::filesystem;
ipmi::RspType<> ipmiPicmgActivation(ipmi::Context::ptr ctx)
{
    fs::path folder{HPM_UPG_IMG_FOLDER};
    if (!fs::is_directory(folder)) {
        return ipmi::responseDestinationUnavailable();
    }
    fs::path path{HPM_UPG_STATUS_FILE};
    if (fs::exists(path)) {
        std::ifstream infile;
        char *status_buf = new char[16];
        infile.open(HPM_UPG_STATUS_FILE);
        infile.read(status_buf, 4);
        if( !strncmp(status_buf, "1", 1) ){
            delete[] status_buf;
            return ipmi::responseDuplicateRequest();
        }
    }

    system("/usr/bin/hpm_upgrade_img.sh &");
    return ipmi::responseFwInprogress();
}

ipmi::RspType<uint8_t, // cmdInProcess
              uint8_t  // lastCmdCompCode
             >
    ipmiPicmgGetUpgradeStatus(ipmi::Context::ptr ctx)
{
    fs::path folder{HPM_UPG_IMG_FOLDER};
    if (!fs::is_directory(folder)) {
        return ipmi::responseSuccess(0, 0xD3);
    }
    fs::path path{HPM_UPG_STATUS_FILE};
    if (fs::exists(path)) {
        std::ifstream infile;
        char *status_buf = new char[16];
        infile.open(HPM_UPG_STATUS_FILE);
        infile.read(status_buf, 4);
        if( !strncmp(status_buf, "1", 1) ){
            delete[] status_buf;
            return ipmi::responseSuccess(0x80, 0); /* in progress */
        }
        else if( !strncmp(status_buf, "9", 1) ){
            uint32_t prog_code = 0;
            prog_code = strtol (status_buf, NULL, 16);
            delete[] status_buf;
            return ipmi::responseSuccess(static_cast<uint8_t>(prog_code), 0);
        }
        else if( !strncmp(status_buf, "2", 1) ){
            delete[] status_buf;
            return ipmi::responseSuccess(0, 0);
        }
        else{
            return ipmi::responseSuccess(0, 0xD4);
        }
    }

    return ipmi::responseSuccess(0, 0x80);
}

void register_netfn_picmg_function()
{
    ipmi::registerGroupHandler(ipmi::prioOpenBmcBase, picmg::groupExtId,
                          picmg::GET_TARGET_UPG_CAPABILITIES,
                          ipmi::Privilege::Admin, ipmiPicmgGetUpgradeCapabilities);

    ipmi::registerGroupHandler(ipmi::prioOpenBmcBase, picmg::groupExtId,
                          picmg::GET_COMPONENT_PROPERTIES,
                          ipmi::Privilege::Admin, ipmiPicmgGetUpgradeProperties);

    ipmi::registerGroupHandler(ipmi::prioOpenBmcBase, picmg::groupExtId,
                          picmg::ACTIVATE_FIRMWARE,
                          ipmi::Privilege::Admin, ipmiPicmgActivation);

    ipmi::registerGroupHandler(ipmi::prioOpenBmcBase, picmg::groupExtId,
                          picmg::GET_UPGRADE_STATUS,
                          ipmi::Privilege::Admin, ipmiPicmgGetUpgradeStatus);
}
