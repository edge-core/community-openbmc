#!/bin/sh

# hpm progress error code to handle update fail case
err_num=90
leave_fail() {
    echo $1 > /tmp/hpm_images/status
    exit 1
}

if [ ! -d /tmp/hpm_images ]; then
    exit
fi

if [ -f /tmp/hpm_images/status ]; then
    status_hpm=`cat /tmp/hpm_images/status`
    if [ $status_hpm = "1" ]; then
        echo Now hpm is progressing ...
        exit
    fi
fi

echo 1 > /tmp/hpm_images/status
if [ -f /tmp/hpm_images/upg_image_log.txt ]; then
    mv /tmp/hpm_images/upg_image_log.txt /tmp/hpm_images/upg_image_log.txt.old
fi

echo 2 > /tmp/hpm_images/status


