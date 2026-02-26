#!/bin/sh

fpgaDevAddr="0-0060"
psu1DevAddr="25-0058"
psu2DevAddr="25-0059"
optTempSensor="27-004d"
logCriticalDataFile="/run/initramfs/rw/cow/edgecore/critical_log"

function stop_service_and_umount_device_then_reset()
{
    file="/run/initramfs/shutdown"
    hwmIdx=$1
    action=$2
    value=$3

    if [ $# -ge 4 ]; then
       secHwmIdx=$4
    fi

    sed -i '93i elif test "$1" = halt' "$file"
    sed -i '94i then' "$file"
    sed -i "95i     echo $value > /sys/class/hwmon/$hwmIdx/$action" "$file"
    sed -i "96i     cat /sys/class/hwmon/$hwmIdx/temp1_input" "$file"
    if [ $# -ge 4 ]; then
        sed -i "97i     echo $value > /sys/class/hwmon/$secHwmIdx/$action" "$file"
        sed -i "98i     cat /sys/class/hwmon/$secHwmIdx/temp1_input" "$file"
    fi

    halt
}

function getWorkPsuHwmIdx()
{
    psuPwrGd=$(cat /sys/bus/i2c/devices/$fpgaDevAddr/hwmon/$fpgaIdx/psu1_power_good)
    if [ $psuPwrGd -eq 1 ]; then
        psuidx=`ls /sys/bus/i2c/devices/$psu1DevAddr/hwmon/ 2>/dev/null`
        echo $psuidx
    else
        psuidx=`ls /sys/bus/i2c/devices/$psu2DevAddr/hwmon/ 2>/dev/null`
        echo $psuidx
    fi
}

function checkBothPsuPwrGd()
{
    psu1PwrGd=$(cat /sys/bus/i2c/devices/$fpgaDevAddr/hwmon/$fpgaIdx/psu1_power_good)
    psu2PwrGd=$(cat /sys/bus/i2c/devices/$fpgaDevAddr/hwmon/$fpgaIdx/psu2_power_good)
    if [ $psu1PwrGd -eq 1 ] &&
       [ $psu2PwrGd -eq 1 ]; then
        psuidx=`ls /sys/bus/i2c/devices/$psu2DevAddr/hwmon/ 2>/dev/null`
        echo $psuidx
    else
        echo "no"
    fi
}

function do_cycle_otp()
{
    tempHwmIdx=`ls /sys/bus/i2c/devices/$optTempSensor/hwmon/ 2>/dev/null`

    otp_idx=0
    # run infinitely until 0x4D(ambient temperature) lower than 40 degree.
    while true
    do
        if [ ! -z "$tempHwmIdx" ]; then
            # check temperature every 5 seconds.
            otp_temp=`cat /sys/class/hwmon/$tempHwmIdx/temp1_input`
            idx_mod4=`expr $otp_idx % 4`
            if [ $idx_mod4 -eq 0 ] &&
               [ $otp_idx -lt 60 ]; then
                echo `date "+%F %H:%M:%S"` otp temp 0x4D=$otp_temp >> $logCriticalDataFile
            fi
            # Based on HW spec. wait at least 60 secs, temperature lower than 40 degree, go to next step.
            if [ $otp_idx -ge 12 ] &&
               [ $otp_temp -lt 40000 ]; then
                break
            fi
        fi

        sleep 5
        otp_idx=`expr $otp_idx + 1`
    done
}

function show_usage()
{
    echo usage: $1 [warm_reset_mac/cold_psu/warm_cpu/cycle_otp]
    exit 1
}

if [ $# -lt 1 ]; then
    show_usage $0
fi

fpgaIdx=`ls /sys/bus/i2c/devices/$fpgaDevAddr/hwmon/ 2>/dev/null`
if [ -z "$fpgaIdx" ]; then
    echo FPGA driver is not loaded!
    exit 1
fi

if [ $1 = "warm_reset_mac" ]; then
    echo 0 > /sys/class/hwmon/$fpgaIdx/warm_reset_mac
    sleep 2
    echo 1 > /sys/class/hwmon/$fpgaIdx/warm_reset_mac
elif [ $1 = "cold_psu" ]; then
    sleep 60
    work_psu_idx=$(getWorkPsuHwmIdx)
    alt_psu_idx=$(checkBothPsuPwrGd)
    if [ $alt_psu_idx = "no" ]; then
        stop_service_and_umount_device_then_reset $work_psu_idx mainboard_stb_reset 1;
    else
        stop_service_and_umount_device_then_reset $work_psu_idx mainboard_stb_reset 1 $alt_psu_idx;
    fi
elif [ $1 = "warm_cpu" ]; then
    echo 0 > /sys/class/hwmon/$fpgaIdx/reset_manu
    sleep 2
    echo 1 > /sys/class/hwmon/$fpgaIdx/reset_manu
elif [ $1 = "cycle_otp" ]; then
    echo `date "+%F %H:%M:%S"` do cycle otp actions >> $logCriticalDataFile

    echo 0 > /sys/class/hwmon/$fpgaIdx/reset_manu
    sleep 1
    echo 0 > /sys/class/hwmon/$fpgaIdx/warm_reset_mac
    sleep 1
    do_cycle_otp;

    echo `date "+%F %H:%M:%S"` finish cycle otp actions >> $logCriticalDataFile

    work_psu_idx=$(getWorkPsuHwmIdx)
    alt_psu_idx=$(checkBothPsuPwrGd)
    if [ $alt_psu_idx = "no" ]; then
        stop_service_and_umount_device_then_reset $work_psu_idx mainboard_stb_reset 1;
    else
        stop_service_and_umount_device_then_reset $work_psu_idx mainboard_stb_reset 1 $alt_psu_idx;
    fi
else
    show_usage $0
fi
