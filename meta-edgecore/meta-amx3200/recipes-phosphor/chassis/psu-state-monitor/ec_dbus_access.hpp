#include <chrono>

using namespace std::literals::chrono_literals;
constexpr std::chrono::microseconds EC_FAN_DBUS_TIMEOUT = 5s;
using Value = std::variant<bool, uint8_t, int16_t, uint16_t, int32_t, uint32_t,
                           int64_t, uint64_t, double, std::string>;

int64_t getProperty(sdbusplus::bus::bus& bus, const std::string& path,
                  const std::string& interface, const std::string& property,
                      std::chrono::microseconds timeout = EC_FAN_DBUS_TIMEOUT);
int get_sensor_value(sdbusplus::bus::bus& bus, const std::string path, int64_t& value);

void setProperty(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 const std::string& value);
void setboolProperty(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 bool value);
void setuint64Property(sdbusplus::bus::bus& bus, const std::string& path,
                 const std::string& interface, const std::string& property,
                 int value);