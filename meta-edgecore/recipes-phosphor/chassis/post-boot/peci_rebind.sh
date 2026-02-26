#!/bin/bash

if [ $# -lt 1 ]; then
    echo $0 [bind/unbind/rebind]
    exit
fi

action=$1

if [ $action = bind ]; then
    echo 1e78b000.peci-bus > /sys/bus/platform/drivers/peci_aspeed/bind
elif [ $action = unbind ]; then
    echo 1e78b000.peci-bus > /sys/bus/platform/drivers/peci_aspeed/unbind
elif [ $action = rebind ]; then
    echo 1e78b000.peci-bus > /sys/bus/platform/drivers/peci_aspeed/unbind
    sleep 1
    echo 1e78b000.peci-bus > /sys/bus/platform/drivers/peci_aspeed/bind
else
    echo $0 [bind/unbind/rebind]
    exit
fi
