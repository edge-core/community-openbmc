#pragma once

 /****************************************************************************
  * Copyright 2021 EdgeCore Corp.
  *
  * This program is free software; you can redistribute it and/or modify
  * it under the terms of the GNU General Public License as published by
  * the Free Software Foundation; either version 2 of the License, or
  * (at your option) any later version.
  *
  *  Description:
  *      This utility file is get/set thermal value by dbus.
  *
  *  First version: 2021/07/05
  *         Author: Simon Fan
  ******************************************************************************/

#include <chrono>
#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/exception.hpp>
#include <sdbusplus/server.hpp>
#include <variant>
#include "xyz/openbmc_project/Common/error.hpp"

#ifndef DEBUG_MSG
#define DEBUG_MSG      0
#endif

using namespace std::literals::chrono_literals;
using namespace phosphor::logging;
using namespace sdbusplus::xyz::openbmc_project::Common::Error;

constexpr std::chrono::microseconds EC_FAN_DBUS_TIMEOUT = 1s;
constexpr auto MAPPER_BUSNAME = "xyz.openbmc_project.ObjectMapper";
constexpr auto MAPPER_PATH = "/xyz/openbmc_project/object_mapper";
constexpr auto MAPPER_INTERFACE = "xyz.openbmc_project.ObjectMapper";
constexpr auto PROPERTY_INTERFACE = "org.freedesktop.DBus.Properties";
constexpr auto METHOD_GET = "Get";
constexpr auto METHOD_SET = "Set";

using sdbusplus::exception::SdBusError;
using Value = std::variant<bool, uint8_t, int16_t, uint16_t, int32_t, uint32_t,
                           int64_t, uint64_t, double, std::string>;

static inline std::string getService(sdbusplus::bus::bus& bus, std::string path,
                       std::string interface)
{
    auto mapper = bus.new_method_call(MAPPER_BUSNAME, MAPPER_PATH,
                                      MAPPER_INTERFACE, "GetObject");

    mapper.append(path, std::vector<std::string>({interface}));

    std::map<std::string, std::vector<std::string>> mapperResponse;
    try
    {
        auto mapperResponseMsg = bus.call(mapper);

        mapperResponseMsg.read(mapperResponse);
        if (mapperResponse.empty())
        {
            if (DEBUG_MSG) {
                log<level::ERR>("Error reading mapper response",
                                entry("PATH=%s", path.c_str()),
                                entry("INTERFACE=%s", interface.c_str()));
            }
            throw std::runtime_error("Error reading mapper response");
        }
    }
    catch (const SdBusError& e)
    {
        if (DEBUG_MSG) {
            log<level::ERR>("Error in mapper call", entry("ERROR=%s", e.what()),
                            entry("PATH=%s", path.c_str()),
                            entry("INTERFACE=%s", interface.c_str()));
        }
        throw "Get Dbus service error";
    }

    return mapperResponse.begin()->first;
}

static inline Value getProperty(sdbusplus::bus::bus& bus, const std::string& path,
                  const std::string& interface, const std::string& property,
                      std::chrono::microseconds timeout=EC_FAN_DBUS_TIMEOUT)
{
    Value value;
    std::string service;
    try {
        service = getService(bus, path, interface);
    }
    catch (...) {
        throw;
    }

    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_GET);
    method.append(interface, property);

    auto reply = bus.call(method, timeout.count());

    if (reply.is_method_error())
    {
        log<level::ERR>("Failed to get property",
                        entry("PROPERTY=%s", property.c_str()),
                        entry("PATH=%s", path.c_str()),
                        entry("INTERFACE=%s", interface.c_str()));
        elog<InternalFailure>();
    }

    reply.read(value);

    return value;
}

static inline bool getboolProperty(sdbusplus::bus::bus& bus, const std::string& path,
                  const std::string& interface, const std::string& property,
                      std::chrono::microseconds timeout=EC_FAN_DBUS_TIMEOUT)
{
    Value value;
    std::string service = getService(bus, path, interface);
    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_GET);
    method.append(interface, property);

    auto reply = bus.call(method, timeout.count());

    if (reply.is_method_error())
    {
        log<level::ERR>("Failed to get property",
                        entry("PROPERTY=%s", property.c_str()),
                        entry("PATH=%s", path.c_str()),
                        entry("INTERFACE=%s", interface.c_str()));
        elog<InternalFailure>();
    }

    reply.read(value);

    return std::get<bool>(value);
}

static inline void setProperty(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 const std::string& value)
{
    std::variant<std::string> variantValue = value;
    std::string service = getService(bus, path, interface);

    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_SET);

    method.append(interface, property, variantValue);
    bus.call_noreply(method);

    return;
}

static inline void setboolProperty(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 bool value)
{
    std::string service;
    try {
        service = getService(bus, path, interface);
    }
    catch (...) {
        throw;
    }
    std::variant<bool> variantValue = value;
    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_SET);

    method.append(interface, property, variantValue);
    bus.call_noreply(method);

    return;
}
