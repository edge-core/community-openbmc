#!/bin/sh

#
#  Copyright (C) 2019 Accton Technology Corporation
#
#Define
onie_success=0
onie_failed=1
#CPU network info
maxcount=3
#BMC update countdown time(sec)
BMC_UPDATE_TIME=300 #BMC booting: 48sec

recovery_fle="/tmp/recovery.bin"

#If command return value is not 0(means not successful), exit shell
set -e

cd $(dirname $0)
[ -r ./machine.conf ] || {
    echo "ERROR: BMC update machine.conf file is missing."
    exit 1
}
. ./machine.conf

[ -r /etc/machine.conf ] || {
    echo "ERROR: ONIE machine.conf file is missing."
    exit 1
}
. /etc/machine.conf

# for backward compatibility if running machine_rev is empty assume it
# is 0.
true ${onie_machine_rev=0}

force=no
while getopts ":f" a ; do
    case $a in
        f)
            force="yes"
            ;;
        *)
            ;;
    esac
done

check_machine_image()
{
    if [ "$onie_machine" != "$image_machine" ] ; then
        fail=yes
    fi
    if [ "$onie_machine_rev" != "$image_machine_rev" ] ; then
        fail=yes
    fi
    if [ "$onie_arch" != "$image_arch" ] ; then
        fail=yes
    fi
}

fail=

check_machine_image

if [ "$fail" = "yes" ] ; then
    echo ""
    if [ "$force" = "no" ] ; then
        echo "ERROR: Machine mismatch"
    else
        echo "WARNING: Machine mismatch"
    fi
    echo "Running machine     : $onie_arch-$onie_machine-r$onie_machine_rev"
    echo "Update Image machine: $image_arch-$image_machine-r$image_machine_rev"
    echo ""
    if [ "$force" = "no" ] ; then
        exit 1
    fi
fi

echo "BMC Firmware : Version       : $image_version"
echo "BMC Updater  : Architecture  : $image_arch"
echo "BMC Updater  : Machine       : $image_machine"
echo "BMC Updater  : Machine Rev   : $image_machine_rev"

set_cpu_ip_address()
{
    #set cpu ip
    ifconfig eth0 $1 netmask $2
    sleep 3
}
set_bmc_ip_address()
{
    ipmitool lan set 1 ipsrc static
    sleep 3
    ipmitool lan set 1 ipaddr $1
    sleep 2
    ipmitool lan set 1 netmask $2
    sleep 2
}

#network_test $cpu_ip_address $bmc_ip_address $ping_cnt
network_test()
{
    echo -e "\nDo network ping test..."
    try_count=0
    ping_bmc=""
    seq=$(($3-1))
    ping_packets_compare_string="seq="$seq
    ping_bmc_packets="ping "$2" -c "$3

    while [ "$try_count" != "$maxcount" ] && [ "$ping_bmc" != "$ping_packets_compare_string" ]; do
        try_count=$(($try_count+1))

        echo "  - Try count :" $try_count
        echo "  - Pinging "$3" packets from CPU ("$1") to BMC ("$2") ..."
        echo "  - $ping_bmc_packets"
        echo "  - Please do not interrupt this process."

        ping_bmc=`$ping_bmc_packets |grep "$ping_packets_compare_string"  | cut -d ' ' -f 5`
        sleep 2

        if [ "$ping_bmc" == "$ping_packets_compare_string" ] ; then
		    echo -e "\nPing result:"
			echo " - Ping successful."
		    ret=$onie_success
        elif [ $try_count -lt $maxcount ]; then
            echo "Unable to ping. Retrying ..."
		else
		    echo -e "\nPing result:"
        fi
    done

    if [ "$try_count" == "$maxcount" ]; then
        echo " - ERROR: Tried pinging "$try_count" times."
        echo " - ERROR: Unable to ping from CPU ("$1") to BMC ("$2")."
        echo " - ERROR: Please update ONIE to 2019.11.00.01 or later first."
        echo " - ERROR: If it does not work, please check your hardware."
        ret=$onie_failed
    fi
    #onie_failed onie_success
}

echo " #################################"
echo " #                               #"
echo " #    Recovery Flash 01          #"
echo " #                               #"
echo " #################################"
bmc_flash_id=`ipmitool raw 0x34 0x96 2>/dev/null|sed s/[[:space:]]//g`

echo " "
if [ "$bmc_flash_id" == "01" ]; then
    echo "Checking Flash ID = $bmc_flash_id. Nothing to do."
    exit 1
elif [ "$bmc_flash_id" == "02" ]; then
    echo "Checking Flash ID = $bmc_flash_id. Starting recover flash 1..."
else
    echo "Error: Get Flash ID failed, please check."
    exit 1
fi
sleep 1

# First, check usb0 interface.
# Force up usb0, "||true" means if error happened, do not exit.
ifconfig usb0 up || true 2>/dev/null
sleep 1
usb_link_status_ethtool=`ethtool usb0 || true`
usb_link_status=`echo "$usb_link_status_ethtool" |grep "Link detected:" | cut -c 17-19`   #yes

# Ping tet via usb0
cpu_ip_address="usb0"
bmc_ip_address="fe80::ff:fe00:1%usb0"
ping_cnt=10
network_test $cpu_ip_address $bmc_ip_address $ping_cnt
if [ "$ret" == "$onie_failed" ]; then
    echo "ERROR: Unable to ping from CPU to BMC via usb0 interface."
    exit 1
fi

# Start upgrading
if [ "$usb_link_status" == "yes" ] && [ "$ret" == "$onie_success" ]; then
    echo " "
    echo "Updating BMC firmware via usb0 interface ..."
    cur_dir=`pwd`
    cd ~/;[ ! -d .ssh ] && mkdir .ssh;cd $cur_dir
    cd ~/.ssh;[ -e known_hosts ] && rm -rf ~/.ssh/known_hosts;cd $cur_dir
    echo " - SSH Auth..."
    ./ssh-keyscan fe80::ff:fe00:1%usb0 > ~/.ssh/known_hosts

    echo " - Uploading image to BMC ..."
    ./sshpass -p 0penBmc scp $bmc_firmware_file root@[fe80::ff:fe00:1%usb0]:$recovery_fle
    sleep 3

    # Calculate FW md5sum,
    # and two-two cut string: ex: 123456=>12 34 56=>0x12 0x34 0x56
    fw_md5sum=`md5sum $bmc_firmware_file|awk -F " " '{print $1}'`
    oem_chk_string=" "
    index=1
    cut_index=$(($index * 2))
    while [ $cut_index -le 32 ]
    do
        onebyte_val=`echo $fw_md5sum | cut -c$(($cut_index - 1))-$cut_index`
        oem_chk_string="$oem_chk_string 0x$onebyte_val"
        index=$(($index +1))
        cut_index=$(($index * 2))
    done

    # Start to recovery flash1
    echo " "
    echo "Starting recover Flash 1..."
    ret=`ipmitool raw 0x34 0xa0 0x1 $oem_chk_string 2>/dev/null |sed s/[[:space:]]//g`
    sleep 1

    if [ "$ret" == "01" ]; then     #failed
        echo " -"
        echo " - Failed to recover BMC firmware."
        echo " -"
        exit 1
    fi
    sleep 1

    # Start to check update status:
    ret=`ipmitool raw 0x34 0xa0 0x2|sed s/[[:space:]]//g`
    while [ "$ret" == "02" -o "$ret" == "03"  ] && [ $BMC_UPDATE_TIME -ge 0 ];do
        echo -en "\r - BMC recovering, please wait ...$BMC_UPDATE_TIME sec    \r"
        ret=`ipmitool raw 0x34 0xa0 0x2|sed s/[[:space:]]//g`
        sleep 1
        BMC_UPDATE_TIME=$(($BMC_UPDATE_TIME - 1))
    done

    if [ "$ret" == "00" ] && [ $BMC_UPDATE_TIME -ge 0 ]; then
        echo -en "\r                                                       \r"
        ipmitool raw 0x34 0x98
        ipmitool mc reset cold 2>/dev/null
        sleep 2
    else
        chk_stat=`ipmitool raw 0x34 0xa0 0x2|sed s/[[:space:]]//g`
        if [ "$chk_stat" == "04" ]; then    #md5sum unmatch
            echo -en "\r - Failed to recover BMC firmware, checksum error ...   \r"
        else
            echo -en "\r - Failed to recover BMC firmware, timeout ...          \r"
        fi
        exit 1
    fi

    #After BMC reboot, check flashid=1
    while [ $BMC_UPDATE_TIME -ge 0 ]; do
        aux=`ipmitool mc info 2>/dev/null |grep Aux -A 1|grep 0x|sed s/[[:space:]]//g`

        echo -en "\r - Checking and please wait ...$BMC_UPDATE_TIME sec \r"
        if [ "$aux" != "0x98" ] && [ "$aux" != "0x99" ] && [ "$aux" != "" ]; then

            echo -en "\r                                                       \r"
            bmc_flash_id=`ipmitool raw 0x34 0x96 2>/dev/null|sed s/[[:space:]]//g`

            if [ "$bmc_flash_id" == "01" ]; then
                echo " - Succeeded to recover BMC firmware. Booting at Flash ID = $bmc_flash_id"
                sleep 2
                exit 0
            else
                echo -en "\r - Failed to recover BMC firmware. BMC is booting at Flash ID = $bmc_flash_id   \r"
                exit 1
            fi
        fi

        sleep 1
        BMC_UPDATE_TIME=$(($BMC_UPDATE_TIME - 1))

    done

    # Timeout
    echo " - Failed to recover BMC firmware."
    exit 1
fi
