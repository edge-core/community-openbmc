#!/bin/sh

APP_NAME=$0
BDX_SPI_MUX_SEL_GPIO=418
BMC_SPI_OUT_SEL_GPIO=318

bios1_version=/tmp/bios0_version
bios2_version=/tmp/bios1_version

bios_file=

usage_app() {
    echo $APP_NAME bios [file name]
    exit 1
}

leave_fail() {
    echo "1e631000.spi" > /sys/bus/platform/drivers/aspeed-smc/unbind
    echo in > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/direction
    echo in > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/direction
    echo $BDX_SPI_MUX_SEL_GPIO > /sys/class/gpio/unexport
    echo $BMC_SPI_OUT_SEL_GPIO > /sys/class/gpio/unexport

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

echo $BDX_SPI_MUX_SEL_GPIO > /sys/class/gpio/export
echo $BMC_SPI_OUT_SEL_GPIO > /sys/class/gpio/export

echo out > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/direction
echo 0 > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/value

echo out > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/direction
echo 0 > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/value

echo "1e631000.spi" > /sys/bus/platform/drivers/aspeed-smc/bind

echo Please do not power off the machine!
echo Edge-Core Bios updater: Begin at : `date`
if [ ! -z $bios_file ]; then
    echo Upgrade BIOS 1 image ...
    echo -------------
    echo
    echo 0 > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/value
    flashcp -v "$bios_file" /dev/mtd7
    exec_code=$?
    if [ $exec_code -ne 0 ]; then
        leave_fail 5
    fi

    echo BIOS update end at : `date`
    echo =============
    echo
fi

echo "1e631000.spi" > /sys/bus/platform/drivers/aspeed-smc/unbind
echo in > /sys/class/gpio/gpio"$BDX_SPI_MUX_SEL_GPIO"/direction
echo in > /sys/class/gpio/gpio"$BMC_SPI_OUT_SEL_GPIO"/direction
echo $BDX_SPI_MUX_SEL_GPIO > /sys/class/gpio/unexport
echo $BMC_SPI_OUT_SEL_GPIO > /sys/class/gpio/unexport

if [ -f $bios1_version ]; then
  rm $bios1_version
fi

if [ -f $bios2_version ]; then
  rm $bios2_version
fi

# Do Power Cycle
echo "Do power cycle the machine to let new image work!"

if [ ! -d /run/openbmc ]; then
    mkdir /run/openbmc
fi

busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
    xyz.openbmc_project.State.Host RestartCause s \
    xyz.openbmc_project.State.Host.RestartCause.RemoteCommand

echo y > /run/openbmc/host@0-request

busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
    xyz.openbmc_project.State.Host RequestedHostTransition s \
    xyz.openbmc_project.State.Host.Transition.Reboot

