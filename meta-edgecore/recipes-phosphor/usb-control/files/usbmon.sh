#!/bin/bash
#
# Copyright 2014-present Facebook. All Rights Reserved.
#
# This program file is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the
# Free Software Foundation; version 2 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
# FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
# for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program in a file named COPYING; if not, write to the
# Free Software Foundation, Inc.,
# 51 Franklin Street, Fifth Floor,
# Boston, MA 02110-1301 USA
#

# For g-ether interface, if the remote side brings down the interface, BMC side
# still treats it as up. In this case, all packets through usb0 (i.e. NDP) will
# be queued in the kernel for this interface. Ether interface has the default
# TX queue length as 1000, which means there could be up to 1000 package queued
# in kernel for that. In our case, kmalloc-192 is exhausted when 298 packets
# are queued.
# To solve this issue, we change the TX queue length for usb0 to 64 to avoid
# memory exhaust.

# USB-A Ethernet
ASPEED_USB_VHUB="/sys/bus/platform/devices/1e6a0000.usb-vhub"
USBA_ETH_UDC="/sys/kernel/config/usb_gadget/netusbA/UDC"
#USB0_ETH_UDC="/sys/kernel/config/usb_gadget/usbeth0/UDC"

# USB-B Ethernet
ASPEED_USB_UDC="/sys/bus/platform/devices/1e6a2000.usb"
USBB_ETH_UDC="/sys/kernel/config/usb_gadget/netusbB/UDC"

USB_TTY="/dev/ttyGS0"
PIDFILE=/run/usbmon.pid

check_duplicate_process() {
    if [ -f $PIDFILE ]; then
        echo >&2 "Another process is running..."
        exit 255
    fi

    touch $PIDFILE
    # Check lock file is created or not
    if [ ! -f $PIDFILE ]; then
        echo >&2 "Cannot create lock file!"
        exit 255
    fi
    echo $$ > $PIDFILE
}

do_add_usb_devices() {
    if [ -d "${ASPEED_USB_VHUB}" ]; then
        RETRY_CNT=10
        # Initial USB-A Interface
        while [ ! -s "${USBA_ETH_UDC}" ] && [ ${RETRY_CNT} != 0 ]
        do
            #usb-ctrl ecm usbeth0 off 2&> /dev/null
            usbA-net.sh stop 2&> /dev/null
            sleep 0.5
            #usb-ctrl ecm usbeth0 on 02:00:00:00:00:01 02:00:00:00:00:02
            usbA-net.sh
            sleep 0.5
            RETRY_CNT=$((RETRY_CNT-1))
        done
    fi
    
    if [ -d "${ASPEED_USB_UDC}" ]; then
        RETRY_CNT=10
        # Initial USB-B Interface
        while [ ! -s "${USBB_ETH_UDC}" ] && [ ${RETRY_CNT} != 0 ]
        do
            usbB-net.sh stop 2&> /dev/null
            sleep 0.5
            usbB-net.sh
            sleep 0.5
            RETRY_CNT=$((RETRY_CNT-1))
        done
    fi

    #RETRY_CNT=10
    ## Initial ttyGS0 interface
    #while [ ! -c "${USB_TTY}" ] && [ ${RETRY_CNT} != 0 ]
    #do
    #    usb-ctrl acm ttyGS0 off 2&> /dev/null
    #    sleep 0.5
    #    usb-ctrl acm ttyGS0 on
    #    sleep 0.5
    #    RETRY_CNT=$((RETRY_CNT-1))
    #done
}

ACTION=$1
case "$ACTION" in
  start)
    do_add_usb_devices
    ;;
  stop)
    #usb-ctrl ecm usbeth0 off
    usbA-net.sh stop
    usbB-net.sh stop
    #usb-ctrl acm ttyGS0 off
    exit 0
    ;;
  *)
    N=${0##*/}
    N=${N#[SK]??}
    echo "Usage: $N {start|stop}" >&2
    exit 1
    ;;
esac

ifconfig usb0 txqueuelen 64
#while true; do
#    getty ttyGS0 115200
#    sleep 1
#done

exit 0
