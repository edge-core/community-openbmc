#pragma once

#include <map>
#include <phosphor-logging/log.hpp>

using namespace phosphor::logging;

enum class Stage {
    RECOVERY = -1,
    RECOVERY_PENDING = 0,
    SHUTDOWN,
    ALARM,
    WARNING,
    TEMP_NORMAL,
    FAN_ISSUE,
    FAN_NO_ISSUE,
    NORMAL,
};

template <Stage T1, level T2>
class LoggingStageMsg
{
    private:
        std::map<Stage, std::string> GetStageMsg = {
            {Stage::RECOVERY,          "(Recovery stage) "},
            {Stage::RECOVERY_PENDING,  "(Recovery Pending stage) "},
            {Stage::SHUTDOWN,          "(Shutdown stage) "},
            {Stage::ALARM,             "(Alarm stage) "},
            {Stage::WARNING,           "(Warning stage) "},
            {Stage::TEMP_NORMAL,       "(Temp normal) "},
            {Stage::FAN_ISSUE,         "(Fan issue) "},
            {Stage::FAN_NO_ISSUE,      "(Fan normal) "},
            {Stage::NORMAL,            "(Normal stage) "},
        };

    public:
        LoggingStageMsg(std::string&& str) {
            log<T2>((GetStageMsg[T1] + str).c_str());
        }
};