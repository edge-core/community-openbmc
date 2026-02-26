#!/bin/bash

# Determined according to the number of howmon in 'each project',
# ex: as9926-24d numbers of hwmon is 14 (hwmon0 ~ hwmon13).
hwmon_max=10

OBJECT="/xyz/openbmc_project/inventory"

function systemctl_call()
{
    action=$1
    service=$2
    if [ "$action" = "restart" ]; then
        systemctl stop $service
        systemctl start $service
    elif [ "$action" = "stop" ]; then
        systemctl stop $service
    else
        systemctl start $service
    fi
}

function system_check_service_exist()
{
    INDEX=0
    SERVICE=$(mapper get-service $OBJECT)
    while [ -z "$SERVICE" ] || [ ! "$SERVICE"!=" " ]
    do
        sleep 1
        SERVICE=$(mapper get-service $OBJECT)
        ((INDEX++))
        if [ "$retry" > 20 ]; then
            break
        fi
        echo "Retry $INDEX"

    done
    echo $SERVICE
}

function system_check_services_active()
{
    service1_state=`systemctl is-active fru-eeprom.service`
    if [ $service1_state != active ]; then
        return 0
    fi
    service2_state=`systemctl is-active psu-state-monitor.service`
    if [ $service2_state != active ]; then
        return 0
    fi
    service3_state=`systemctl is-active ec-fan-ctrl.service`
    if [ $service3_state != active ]; then
        return 0
    fi
    return 1
}

function check_bind_drv_ok() {
    ls /sys/bus/i2c/drivers/"$1"/ | grep -i "$2" > /dev/null
    if [ "$?" != "0" ]; then
        echo "Check i2c driver $1 fail"
        RET=$((RET | 1))
        return
    fi
    echo "Found $1 driver $2"
}

if [ "$1" = "bind" ]; then
    hwmon_num=`ls -l /sys/class/hwmon/ | grep i2c | wc -l`
    if [ ${hwmon_num} -lt ${hwmon_max} ]; then
        led_mode=1
        echo "Start to bind i2c driver ..."

        #enable autoprobe
        echo 1 > /sys/bus/i2c/drivers_autoprobe
        #Unbind
        echo 0-0060 > /sys/bus/i2c/drivers/ec_sys_fpga_drv/unbind 2>/dev/null
        #Bind
        echo 0-0060 > /sys/bus/i2c/drivers/ec_sys_fpga_drv/bind
        #Run service
        system_check_service_exist
        systemctl_call restart fru-eeprom.service
        systemctl_call restart psu-state-monitor.service
        systemctl_call restart ec-fan-ctrl.service

        if [ $led_mode = 1 ]; then
            system_check_services_active
            services_status=$?
            echo "BMC Services Status: $services_status"
            busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_success xyz.openbmc_project.Led.Group Asserted b false
            busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_fault xyz.openbmc_project.Led.Group Asserted b false
            echo 0 > /sys/class/leds/alarm/brightness

            if [ $services_status = 0 ]; then
                echo "Diagnostic Failed... Set Diag LED Red..."
                busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_success xyz.openbmc_project.Led.Group Asserted b false
                busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_fault xyz.openbmc_project.Led.Group Asserted b true
            else
                echo "Diagnostic Success!! Set Diag LED Green!!"
                busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_success xyz.openbmc_project.Led.Group Asserted b true
                busctl set-property xyz.openbmc_project.LED.GroupManager /xyz/openbmc_project/led/groups/bmc_booted_fault xyz.openbmc_project.Led.Group Asserted b false
            fi
        fi

#        echo `date "+%F %H:%M:%S"` `basename $0`: i2c bus started >> /run/initramfs/rw/cow/edgecore/critical_log
#        busctl call xyz.openbmc_project.Logging.IPMI /xyz/openbmc_project/Logging/IPMI \
#            xyz.openbmc_project.Logging.IPMI IpmiSelAddOem sayy "edgecore i2c bus started" 0 1 1>/dev/null
    fi

elif [ "$1" = "unbind" ]; then
    #Stop service
    systemctl_call stop fru-eeprom.service
    systemctl_call stop psu-state-monitor.service
    systemctl_call stop ec-fan-control.service
    #Unbind
    echo 0-0060 > /sys/bus/i2c/drivers/ec_sys_fpga_drv/unbind 2>/dev/null
    #disable autoprobe
    echo 0 > /sys/bus/i2c/drivers_autoprobe

    echo `date "+%F %H:%M:%S"` `basename $0`: i2c bus stop >> /run/initramfs/rw/cow/edgecore/critical_log
    busctl call xyz.openbmc_project.Logging.IPMI /xyz/openbmc_project/Logging/IPMI \
        xyz.openbmc_project.Logging.IPMI IpmiSelAddOem sayy "edgecore i2c bus stopped" 0 2 1>/dev/null

else
    echo "Help:"
    echo "------------------------------------------------------"
    echo "/usr/bin/i2c_mux72_76.sh bind    : Start i2c scan."
    echo "/usr/bin/i2c_mux72_76.sh unbind  : Stop i2c scan."
    echo "------------------------------------------------------"
fi


