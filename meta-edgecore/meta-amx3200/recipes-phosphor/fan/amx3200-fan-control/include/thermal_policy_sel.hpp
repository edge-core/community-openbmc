#pragma once

#include <map>
#include <iomanip>
#include <sstream>
#include <string>
#include <map>
#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>
#include "xyz/openbmc_project/Logging/SEL/error.hpp"
#include "dbus_access.hpp"
#include "thermal_policy_stage.hpp"

#ifndef DEBUG_MSG
#define DEBUG_MSG      0
#endif

#define SENSOR_DATA_BIAS         127


#define LOGGING_ENTRY_SERVICE            "xyz.openbmc_project.Logging"
#define LOGGING_ENTRY_PATH               "/xyz/openbmc_project/logging/entry/"
#define LOGGING_ENTRY_INTERFACE          "xyz.openbmc_project.Object.Delete"
#define LOGGING_ENTRY_DELETE             "Delete"

#define SENSOR_THRESHOLD_PATH                    "/xyz/openbmc_project/sensors/temperature/"
#define SENSOR_THRESHOLD_CRITICAL_INTERFACE      "xyz.openbmc_project.Sensor.Threshold.Critical"
#define SENSOR_THRESHOLD_WARNING_INTERFACE       "xyz.openbmc_project.Sensor.Threshold.Warning"

using namespace phosphor::logging;
using namespace xyz::openbmc_project::Logging::SEL;
using SELCreatedWarn =
    sdbusplus::xyz::openbmc_project::Logging::SEL::Error::CreatedWarn;
using SELCreatedCrit =
    sdbusplus::xyz::openbmc_project::Logging::SEL::Error::CreatedCrit;

namespace thermal_policy
{
namespace sel
{

enum class IPMIThresholdEventOffsets : uint8_t
{
    lowerNonCritGoingLow = 0x00,
    lowerCritGoingLow = 0x02,
    upperNonCritGoingHigh = 0x07,
    upperCritGoingHigh = 0x09,
    unknown = 0xff,
};

typedef std::pair<std::string, int> SensorEventEntryID;

static constexpr const uint8_t thresholdEventDataTriggerReadingByte2 = (1 << 6);
static constexpr const uint8_t thresholdEventDataTriggerReadingByte3 = (1 << 4);

static constexpr uint8_t sel_system_type = 0x02;
static constexpr uint16_t sel_bmc_genID = 0x0020;
constexpr const char* threshold_warnlo = "WarningLow";
constexpr const char* threshold_warnhi = "WarningHigh";
constexpr const char* threshold_critlo = "CriticalLow";
constexpr const char* threshold_crithi = "CriticalHigh";
constexpr const char* threshold_unknow = "unknow";
constexpr const bool assert = true;
constexpr const bool deassert = false;

static inline std::string HexStr(const std::vector<uint8_t> &data) {
    std::stringstream ss;
    ss << std::hex;
    for (auto el : data)
        ss << std::setw(2) << std::setfill('0') << (int)el;
    return ss.str();
}

static inline int CreateLoggingEntry(ThermalPolicySensor& sensor, std::string&& event, bool assert) {

    std::vector<uint8_t> event_data(3);
    int event_type = 0;
    std::string threshold_msg = "";
    std::string sensor_path = SENSOR_THRESHOLD_PATH + sensor.name;
    std::string sensor_interface = "";
    std::string sensor_property = "";
    auto bus = sdbusplus::bus::new_default();

    enum EventType
    {
        eventNone,
        eventInfo,
        eventWarn,
        eventCrit
    };

    if (event == "CriticalLow") {
        event_type = eventCrit;
        threshold_msg = "critical low";
        event_data[0] = static_cast<uint8_t>(IPMIThresholdEventOffsets::lowerCritGoingLow);
        sensor_interface = SENSOR_THRESHOLD_CRITICAL_INTERFACE;
        sensor_property = threshold_critlo;
    }
    else if (event == "WarningLow") {
        event_type = eventWarn;
        threshold_msg = "warning low";
        event_data[0] = static_cast<uint8_t>(IPMIThresholdEventOffsets::lowerNonCritGoingLow);
        sensor_interface = SENSOR_THRESHOLD_WARNING_INTERFACE;
        sensor_property = threshold_warnlo;
    }
    else if (event == "WarningHigh") {
        event_type = eventWarn;
        threshold_msg = "warning high";
        event_data[0] = static_cast<uint8_t>(IPMIThresholdEventOffsets::upperNonCritGoingHigh);
        sensor_interface = SENSOR_THRESHOLD_WARNING_INTERFACE;
        sensor_property = threshold_warnhi;
    }
    else if (event == "CriticalHigh") {
        event_type = eventCrit;
        threshold_msg = "critical high";
        event_data[0] = static_cast<uint8_t>(IPMIThresholdEventOffsets::upperCritGoingHigh);
        sensor_interface = SENSOR_THRESHOLD_CRITICAL_INTERFACE;
        sensor_property = threshold_crithi;
    }
    else {
        return -1;
    }

    event_data[0] |= thresholdEventDataTriggerReadingByte2 |
                    thresholdEventDataTriggerReadingByte3;

    event_data[1] =  static_cast<uint8_t> (sensor.GetCurrentThermalValue() / 1000 + SENSOR_DATA_BIAS);

    try {
        event_data[2] = static_cast<uint8_t>(
                std::get<double>(
                    getProperty(
                        bus, sensor_path, sensor_interface, sensor_property, EC_FAN_DBUS_TIMEOUT)) + SENSOR_DATA_BIAS);
    }
    catch (...) {
        if (DEBUG_MSG)
            log<level::ERR>((sensor.name + " : Error, get threshold value").c_str());
        event_data[2] = 0;
    }

    std::string sel_data_str = HexStr(event_data);
    unsigned int entryID;
    switch (event_type) {
        case eventWarn:
            entryID = report<SELCreatedWarn>(
                CreatedWarn::RECORD_TYPE(sel_system_type), CreatedWarn::GENERATOR_ID(sel_bmc_genID),
                CreatedWarn::SENSOR_DATA(sel_data_str.c_str()), CreatedWarn::EVENT_DIR(assert),
                CreatedWarn::SENSOR_PATH(sensor_path.c_str()));
            break;

        case eventCrit:
            entryID = report<SELCreatedCrit>(
                CreatedCrit::RECORD_TYPE(sel_system_type), CreatedCrit::GENERATOR_ID(sel_bmc_genID),
                CreatedCrit::SENSOR_DATA(sel_data_str.c_str()), CreatedCrit::EVENT_DIR(assert),
                CreatedCrit::SENSOR_PATH(sensor_path.c_str()));
            break;

        default:
            return -1;
    }

    return entryID;

}

static inline void RemoveLoggingEntry(int entryID) {
    auto bus = sdbusplus::bus::new_default();
    std::string entryID_path = LOGGING_ENTRY_PATH + std::to_string(entryID);
    try {
        auto delete_entry = bus.new_method_call(
            LOGGING_ENTRY_SERVICE, entryID_path.c_str(),
            LOGGING_ENTRY_INTERFACE , LOGGING_ENTRY_DELETE);
        bus.call(delete_entry);
    }
    catch (...) {
        log<level::ERR>(("Delete entry ID " + std::to_string(entryID) + " fail").c_str());
        throw;
    }

    log<level::WARNING>(("Delete entry ID " + std::to_string(entryID) + " ok").c_str());
}

class LoggingEntryManager
{
    private:
        std::map<std::string, SensorEventEntryID> sensor_sel_entryID;

    public:
        void AddSensorToManager(ThermalPolicySensor&);
        std::string GetEventOffset(std::string&&);
        int GetEntryID(std::string&&);
        SensorEventEntryID GetEvent(std::string&&);
        void CreateEvent(ThermalPolicySensor&, std::string&&);
        void DefaultAllSensor();
};

inline void LoggingEntryManager::AddSensorToManager(ThermalPolicySensor& sensor) {
    sensor_sel_entryID.insert({
        sensor.name, SensorEventEntryID {"unknow", -1}});
}

inline std::string LoggingEntryManager::GetEventOffset(std::string&& sensor_name) {
    if (sensor_sel_entryID.find(sensor_name) == sensor_sel_entryID.end())
        return "Not_Found";
    return sensor_sel_entryID[sensor_name].first;
}

inline int LoggingEntryManager::GetEntryID(std::string&& sensor_name) {
    if (sensor_sel_entryID.find(sensor_name) == sensor_sel_entryID.end())
        return -2;
    return sensor_sel_entryID[sensor_name].second;
}

inline SensorEventEntryID LoggingEntryManager::GetEvent(std::string&& sensor_name) {
    if (sensor_sel_entryID.find(sensor_name) == sensor_sel_entryID.end())
        return  SensorEventEntryID {"Not_Found", -2};
    return sensor_sel_entryID[sensor_name];
}

inline void LoggingEntryManager::CreateEvent(ThermalPolicySensor& sensor, std::string&& event_type) {
    if (sensor_sel_entryID.find(sensor.name) == sensor_sel_entryID.end()) {
        log<level::ERR>(("Not found " + sensor.name +  " in manager").c_str());
        return;
    }

    if (sensor_sel_entryID[sensor.name].first == event_type)
        return;

    int entryID = CreateLoggingEntry(sensor, std::move(event_type), true);
    sensor_sel_entryID[sensor.name] = SensorEventEntryID {event_type, entryID};
}

inline void LoggingEntryManager::DefaultAllSensor() {
    for (auto& [_, v] : sensor_sel_entryID) {
        v = SensorEventEntryID {"unknow", -1};
    }
}

}// namespace sel
}// namespace thermal_policy