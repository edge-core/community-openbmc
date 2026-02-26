#include <phosphor-logging/elog-errors.hpp>
#include <phosphor-logging/log.hpp>
#include <sdbusplus/exception.hpp>
#include "xyz/openbmc_project/Common/error.hpp"
#include "ec_dbus_access.hpp"

using namespace phosphor::logging;
using namespace sdbusplus::xyz::openbmc_project::Common::Error;
using sdbusplus::exception::SdBusError;
using Value = std::variant<bool, uint8_t, int16_t, uint16_t, int32_t, uint32_t,
                           int64_t, uint64_t, double, std::string>;

constexpr auto MAPPER_BUSNAME = "xyz.openbmc_project.ObjectMapper";
constexpr auto MAPPER_PATH = "/xyz/openbmc_project/object_mapper";
constexpr auto MAPPER_INTERFACE = "xyz.openbmc_project.ObjectMapper";

constexpr auto PROPERTY_INTERFACE = "org.freedesktop.DBus.Properties";
constexpr auto METHOD_GET = "Get";
constexpr auto METHOD_SET = "Set";

std::string getService(sdbusplus::bus::bus& bus, std::string path,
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
            log<level::ERR>("Error reading mapper response",
                            entry("PATH=%s", path.c_str()),
                            entry("INTERFACE=%s", interface.c_str()));
            throw std::runtime_error("Error reading mapper response");
        }
    }
    catch (const SdBusError& e)
    {
        throw;
    }

    return mapperResponse.begin()->first;
}

int64_t getProperty(sdbusplus::bus::bus& bus, const std::string& path,
                  const std::string& interface, const std::string& property,
                      std::chrono::microseconds timeout)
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

    return std::get<int64_t>(value);
}

constexpr auto OBMC_SENSOR_VALUE_INTF = "xyz.openbmc_project.Sensor.Value";
constexpr auto OBMC_SENSOR_VALUE_PROP = "Value";
constexpr auto OBMC_SENSOR_SCALE_PROP = "Scale";
int get_sensor_value(sdbusplus::bus::bus& bus, const std::string path, int64_t& value)
{
    try
    {
        // Read the sensor value and scale properties
        value = getProperty(bus, path, OBMC_SENSOR_VALUE_INTF,
                                   OBMC_SENSOR_VALUE_PROP);

    }
    catch (std::exception& e)
    {
        return 1;
    }
    return 0;
}

void setProperty(sdbusplus::bus::bus& bus, const std::string& path,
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

void setboolProperty(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 bool value)
{
    std::variant<bool> variantValue = value;
    std::string service = getService(bus, path, interface);

    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_SET);

    method.append(interface, property, variantValue);
    bus.call_noreply(method);

    return;
}


void setuint64Property(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 int value)
{
    std::variant<uint64_t> variantValue = (uint64_t)value;
    std::string service = getService(bus, path, interface);

    auto method = bus.new_method_call(service.c_str(), path.c_str(),
                                      PROPERTY_INTERFACE, METHOD_SET);

    method.append(interface, property, variantValue);
    bus.call_noreply(method);

    return;
}