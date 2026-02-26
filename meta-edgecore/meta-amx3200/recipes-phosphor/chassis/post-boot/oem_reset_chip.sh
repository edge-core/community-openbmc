#!/bin/sh

usage()
{
    echo usage: oem_reset_chip.sh warm_reset_mac/cold_psu/cycle_otp.
    exit 1
}

if [ $1 != "warm_reset_mac" ] &&
   [ $1 != "cold_psu" ] &&
   [ $1 != "cycle_otp" ]; then
    usage
fi

/usr/bin/control_dev_power.sh $1
