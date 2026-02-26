#!/bin/sh

MAX_FILE_COUNT=5
MAX_FILE_LINE=1000
INTERVAL_TIME=15

CurrentBootCycleCount=0

if [ ! -d /run/initramfs/rw/cow/edgecore/journal ]; then
    mkdir /run/initramfs/rw/cow/edgecore/journal
fi

function file_count_check()
{
    if [ ! -f /run/initramfs/rw/cow/edgecore/journal/file_count ]; then
        file_count=0;
    else
        file_count=`cat /run/initramfs/rw/cow/edgecore/journal/file_count`;
    fi

    if [[ "$file_count" -eq 0 ]]; then
        echo 1 > /run/initramfs/rw/cow/edgecore/journal/file_count;
        CurrentBootCycleCount=1;
    elif [[ "$file_count" -eq $MAX_FILE_COUNT ]]; then
        echo 1 > /run/initramfs/rw/cow/edgecore/journal/file_count;
        CurrentBootCycleCount=1;
    else
        echo $(($file_count+1)) > /run/initramfs/rw/cow/edgecore/journal/file_count;
        CurrentBootCycleCount=$(($file_count+1));
    fi
}

file_count_check;

#echo "current file counter is "$CurrentBootCycleCount

dmesg_file="/run/initramfs/rw/cow/edgecore/journal/dmessage"$CurrentBootCycleCount".log"
`dmesg > $dmesg_file`

function store_file()
{
  file_name="/run/initramfs/rw/cow/edgecore/journal/journal"$CurrentBootCycleCount".log"
  #echo "Store file name is "$file_name
  `journalctl | tail -n $MAX_FILE_LINE > $file_name`
}

#count=0
while true
do
  store_file;
  #count=$(($count+1));
  #echo "Poll "$count" times."
  sleep $INTERVAL_TIME;
done



