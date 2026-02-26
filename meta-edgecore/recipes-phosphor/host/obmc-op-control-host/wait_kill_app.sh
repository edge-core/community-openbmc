#!/bin/sh

if [ $# -lt 2 ]; then
    echo usage: $0 [app_name] [kill_time]
    exit
fi

kill_app_name=$1
timeout=$2
stop_srv_cnt=3

INDEX=1
kill_app_id=`pidof $kill_app_name`
while [ ! -z $kill_app_id ]
do
    if [ $INDEX -ge $timeout ]; then
        if [ $stop_srv_cnt -le 0 ]; then
            kill -9 $kill_app_id
        else
            killall $kill_app_name
            (( stop_srv_cnt-- ))
        fi
    fi

    sleep 1
    kill_app_id=`pidof $kill_app_name`
    (( INDEX++ ))
done
