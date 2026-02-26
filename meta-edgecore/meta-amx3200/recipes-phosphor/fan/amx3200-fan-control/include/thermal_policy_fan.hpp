#pragma once

#include <string>
#include <vector>
#include <fstream>
#include <dirent.h>
#include "dbus_access.hpp"

#ifndef DEBUG_MSG
#define DEBUG_MSG      0
#endif
#define SYS_I2C_DEV_PATH_FMT	"/sys/bus/i2c/devices/"

namespace thermal_policy
{
static inline std::string GetSysHwmonPath(std::string&& sys_i2c_path)
{
    std::string path = SYS_I2C_DEV_PATH_FMT + sys_i2c_path + "/hwmon/";
    std::string hwmon_idx_path;
    DIR  *dirPtr;

    dirent* dir;
    dirPtr = opendir(path.c_str());
    if (dirPtr == nullptr) {
        return "";
    }

    while ((dir = readdir(dirPtr)) != NULL){
        if(strstr(dir->d_name, "hwmon")) {
            hwmon_idx_path = dir->d_name;
            closedir(dirPtr);
            return path + hwmon_idx_path;
        }
    }
    closedir(dirPtr);
    return "";
}

class FanCtrlComponent
{
    private:
        std::string sys_i2c_path;
        std::string hwmon_path;
        void CheckHwmonPath();

    public:
        std::string name;
        std::string present_name;
        FanCtrlComponent(std::string&&, std::string&&);
        FanCtrlComponent(std::string&&, std::string&&, std::string&&);
        std::string GetHwmonPath();
        int GetFanPresent();
        int GetFanPGD();
        int GetFanSpeed();
        int GetFanPWM();
        void SetFanPWM(int);
};


inline FanCtrlComponent::FanCtrlComponent(std::string&& s, std::string&& s1): name(s), sys_i2c_path(s1) {
    present_name = name;
    hwmon_path = GetSysHwmonPath(std::move(sys_i2c_path));
}

inline FanCtrlComponent::FanCtrlComponent(std::string&& s, std::string&& s1, std::string&& s2): name(s), present_name(s1),sys_i2c_path(s2) {
    hwmon_path = GetSysHwmonPath(std::move(sys_i2c_path));
}

inline void FanCtrlComponent::CheckHwmonPath() {
    if (hwmon_path.empty()) {
        log<level::ERR>((name + " : Get hwmon path fail in " + SYS_I2C_DEV_PATH_FMT + sys_i2c_path).c_str());
        throw std::runtime_error("Hwmon path is empty");
    }
}

inline std::string FanCtrlComponent::GetHwmonPath() {
    CheckHwmonPath();
    return hwmon_path;
}

inline int FanCtrlComponent::GetFanPresent() {
    CheckHwmonPath();
    std::string fan_present_path = hwmon_path + "/" + present_name + "_Presence";
    std::string fan_present;
    std::ifstream file_in(fan_present_path.c_str());
    if(!file_in.is_open()) {
        log<level::ERR>((fan_present_path + " : Get i2c fan present fail").c_str());
        throw std::runtime_error("Error open file");
    }
    file_in >> fan_present;
    file_in.close();
    if (fan_present.empty()) {
        log<level::ERR>((present_name + "_Presence" + " : Get i2c fan present data empty").c_str());
        throw std::runtime_error("Error get empty data");
    }
    return std::stoi(fan_present);
}

inline int FanCtrlComponent::GetFanPGD() {
    CheckHwmonPath();
    std::string fan_pgd_path = hwmon_path + "/" + present_name + "_pgd";
    std::string fan_pgd;
    std::ifstream file_in(fan_pgd_path.c_str());
    if(!file_in.is_open()) {
        log<level::ERR>((fan_pgd_path + " : Get i2c fan pgd fail").c_str());
        throw std::runtime_error("Error open file");
    }
    file_in >> fan_pgd;
    file_in.close();
    if (fan_pgd.empty()) {
        log<level::ERR>((present_name + "_pgd" + " : Get i2c fan pgd data empty").c_str());
        throw std::runtime_error("Error get empty data");
    }
    return std::stoi(fan_pgd);
}  

inline int FanCtrlComponent::GetFanSpeed() {
    CheckHwmonPath();
    std::string fan_speed_path = hwmon_path + "/" + name + "_input";
    std::string fan_speed;
    std::ifstream file_in(fan_speed_path.c_str());
    if(!file_in.is_open()) {
        log<level::ERR>((fan_speed_path + " : Get i2c fan speed fail").c_str());
        throw std::runtime_error("Error open file");
    }
    file_in >> fan_speed;
    file_in.close();
    if (fan_speed.empty()) {
        log<level::ERR>((name + "_input" + " : Get i2c fan speed data empty").c_str());
        throw std::runtime_error("Error get empty data");
    }
    return std::stoi(fan_speed);
}

inline int FanCtrlComponent::GetFanPWM() {
    CheckHwmonPath();
    std::string fan_pwm_path = hwmon_path + "/" + name + "_pwm_reg";
    std::string fan_pwm;
    std::ifstream file_in(fan_pwm_path.c_str());
    if(!file_in.is_open()) {
        if (DEBUG_MSG)
            log<level::ERR>((fan_pwm_path + " : Get i2c fan pwm fail").c_str());
        throw std::runtime_error("Error open file");
    }
    file_in >> fan_pwm;
    file_in.close();
    if (fan_pwm.empty()) {
        if (DEBUG_MSG)
            log<level::ERR>((name + "_pwm" + " : Get i2c fan pwm data empty").c_str());
        throw std::runtime_error("Error get empty data");
    }
    return std::stoi(fan_pwm);
}

inline void FanCtrlComponent::SetFanPWM(int fan_pwm) {
    CheckHwmonPath();
    std::string fan_pwm_path = hwmon_path + "/" + name + "_pwm_reg";
    std::ofstream file_out(fan_pwm_path.c_str());

    if (fan_pwm < 0) {
        log<level::ERR>((name + "_pwm" + " : Error, Set i2c fan pwm data must larger then 0").c_str());
        throw std::runtime_error("Error set invalid data");
    }

    if(!file_out.is_open()) {
        log<level::ERR>((fan_pwm_path + " : Set i2c fan pwm fail").c_str());
        throw std::runtime_error("Error open file");
    }
    file_out << fan_pwm;
    file_out.close();

    return;
} 


class FanCtrlGroup
{
    private:
        std::vector<FanCtrlComponent> fan_group;

    public:
        std::string group_name;
        int current_group_pwm = 0;
        FanCtrlGroup(std::string&& s): group_name(s) {}
        void AddFanCompInGroup(FanCtrlComponent&);
        bool CheckAllFanFeatures(int, int);
        bool CheckAllFanPresent();
        bool CheckAllFanPGD();
        bool CheckAllFanSpeed(int);
        bool CheckAllFanPWM(int);
        void GetFanGroupPresent();
        void GetFanGroupPGD();
        void GetFanGroupSpeed();
        void GetFanGroupPWM();
        void SetFanGroupPWM(int);
        void UpdateFanCurrentPWM();
};

inline void FanCtrlGroup::AddFanCompInGroup(FanCtrlComponent& fan_comp) {
    if (DEBUG_MSG) 
        log<level::INFO>((group_name + " add fan: " + fan_comp.name).c_str());
        
    fan_group.push_back(std::move(fan_comp));

    return;
}

inline bool FanCtrlGroup::CheckAllFanFeatures(int check_speed, int check_pwm) {
    int fan_present = -1, fan_pgd = -1, fan_speed = -1, fan_pwm = -1;
    for(auto fan_comp : fan_group) {
        try {
            fan_present = fan_comp.GetFanPresent();
            fan_pgd = fan_comp.GetFanPGD();
            fan_speed = fan_comp.GetFanSpeed();
            fan_pwm = fan_comp.GetFanPWM();
        }
        catch (...) {
            return false;
        }
        if (DEBUG_MSG) {
            log<level::INFO>((fan_comp.name + " : get fan present  " + std::to_string(fan_present)).c_str());
            log<level::INFO>((fan_comp.name + " : get fan PGD  " + std::to_string(fan_pgd)).c_str());
            log<level::INFO>((fan_comp.name + " : get fan speed  " + std::to_string(fan_speed)).c_str());
            log<level::INFO>((fan_comp.name + " : get fan PWM  " + std::to_string(fan_pwm)).c_str());
        }

        if (fan_present != 0) {
            log<level::ERR>((fan_comp.name + " : Get i2c fan present " + std::to_string(fan_present) +  " not 0").c_str());
            return false;
        }

        if (fan_pgd != 1) {
            log<level::ERR>((fan_comp.name + " : Get i2c fan PDG " + std::to_string(fan_pgd) +  " not 1").c_str());
            return false;
        }

        if (fan_speed < check_speed) {
            log<level::ERR>((fan_comp.name + " : Get i2c fan speed " + std::to_string(fan_speed) +  " lower than default " + std::to_string(check_speed)).c_str());
            return false;
        }

        if (fan_pwm != check_pwm) {
            log<level::ERR>((fan_comp.name + " : Get i2c fan pwm " + std::to_string(fan_pwm) +  " not match " + std::to_string(check_pwm)).c_str());
            return false;
        }

    }
    return true;
}

inline bool FanCtrlGroup::CheckAllFanPresent() {
    int fan_present = -1;
    for(auto fan_comp : fan_group) {
        try {
            fan_present = fan_comp.GetFanPresent();
        }
        catch (...) {
            return false;
        }
        if (DEBUG_MSG)
            log<level::INFO>((fan_comp.name + " : get fan present  " + std::to_string(fan_present)).c_str());
        
        if (fan_present != 1) {
            if(DEBUG_MSG)
                log<level::ERR>((fan_comp.name + " : Get i2c fan present " + std::to_string(fan_present) +  " not 0").c_str());
            return false;
        }
    }
    return true;
}

inline bool FanCtrlGroup::CheckAllFanPGD() {
    int fan_pgd = -1;
    for(auto fan_comp : fan_group) {
        try {
            fan_pgd = fan_comp.GetFanPGD();
        }
        catch (...) {
            return false;
        }
        if (DEBUG_MSG)
            log<level::INFO>((fan_comp.name + " : get fan PGD  " + std::to_string(fan_pgd)).c_str());
        
        if (fan_pgd != 1) {
            if(DEBUG_MSG)
                log<level::ERR>((fan_comp.name + " : Get i2c fan PDG " + std::to_string(fan_pgd) +  " not 1").c_str());
            return false;
        }
    }
    return true;
}

inline bool FanCtrlGroup::CheckAllFanSpeed(int check_speed) {
    int fan_speed = -1;
    for(auto fan_comp : fan_group) {
        try {
            fan_speed = fan_comp.GetFanSpeed();
        }
        catch (...) {
            return false;
        }
        if (DEBUG_MSG)
            log<level::INFO>((fan_comp.name + " : get fan speed  " + std::to_string(fan_speed)).c_str());
        
        if (fan_speed < check_speed) {
            if(DEBUG_MSG)
                log<level::ERR>((fan_comp.name + " : Get i2c fan speed " + std::to_string(fan_speed) +  " lower than default " + std::to_string(check_speed)).c_str());
            return false;
        }

    }
    return true;
}

inline bool FanCtrlGroup::CheckAllFanPWM(int check_pwm) {
    int fan_pwm = -1;
    for(auto fan_comp : fan_group) {
        try {
            fan_pwm = fan_comp.GetFanPWM();
        }
        catch (...) {
            return false;
        }
        if (DEBUG_MSG)
            log<level::INFO>((fan_comp.name + " : get fan PWM  " + std::to_string(fan_pwm)).c_str());
        
        if (fan_pwm != check_pwm) {
            if(DEBUG_MSG)
                log<level::ERR>((fan_comp.name + " : Get i2c fan pwm " + std::to_string(fan_pwm) +  " not match " + std::to_string(check_pwm)).c_str());
            return false;
        }
    }
    return true;
}

inline void FanCtrlGroup::GetFanGroupPresent() {
    int fan_present;
    for(auto fan_comp : fan_group) {
        try {
            fan_present = fan_comp.GetFanPresent();
        }
        catch (...) {
            continue;
        }
        log<level::INFO>((fan_comp.name + " : get fan present  " + std::to_string(fan_present)).c_str());
    }
}

inline void FanCtrlGroup::GetFanGroupPGD() {
    int fan_pgd;
    for(auto fan_comp : fan_group) {
        try {
            fan_pgd = fan_comp.GetFanPGD();
        }
        catch (...) {
            continue;
        }
        log<level::INFO>((fan_comp.name + " : get fan PGD  " + std::to_string(fan_pgd)).c_str());
    }
}

inline void FanCtrlGroup::GetFanGroupSpeed() {
    int fan_speed;
    for(auto fan_comp : fan_group) {
        try {
            fan_speed = fan_comp.GetFanSpeed();
        }
        catch (...) {
            continue;
        }
        log<level::INFO>((fan_comp.name + " : get fan speed  " + std::to_string(fan_speed)).c_str());
    }
}

inline void FanCtrlGroup::GetFanGroupPWM() {
    int fan_pwm;
    for(auto fan_comp : fan_group) {
        try {
            fan_pwm = fan_comp.GetFanPWM();
        }
        catch (...) {
            continue;
        }
        log<level::INFO>((fan_comp.name + " : get fan PWM  " + std::to_string(fan_pwm)).c_str());
    }
}

inline void FanCtrlGroup::SetFanGroupPWM(int fan_pwm) {
    for(auto fan_comp : fan_group) {
        try {
            fan_comp.SetFanPWM(fan_pwm);
        }
        catch (...) {
            continue;
        }
    }
    current_group_pwm = fan_pwm;
}

inline void FanCtrlGroup::UpdateFanCurrentPWM() {
    int tmp_pwm;
    int pwm = 100;
    for(auto fan_comp : fan_group) {
        try {
            tmp_pwm = fan_comp.GetFanPWM();
            pwm = pwm > tmp_pwm ? tmp_pwm : pwm;
        }
        catch (...) {
            pwm = 0;
            continue;
        }
    }
    current_group_pwm = pwm;
}

}//namespace thermal_policy