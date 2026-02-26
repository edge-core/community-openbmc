#pragma once

#include "nlohmann/json.hpp"

#include <map>
#include <sdbusplus/bus.hpp>
#include <string>
#include <vector>

namespace picmg
{

using NumInstances = size_t;
using Json = nlohmann::json;

enum Commands
{
    // Get capability bits
    GET_TARGET_UPG_CAPABILITIES = 0x2E,
    GET_COMPONENT_PROPERTIES = 0x2F,
    ABORT_UPGRADE = 0x30,
    INITIATE_UPGRADE_ACTION = 0x31,
    UPLOAD_FIRMWARE_BLOCK = 0x32,
    FINISH_FIRMWARE_UPLOAD = 0x33,
    GET_UPGRADE_STATUS = 0x34,
    ACTIVATE_FIRMWARE = 0x35,
    QUERY_SELFTEST_RESULT = 0x36,
    QUERY_ROLLBACK_STATUS = 0x37,
    MANUAL_FIRMWARE_ROLLBACK = 0x38
};

static constexpr auto groupExtId = 0x00;

/** @struct GetUpgradeCapabilitiesRequest
 *
 */
struct GetUpgradeCapabilitiesRequest
{
} __attribute__((packed));

/** @struct GetUpgradeCapabilitiesResponse
 *
 */
struct GetUpgradeCapabilitiesResponse
{
    unsigned char revision;
    unsigned char globalCap;
    unsigned char upgTimeout;
    unsigned char selfTestTimeout;
    unsigned char rollbackTimeout;
    unsigned char inaccessTimeout;
    unsigned char componentsPresent;
} __attribute__((packed));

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
} GetUpgradeCapabilities_t;

/** @struct GetUpgradePropertiesRequest
 *
 */
struct GetUpgradePropertiesRequest
{
    unsigned char componentId;
    unsigned char selector;
} __attribute__((packed));

/** @struct GetGeneralPropertiesResponse
 *
 */
struct GetGeneralPropertiesResponse
{
    unsigned char generalProperties;
} __attribute__((packed));

/** @struct GetUpgradeStatusRequest
 *
 */
struct GetUpgradeStatusRequest
{
} __attribute__((packed));

/** @struct GetUpgradeStatusResponse
 *
 */
struct GetUpgradeStatusResponse
{
    unsigned char cmdInProcess;
    unsigned char lastCmdCompCode;
} __attribute__((packed));;

} // namespace picmg
