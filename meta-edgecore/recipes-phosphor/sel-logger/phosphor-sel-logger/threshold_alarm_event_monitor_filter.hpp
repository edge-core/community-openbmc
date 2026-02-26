#pragma once
#include <vector>
#include <string>


static const std::vector<std::string> monitor_sensors_whitelist({
    "/xyz/openbmc_project/sensors/temperature/MEM0_TEMP",
    "/xyz/openbmc_project/sensors/temperature/MEM1_TEMP",
});