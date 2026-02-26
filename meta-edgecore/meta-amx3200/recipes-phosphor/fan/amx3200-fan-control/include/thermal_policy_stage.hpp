#pragma once

#include <string>
#include <vector>
#include <variant>
#include <sdbusplus/bus.hpp>
#include <phosphor-logging/log.hpp>
#include <systemd/sd-bus.h>
#include "dbus_access.hpp"
#include "thermal_policy_fan.hpp"

#ifndef DEBUG_MSG
#define DEBUG_MSG      0
#endif
#define THERMAL_SENSOR_ERR   -300000
#define DBUS_THERMAL_PATH           "/xyz/openbmc_project/sensors/temperature/"
#define DBUS_THERMAL_INTERFACE      "xyz.openbmc_project.Sensor.Value"
#define DBUS_THERMAL_PROPERTY       "Value"


using namespace phosphor::logging;

namespace thermal_policy
{
class ThermalPolicySensor
{
    private:
        int current_value = 0;
        bool last_update = true;

    public:
        std::string name;
        ThermalPolicySensor(std::string&& s1): name(s1) {}
        void UpdateThermalValue();
        int GetCurrentThermalValue();
        bool CheckLastUpdate();
        friend class ThermalPolicyStage;
        friend class ThermalUpperLimitStage;
        friend class ThermalLowerLimitStage;
};

inline void ThermalPolicySensor::UpdateThermalValue() {
    int thermal_value = 0;
    std::string dbus_path = DBUS_THERMAL_PATH + name;
    if (DEBUG_MSG) 
        log<level::INFO>(("Dbus path name: " + dbus_path).c_str());
    
    auto bus = sdbusplus::bus::new_default();
    try {
        thermal_value = static_cast<int>(
                std::get<double>(
                    getProperty(
                        bus, dbus_path, DBUS_THERMAL_INTERFACE, DBUS_THERMAL_PROPERTY, EC_FAN_DBUS_TIMEOUT))) * 1000;
    }
    catch (...) {
        if (DEBUG_MSG) 
            log<level::ERR>((name + " : Error, update thermal value").c_str());
        current_value = THERMAL_SENSOR_ERR;
        last_update = false;
        throw;
    }

    if (DEBUG_MSG) 
        log<level::INFO>(("Update " + name + ": " + std::to_string(thermal_value)).c_str());

    current_value = thermal_value;
    last_update = true;
}

inline int ThermalPolicySensor::GetCurrentThermalValue() {
    if (DEBUG_MSG) 
        log<level::INFO>(("Get " + name + ": " + std::to_string(current_value)).c_str());
    return current_value;
}

inline bool ThermalPolicySensor::CheckLastUpdate() {
    return last_update;
}

class ThermalPolicyStage
{
    protected:
        bool trigger = false;
        std::vector<std::pair<ThermalPolicySensor*, int>> sensor_vector;
        void (*TriggerFuncHandler)() = nullptr;

    public:
        std::string stage_name;
        ThermalPolicyStage(std::string&& s): stage_name(s) {}
        void SetupTriggerFuncHandler(void (*)());
        void AddThermalSensor(ThermalPolicySensor&, int);
        void DisableTrigger();
        void TriggerFuncCtrl();
        virtual bool CheckCurrentStatus() = 0;

};

inline void ThermalPolicyStage::SetupTriggerFuncHandler(void (*f)()) {
    TriggerFuncHandler = f;
}

inline void ThermalPolicyStage::AddThermalSensor(ThermalPolicySensor& sensor, int limit_value) {
    sensor_vector.push_back(std::make_pair(&sensor, limit_value));

    if (DEBUG_MSG) 
        log<level::INFO>((stage_name + " add sensor: " + sensor.name).c_str());
    
    return;
}

inline void ThermalPolicyStage::DisableTrigger() {
    trigger = false;
}

inline void ThermalPolicyStage::TriggerFuncCtrl() {
    if (TriggerFuncHandler == nullptr) {
        log<level::ERR>("Error, not define trigger function handler");
        return;
    }

    if (!trigger) 
        return;

    (*TriggerFuncHandler)();
}

/* Only one sensor above threshold */
class ThermalUpperLimitStage : public ThermalPolicyStage
{
    private:
        std::vector<ThermalPolicySensor*> above_thermal_sensors;
    public:
        ThermalUpperLimitStage(std::string&& s): ThermalPolicyStage(std::move(s)) {}
        bool CheckCurrentStatus();
        bool CheckAboveThermalSensors(std::string&&);
        std::vector<ThermalPolicySensor*> GetAboveThermalSensors();
};

inline bool ThermalUpperLimitStage::CheckCurrentStatus() {
    trigger = false;
    above_thermal_sensors.clear();
    int curret_thermal_value;
    for (auto sensor_pair : sensor_vector) {
        auto sensor = sensor_pair.first;
        auto limit_value = sensor_pair.second;
        if (DEBUG_MSG) 
            log<level::INFO>(("Check sensor: " + sensor->name).c_str());

        curret_thermal_value = sensor->GetCurrentThermalValue();
        if (curret_thermal_value == THERMAL_SENSOR_ERR) {
            if (DEBUG_MSG) 
                log<level::WARNING>((sensor->name + " thermal sensor fail").c_str());
            continue;
        }

        if (curret_thermal_value < limit_value) 
            continue;

        trigger = true;
        above_thermal_sensors.push_back(sensor);

        if (DEBUG_MSG)
            log<level::WARNING>((stage_name + " is trigger").c_str());
    }

    return trigger;
}

inline std::vector<ThermalPolicySensor*> ThermalUpperLimitStage::GetAboveThermalSensors() {
    return above_thermal_sensors;
}

inline bool ThermalUpperLimitStage::CheckAboveThermalSensors(std::string&& sensor_name) {
    for (auto const& above_sensor : above_thermal_sensors) {
        if (above_sensor->name == sensor_name)
            return true;
    }
    return false;
}

class ThermalLowerLimitStage : public ThermalPolicyStage
{
    public:
        ThermalLowerLimitStage(std::string&& s): ThermalPolicyStage(std::move(s)) {}
        bool CheckCurrentStatus();
};

/* Only one sensor below threshold */
//inline bool ThermalLowerLimitStage::CheckCurrentStatus() {
//    trigger = false;
//    int curret_thermal_value;
//    for (auto sensor_pair : sensor_vector) {
//        auto sensor = sensor_pair.first;
//        auto limit_value = sensor_pair.second;
//        if (DEBUG_MSG) 
//            log<level::INFO>(("Check sensor: " + sensor->name).c_str());
//
//        curret_thermal_value = sensor->GetCurrentThermalValue();
//        if (curret_thermal_value == THERMAL_SENSOR_ERR) {
//            if (DEBUG_MSG) 
//                log<level::WARNING>((sensor->name + " thermal sensor fail").c_str());
//            continue;
//        }
//
//        if (curret_thermal_value > limit_value) 
//            continue;
//
//        if (!trigger) {
//            trigger = true;
//            if (DEBUG_MSG) 
//                log<level::WARNING>((stage_name + " is trigger").c_str());
//        }
//    }
//    
//    return trigger;
//}

/* All sensors below threshold */
inline bool ThermalLowerLimitStage::CheckCurrentStatus() {
    int curret_thermal_value;
    for (auto sensor_pair : sensor_vector) {
        auto sensor = sensor_pair.first;
        auto limit_value = sensor_pair.second;
        if (DEBUG_MSG) 
            log<level::INFO>(("Check sensor: " + sensor->name).c_str());

        curret_thermal_value = sensor->GetCurrentThermalValue();
        if (curret_thermal_value == THERMAL_SENSOR_ERR) {
            if (DEBUG_MSG) 
                log<level::WARNING>((sensor->name + " thermal sensor fail").c_str());
            trigger = false;
            return false;
        }

        if (curret_thermal_value > limit_value) {
            trigger = false;
            return false;
        }
    }

    trigger = true;
    if (DEBUG_MSG) 
        log<level::WARNING>((stage_name + " is trigger").c_str());

    return true;
}
}//namespace thermal_policy
