#!/bin/sh

APP_NAME=$0

ASPEED_SPI_DRIVER="ASPEED_FMC_SPI"
bios_aspeed_dev="1e631000.spi"

fpga_DevAddr="0-0060"
cpu_mtd_dev_name="mtd7"
bios_spi_dev="spi1.0"

bios1_version=/tmp/bios0_version

bios_file=

usage_app() {
    echo $APP_NAME bios [file name]
    exit 1
}

leave_fail() {
    echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_connect

    echo BIOS update fail : `date`
    echo =============
    exit $1
}

while [ ! -z "$1" ]
do
    case "$1" in
      bios)
        shift; bios_file="$1"; shift
        ;;
      *)
        usage_app
        ;;
    esac
done

if [ -z $bios_file ] ; then
    usage_app
fi

if [[ ! -z $bios_file ]] && [[ ! -f $bios_file ]]; then
    echo bios image file does not existed: $bios_file
    usage_app
fi

fpga_drvIdx=`ls /sys/bus/i2c/devices/"$fpga_DevAddr"/hwmon/ 2>/dev/null`
if [ -z "$fpga_drvIdx" ]; then
    echo FPGA driver is not loaded!
    exit 5
fi

echo 1 > /sys/class/hwmon/"$fpga_drvIdx"/bios_connect
echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_select

if [ ! -L /sys/bus/spi/drivers/spi-nor/"$bios_spi_dev" ]; then
    echo "$bios_spi_dev" > /sys/bus/spi/drivers/spi-nor/bind
fi

echo Please do not power off the machine!
echo Bios update: Begin at : `date`
if [ ! -z $bios_file ]; then
    echo Upgrade BIOS 1 image ...
    echo -------------
    echo
    dev_mtd="/dev/$cpu_mtd_dev_name"
    flashcp -v "$bios_file" "$dev_mtd"
    exec_code=$?
    if [ $exec_code -ne 0 ]; then
        leave_fail 5
    fi

    echo BIOS update end at : `date`
    echo =============
    echo
fi

echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_connect

# Do Power Cycle
echo "Do power cycle the machine to let new image work!"
