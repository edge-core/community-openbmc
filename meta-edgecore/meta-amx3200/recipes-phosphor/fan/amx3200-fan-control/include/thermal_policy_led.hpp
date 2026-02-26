#pragma once

#include <string>
#include <vector>
#include "dbus_access.hpp"

#ifndef DEBUG_MSG
#define DEBUG_MSG      0
#endif
#define DBUS_LED_GROUP_PATH           "/xyz/openbmc_project/led/groups/"
#define DBUS_LED_GROUP_INTERFACE      "xyz.openbmc_project.Led.Group"
#define DBUS_LED_GROUP_PROPERTY       "Asserted"

namespace thermal_policy
{
class LedCtrlGroup
{
    private:
        std::string group_name;
        std::string current_assert;
        std::vector<std::string> led_group;
        void AssertedLed(std::string, bool);
        bool GetAssertedLed(std::string);

    public:
        LedCtrlGroup(std::string&& s): group_name(s) {}
        void AddLedAssertedInGroup(std::string&&);
        void InitialAllLed();
        void LedTurnOn(std::string&&);
        void DebugGetAllLedAsserted();
        bool CheckCurrentAssertedLed(std::string&&);
};

inline void LedCtrlGroup::AssertedLed(std::string led_assert_name, bool asserted) {
    auto bus = sdbusplus::bus::new_default();
    std::string dbus_path = DBUS_LED_GROUP_PATH + led_assert_name;
    try {
        setboolProperty(bus, dbus_path, DBUS_LED_GROUP_INTERFACE, DBUS_LED_GROUP_PROPERTY, asserted);
    }
    catch (...) {
        log<level::ERR>((led_assert_name + " : Error, set led asserted").c_str());
        throw;
    }

    if (DEBUG_MSG) 
        log<level::INFO>((led_assert_name + " : set asserted " + std::to_string(asserted)).c_str());
}

inline bool LedCtrlGroup::GetAssertedLed(std::string led_assert_name) {
    bool asseted;
    auto bus = sdbusplus::bus::new_default();
    std::string dbus_path = DBUS_LED_GROUP_PATH + led_assert_name;
    try {
        asseted = std::get<bool>(getProperty(bus, dbus_path, DBUS_LED_GROUP_INTERFACE, DBUS_LED_GROUP_PROPERTY));
    }
    catch (...) {
        log<level::ERR>((led_assert_name + " : Error, get led asserted").c_str());
        throw;
    }

    return asseted;
}

inline void LedCtrlGroup::AddLedAssertedInGroup(std::string&& led_assert_name) {
    if (DEBUG_MSG) 
        log<level::INFO>((group_name + " add led: " + led_assert_name).c_str());
    
    led_group.push_back(std::move(led_assert_name));
    return;
}

inline void LedCtrlGroup::InitialAllLed() {
    for (auto led_assert_name : led_group) {
        try {
            AssertedLed(led_assert_name, false);
        }
        catch (...) {
            log<level::ERR>((led_assert_name + " : Error, initialize").c_str());
            continue;;
        }
    }
    current_assert = "";
}

inline void LedCtrlGroup::LedTurnOn(std::string&& led_assert_name) {
    if (current_assert == led_assert_name)
        return;

    if (std::find(led_group.begin(), led_group.end(), led_assert_name) == led_group.end()) {
        log<level::ERR>((led_assert_name + " : Error, search in led group").c_str());
        return;
    }

    InitialAllLed();
    
    try {
        AssertedLed(led_assert_name, true);
        current_assert = led_assert_name;
    }
    catch (...) {
        log<level::ERR>((led_assert_name + " : Error, led turn on").c_str());
    }
}

inline void LedCtrlGroup::DebugGetAllLedAsserted() {
    bool asseted;
    for (auto led_assert_name : led_group) {
        try {
            asseted = GetAssertedLed(led_assert_name);
        }
        catch (...) {
            log<level::ERR>((led_assert_name + " : Error, debug get asserted").c_str());
            continue;
        }
        log<level::INFO>((led_assert_name + " : get led asseted  " + std::to_string(asseted)).c_str());
    }
}

inline bool LedCtrlGroup::CheckCurrentAssertedLed(std::string&& assert_led) {
    return (assert_led == current_assert) ? true : false;
}
}//namespace thermal_policy
