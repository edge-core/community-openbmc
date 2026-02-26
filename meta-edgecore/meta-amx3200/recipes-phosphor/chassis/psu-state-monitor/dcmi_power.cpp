#include <iostream>
#include "dcmi_power.hpp"
#include "ec_dbus_access.hpp"
#include <phosphor-logging/elog-errors.hpp>

void PowerReporter::init()
{
    _interval = default_interval;
    _total_power = 0;
    _max_power = 0;
    _min_power = 0;
    //scale(-6);
    unit(Unit::Watts);
}

void PowerReporter::run()
{
    init();
    std::function<void()> callback(std::bind(&PowerReporter::read, this));
    try
    {
        _timer.restart(std::chrono::microseconds(_interval));
        _bus.attach_event(_event.get(), SD_EVENT_PRIORITY_IMPORTANT);
        _event.loop();
    }
    catch (const std::exception& e)
    {
        std::cout << "Error in total power polling, ERROR=" << e.what() << "\n";
        throw;
    }
}

void PowerReporter::read()
{
    char propS[DBUS_PATH_BUFF_MAX];
    int dataIdx = 0;
    int ret = 0;
    int64_t psu_pout = 0, pout_total = 0;
    for( dataIdx = 0; dataIdx < _psu_num; dataIdx++ ){
        if( !psu_present[dataIdx] ){
            continue;
        }
	sprintf(propS, PSU_POUT_OBJPATH_FMT, dataIdx);
        ret = get_sensor_value(_bus, propS, psu_pout);
        if( ret ){
            continue;
        }
        pout_total += psu_pout;
    }

    _total_power = pout_total;
    value(pout_total);
    if( pout_total > _max_power ){
        _max_power = pout_total;
        maxValue(pout_total);
    }
    if( !_min_power || (pout_total < _min_power) ){
        _min_power = pout_total;
        minValue(pout_total);
    }
}

void dcmi_power_dbus_updater(void)
{
    auto bus = sdbusplus::bus::new_default();

    std::string powerObject = POWER_OBJECTPATH;
    std::string powerDbus = POWER_BUSNAME;

    sdbusplus::server::manager::manager(bus, powerObject.c_str());
    PowerReporter reporter(bus, powerDbus, powerObject, true, default_psu_number);
    reporter.emit_object_added();

    reporter.run();
}
