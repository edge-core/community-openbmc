#!/bin/sh

APP_NAME=$0
BDX_SPI_MUX_SEL_GPIO=418
BMC_SPI_OUT_SEL_GPIO=318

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

echo $BDX_SPI_MUX_SEL_GPIO > /sys/class/gpio/export
echo $BMC_SPI_OUT_SEL_GPIO > /sys/class/gpio/export

echo out > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/direction
echo 0 > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/value

echo out > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/direction
echo $bios_number > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/value

echo "1e631000.spi" > /sys/bus/platform/drivers/aspeed-smc/bind

cpu_mtd_dev_name=mtd7

dev_mtd="/dev/$cpu_mtd_dev_name"
ver=$(dd if="$dev_mtd" skip=20000 2>/dev/null | \
      strings | grep -E "Ver:" | tr "ver: " "\n" | tail -n1)
ret=$?

echo $ver

echo $ver 2>&1 >> $bios_file

echo "1e631000.spi" > /sys/bus/platform/drivers/aspeed-smc/unbind

echo in > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/direction
echo in > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/direction

echo $BDX_SPI_MUX_SEL_GPIO > /sys/class/gpio/unexport
echo $BMC_SPI_OUT_SEL_GPIO > /sys/class/gpio/unexport



