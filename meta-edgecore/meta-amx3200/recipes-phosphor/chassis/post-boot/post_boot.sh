#!/bin/sh

if [ ! -d /run/initramfs/rw/cow/edgecore ]; then
    mkdir /run/initramfs/rw/cow/edgecore
    echo `date "+%F %H:%M:%S"` file created > /run/initramfs/rw/cow/edgecore/critical_log
    echo 1 > /run/initramfs/rw/cow/edgecore/led_ctrl_mode
fi

/sbin/devmem 0x1E789098 32 0x00000A00
/sbin/devmem 0x1E78909C 32 0x00000000

gpio-setup

echo 1-0033 > /sys/bus/i2c/drivers/ec_fan_cpld_drv/bind
echo 2-004a > /sys/bus/i2c/drivers/lm75/bind
echo 2-004b > /sys/bus/i2c/drivers/lm75/bind
echo 2-004d > /sys/bus/i2c/drivers/lm75/bind
echo 2-004e > /sys/bus/i2c/drivers/lm75/bind
echo 4-0034 > /sys/bus/i2c/drivers/ucd9000/bind
echo 6-0058 > /sys/bus/i2c/drivers/ec-common-psu/bind
echo 6-0050 > /sys/bus/i2c/drivers/at24/bind
echo 7-0058 > /sys/bus/i2c/drivers/ec-common-psu/bind
echo 7-0050 > /sys/bus/i2c/drivers/at24/bind
echo 8-0050 > /sys/bus/i2c/drivers/at24/bind
#usb0 set mac-address
ifconfig usb0 down
ip link set dev usb0 address 02:00:00:00:00:01
ifconfig usb0 up

i2c_mux72_76.sh bind
