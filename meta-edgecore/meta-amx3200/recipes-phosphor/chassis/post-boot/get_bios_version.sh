#!/bin/sh

APP_NAME=$0
ASPEED_SPI_DRIVER="ASPEED_FMC_SPI"
bios_aspeed_dev="1e631000.spi"
fpga_DevAddr="0-0060"
cpu_mtd_dev_name="mtd7"
bios_spi_dev="spi1.0"

bios_number=

usage_app() {
    echo $APP_NAME [bios number]
    exit 1
}


case "$1" in
      1)
        bios_number=0
        ;;
      2)
        bios_number=1
        ;;
      *)
        usage_app
        ;;
esac

bios_file=/tmp/bios"$bios_number"_version

if [ -f $bios_file ]; then
  exit 0
fi

fpga_drvIdx=`ls /sys/bus/i2c/devices/"$fpga_DevAddr"/hwmon/ 2>/dev/null`
if [ -z "$fpga_drvIdx" ]; then
    echo FPGA driver is not loaded!
    exit 1
fi

echo 1 > /sys/class/hwmon/"$fpga_drvIdx"/bios_connect
if [ $bios_number -eq 0 ]; then
    echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_select
else
    echo 1 > /sys/class/hwmon/"$fpga_drvIdx"/bios_select
fi

if [ ! -L /sys/bus/spi/drivers/spi-nor/"$bios_spi_dev" ]; then
    echo "$bios_spi_dev" > /sys/bus/spi/drivers/spi-nor/bind
fi

dev_mtd="/dev/$cpu_mtd_dev_name"
ver=$(dd if="$dev_mtd" skip=20000 2>/dev/null | \
      strings | grep -E "Ver:" | tr "ver: " "\n" | tail -n1)
ret=$?

echo $ver

echo $ver 2>&1 >> $bios_file

echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_select
echo 0 > /sys/class/hwmon/"$fpga_drvIdx"/bios_connect
