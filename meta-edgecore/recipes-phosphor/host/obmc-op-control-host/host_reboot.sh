if [ -f /run/openbmc/warm_reset ]; then
    rm -f /run/openbmc/warm_reset
    echo Start warm_reset
    /usr/bin/control_dev_power.sh warm_cpu
elif [ -f /run/openbmc/cold_start_system ]; then
    rm -f /run/openbmc/cold_start_system
    echo Start cold_start_system
    /usr/bin/control_dev_power.sh cold_system
elif [ -f /run/openbmc/cold_start_cpu ]; then
    rm -f /run/openbmc/cold_start_cpu
    echo Start cold_start_cpu
    /usr/bin/control_dev_power.sh cold_cpu
else
    echo Start warm_start_cpu
    /usr/bin/control_dev_power.sh warm_cpu
fi
