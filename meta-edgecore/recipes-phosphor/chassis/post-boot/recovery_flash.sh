#!/bin/bash
cpu_md5_sum=$1

# define check flashcp tag
flashcp_finish=0
flashcp_error=1
flashcp_upgrading=2
flashcp_md5_match=3
flashcp_md5_unmatch=4

recovery_fle="/tmp/recovery.bin"
check_file="/tmp/recovery_chk_stat"

if [ "$cpu_md5_sum" == "" ]; then
    echo "Error format!!"
    echo "Please input <md5sum>, ex: recovery_flash.sh <md5sum>"
    echo $flashcp_error > $check_file
    exit 1
fi

rm -rf $check_file

bmc_md5_sum=`md5sum $recovery_fle|awk -F " " '{print $1}' 2>/dev/null`
if [ "$cpu_md5_sum" == "$bmc_md5_sum" ]; then
    echo $flashcp_md5_match > $check_file
else
    echo $flashcp_md5_unmatch > $check_file
    exit 1
fi

# Update flash_1 via flashcp
flashcp -v $recovery_fle /dev/mtd6 &
sleep 1
exec_pid=$!
echo $flashcp_upgrading > $check_file
wait $exec_pid #background cmd needs to wait and get return code.
ret=$?
if [ $ret -eq 0 ]; then
    # Until pid not exist, means process finish
    echo $flashcp_finish > $check_file
    exit 0
else
    echo $flashcp_error > $check_file
    exit 1
fi
