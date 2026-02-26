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
BMC_UPDATE_TIME=300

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
            echo " - Unable to ping. Retrying ..."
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

loading()
{
    seconds_left=$1
    while [ $seconds_left -gt 0 ]
    do
        echo -n "."
        sleep 1
        seconds_left=$(($seconds_left - 1))
    done
}

check_bmc_version()
{
    mc_info_firmware_revision=`ipmitool mc info 2>/dev/null |grep "Firmware Revision"|awk -F ":" '{print $2}' ||true`
    if [ "$mc_info_firmware_revision" == "" ]; then
        bmc_version="none"
    else
        ver1=`echo $mc_info_firmware_revision|awk -F "." '{print $1}'|sed -r 's/0*([0-9])/\1/'`
        ver2=`echo $mc_info_firmware_revision|awk -F "." '{print $2}'|sed -r 's/0*([0-9])/\1/'`
        ver3=`ipmitool mc info 2>/dev/null |grep Aux -A 1|grep 0x`
        if [ "$ver3" == "" ]; then
            bmc_version="none"
        else
            bmc_version=`printf '%02x.%02x.%02xh' $ver1 $ver2 $ver3`
        fi
    fi
}

countdown()
{
    seconds_left=$1
    wait_time=60
    wait_time_count=0

    while [ $seconds_left -ge 0 ];do
        #start countdown
        echo -en "\r - BMC upgrading, please wait $seconds_left sec  \r"

        if [ $wait_time -eq $wait_time_count ]; then

            check_bmc_version #get bmc_version via ipmitool
            new_bmc_version=$bmc_version
            if [ "$new_bmc_version" != "none" ]; then
                if [ "$new_bmc_version" == "$old_bmc_version" ]; then
                    echo -en "\r - Failed to update BMC firmware, current version=$old_bmc_version, image version=$image_version.\n"
                    sleep 1
                    exit 1
                elif [ "$new_bmc_version" == "$image_version" ]; then
                    echo -en "\r - Succeeded to update BMC firmware.                      \n"
                    sleep 3
                    break
                else
                    # Unknown version
                    wait_time=10
                    if [ $seconds_left -lt $wait_time ]; then
                        wait_time=1
                    fi
                fi
            fi

            wait_time_count=0
        fi

        sleep 1
        seconds_left=$(($seconds_left - 1))
        wait_time_count=$(($wait_time_count + 1))

        if [ $seconds_left -lt 0 ]; then
            echo -en "\r - Failed to update BMC firmware, timeout ...                         \n"
            sleep 1
            exit 1
        fi
    done
}

#check BMC upgrade FW version is same as current.
check_bmc_version
old_bmc_version=$bmc_version
if [ "$old_bmc_version" == "$image_version" ]; then
    echo ""
    echo "- No need to update BMC firmware, current version=$old_bmc_version, image version=$image_version."
    echo ""
    sleep 1
    exit 1
elif [ "$old_bmc_version" == "none" ]; then
    echo ""
    echo "- Failed to update BMC firmware, can not get running version."
    echo ""
    sleep 1
    exit 1
else
    echo ""
    echo "- BMC current version=$bmc_version, will be upgraded to new version=$image_version ..."
    echo ""
    sleep 1
fi

# First, check usb0 interface.
# Force up usb0, "||true" means if error happened, do not exit.
echo "Checking the link status of usb0 interface..."
ifconfig usb0 up || true
sleep 1
usb_link_status_ethtool=`ethtool usb0 || true`
usb_link_status=`echo "$usb_link_status_ethtool" |grep "Link detected:" | cut -c 17-19`

# Ping test via usb0
cpu_ip_address="usb0"
bmc_ip_address="fe80::ff:fe00:1%usb0"
ping_cnt=10
network_test $cpu_ip_address $bmc_ip_address $ping_cnt
if [ "$ret" == "$onie_failed" ]; then
    echo "ERROR: Unable to ping from CPU to BMC via usb0 interface."
    sleep 1
fi

# Start upgrading
if [ "$usb_link_status" == "yes" ] && [ "$ret" == "$onie_success" ]; then
    echo "Updating BMC firmware via usb0 interface ..."
    cur_dir=`pwd`
    cd ~/;[ ! -d .ssh ] && mkdir .ssh;cd $cur_dir
    cd ~/.ssh;[ -e known_hosts ] && rm -rf ~/.ssh/known_hosts;cd $cur_dir
    echo "SSH Auth ..."
    ./ssh-keyscan fe80::ff:fe00:1%usb0 > ~/.ssh/known_hosts

    echo "Uploading image to BMC ..."
    ./sshpass -p 0penBmc scp $bmc_firmware_file root@[fe80::ff:fe00:1%usb0]:/tmp/images
    sleep 1

    ipmitool raw 0x34 0x9d
    if [ $? = 1 ]; then
        echo "ERROR: Upload image failed."
        exit 1
    fi
    echo "Finished uploading image to BMC.  Activating upgrade."
    sleep 1

    #Count down 220s, after bmc upgrade success and reboot CPU
    #!/bin/sh
    echo "Rebooting BMC, and starting upgrade ..."
    ipmitool mc reset cold
	sleep 1
	echo " - Please do not interrupt this process or power off ..."
    countdown $BMC_UPDATE_TIME
    exit 0 
else
    echo "This version of ONIE/BMC do not support usb0 interface."
    sleep 1
fi

#Second, checking CPU link status
echo "Checking the link status of eth0 interface ..."
cpu_link_status_ethtool=`ethtool eth0`
cpu_link_status=`echo "$cpu_link_status_ethtool" |grep "Link detected:" | cut -c 17-19 `

#case1 : CPU link up
if [ "$cpu_link_status" == "yes" ]; then
    echo "CPU link status : up"

    #Check CPU ip address:
    cpu_link_info=`ifconfig eth0`
    cpu_link=`echo "$cpu_link_info"|grep "inet addr"`
    cpu_ip_address=`echo "$cpu_link"|awk -F ":" '{print $2}'|awk '{print $1}'`
    cpu_ip_mask=`echo "$cpu_link"|awk -F ":" '{print $4}'|awk '{print $1}'`

    cpu_ip_1=`echo "$cpu_ip_address" | awk -F "." '{print $1}'`
    cpu_ip_2=`echo "$cpu_ip_address" | awk -F "." '{print $2}'`
    cpu_ip_3=`echo "$cpu_ip_address" | awk -F "." '{print $3}'`
    cpu_ip_4=`echo "$cpu_ip_address" | awk -F "." '{print $4}'`

    cpu_ip_mask_1=`echo "$cpu_ip_mask" | awk -F "." '{print $1}'`
    cpu_ip_mask_2=`echo "$cpu_ip_mask" | awk -F "." '{print $2}'`
    cpu_ip_mask_3=`echo "$cpu_ip_mask" | awk -F "." '{print $3}'`
    cpu_ip_mask_4=`echo "$cpu_ip_mask" | awk -F "." '{print $4}'`

    cpu_subnet_1=$((($cpu_ip_1) & ($cpu_ip_mask_1)))
    cpu_subnet_2=$((($cpu_ip_2) & ($cpu_ip_mask_2)))
    cpu_subnet_3=$((($cpu_ip_3) & ($cpu_ip_mask_3)))
    cpu_subnet_4=$((($cpu_ip_4) &($cpu_ip_mask_4)))

    cpu_subnet="$cpu_subnet_1.$cpu_subnet_2.$cpu_subnet_3.$cpu_subnet_4"
    echo "-----------------------------------"
    echo "[Checking CPU ip info]"
    echo "CPU IP address : "$cpu_ip_address
    echo "CPU IP mask    : "$cpu_ip_mask
    echo "CPU IP subnet  : "$cpu_subnet
    echo "-----------------------------------"

    #Check BMC ip address:
    bmc_ip_info=`ipmitool lan print`
    bmc_ip_address=`echo "$bmc_ip_info"|grep "IP Address              :"|awk -F ":" '{print $2}'|awk '{print $1}'`
    bmc_ip_mask=`echo "$bmc_ip_info"|grep "Subnet Mask             :"|awk -F ":" '{print $2}'|awk '{print $1}'`

    bmc_ip_1=`echo "$bmc_ip_address" | awk -F "." '{print $1}'`
    bmc_ip_2=`echo "$bmc_ip_address" | awk -F "." '{print $2}'`
    bmc_ip_3=`echo "$bmc_ip_address" | awk -F "." '{print $3}'`
    bmc_ip_4=`echo "$bmc_ip_address" | awk -F "." '{print $4}'`

    bmc_ip_mask_1=`echo "$bmc_ip_mask" | awk -F "." '{print $1}'`
    bmc_ip_mask_2=`echo "$bmc_ip_mask" | awk -F "." '{print $2}'`
    bmc_ip_mask_3=`echo "$bmc_ip_mask" | awk -F "." '{print $3}'`
    bmc_ip_mask_4=`echo "$bmc_ip_mask" | awk -F "." '{print $4}'`

    bmc_subnet_1=$((($bmc_ip_1) & ($bmc_ip_mask_1)))
    bmc_subnet_2=$((($bmc_ip_2) & ($bmc_ip_mask_2)))
    bmc_subnet_3=$((($bmc_ip_3) & ($bmc_ip_mask_3)))
    bmc_subnet_4=$((($bmc_ip_4) &($bmc_ip_mask_4)))

    bmc_subnet="$bmc_subnet_1.$bmc_subnet_2.$bmc_subnet_3.$bmc_subnet_4"

    echo "[Checking BMC ip info]"
    echo "BMC IP address : "$bmc_ip_address
    echo "BMC IP mask    : "$bmc_ip_mask
    echo "BMC IP subnet  : "$bmc_subnet
    echo "-----------------------------------"

    #In the same subnet
    if [ "$cpu_subnet" == "$bmc_subnet" ]; then
        echo "CPU and BMC are in the same subnet."
        sleep 1
        ping_cnt=10
        network_test $cpu_ip_address $bmc_ip_address $ping_cnt
        if [ "$ret" == "$onie_failed" ]; then
            echo "ERROR: Unable to ping from CPU to BMC via eth0 interface."
            exit 1
        fi
    else
        #In the different subnet
        echo "ERROR: CPU and BMC are in different subnets."
        echo "       We DO NOT support this case, please check your network environment."
        exit 1
    fi

    sleep 1
    echo "Updating BMC firmware via eth0 interface ..."
    cur_dir=`pwd`
    cd ~/;[ ! -d .ssh ] && mkdir .ssh;cd $cur_dir
    cd ~/.ssh;[ -e known_hosts ] && rm -rf ~/.ssh/known_hosts;cd $cur_dir
    #SSH_HOST=$bmc_ip_address
    echo "SSH Auth ..."
    ./ssh-keyscan $bmc_ip_address > ~/.ssh/known_hosts

    echo "Uploading image to BMC ..."
    ./sshpass -p 0penBmc scp $bmc_firmware_file root@$bmc_ip_address:/tmp/images
    sleep 1

    ipmitool raw 0x34 0x9d
    if [ $? = 1 ]; then
        echo "ERROR: Upload image failed."
        exit 1
    fi
    echo "Finished uploading image to BMC.  Activating upgrade."
    sleep 1

    #Count down 220s, after bmc upgrade success and reboot CPU
    #!/bin/sh
    echo "Rebooting BMC, and starting upgrade ..."
    ipmitool mc reset cold
	sleep 1
	echo " - Please do not interrupt this process or power off ..."
    countdown $BMC_UPDATE_TIME
    exit 0 
fi

#case2 : CPU link down
if [ "$cpu_link_status" == "no" ]; then
    echo "ERROR: CPU links down ..."
    exit 1
fi
