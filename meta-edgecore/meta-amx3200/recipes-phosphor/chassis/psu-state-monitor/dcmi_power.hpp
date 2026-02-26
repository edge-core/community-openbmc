#pragma once

#include <sdbusplus/bus.hpp>
#include <sdbusplus/server.hpp>
#include <sdeventplus/clock.hpp>
#include <sdeventplus/event.hpp>
#include <sdeventplus/utility/timer.hpp>
#include <xyz/openbmc_project/Sensor/Value/server.hpp>

#define POWER_OBJECTPATH "/xyz/openbmc_project/sensors/power/total"
#define POWER_BUSNAME "xyz.openbmc_project.Sensor.Power.Dcmi"
#define PSU_POUT_OBJPATH_FMT "/xyz/openbmc_project/sensors/power/PSU%d_PIN"
#define DBUS_PATH_BUFF_MAX   64
static constexpr auto default_interval = 10000000;
static constexpr auto default_psu_number = 2;

template <typename... T>
using ServerObject = typename sdbusplus::server::object::object<T...>;
using PowerInterface = sdbusplus::xyz::openbmc_project::Sensor::server::Value;
using PowerObject = ServerObject<PowerInterface>;

class PowerReporter : public PowerObject
{
  public:
    PowerReporter(sdbusplus::bus_t& bus, const std::string& busName,
        const std::string& objPath, bool defer, int psu_num) :
        PowerObject(bus, objPath.c_str()), _bus(std::move(bus)),
        _busName(busName), _objPath(objPath), _psu_num(psu_num),
        _event(sdeventplus::Event::get_default()),
        _timer(_event, std::bind(&PowerReporter::read, this))
    {
        _bus.request_name(_busName.c_str());
    }
    void run();
  private:
    sdbusplus::bus_t _bus;
    std::string _busName;
    std::string _objPath;
    uint64_t _interval = default_interval;
    int64_t _total_power = 0;
    int64_t _max_power = 0;
    int64_t _min_power = 0;
    int   _psu_num = default_psu_number;
    sdeventplus::Event _event;
    sdeventplus::utility::Timer<sdeventplus::ClockId::Monotonic> _timer;
    void read();
    void init();
};

void dcmi_power_dbus_updater(void);
extern int psu_present[];
