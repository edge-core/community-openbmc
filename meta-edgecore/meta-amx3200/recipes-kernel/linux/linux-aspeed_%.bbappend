FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI:append = " \
            file://amx3200.cfg \
            file://0001-add-fpga-i2c-mux-drivers.patch \
            file://0002-change-i2c-bus-drivers_autoprobe-to-0.patch \
            file://0003-add-EC-fan-system-cpld-drivers.patch \
            file://0004-Add-ec_common_psu-driver.patch \
            file://0009-Add-com-e-ec-driver.patch \
            file://0010-Add-fpga-system-led-drivers.patch \
            file://dts/aspeed-amx3200.dts \
            file://drivers/ec_fpga_mux.c \
            file://drivers/ec_fan_cpld.c \
            file://drivers/ec_common_psu.c \
            file://drivers/ec_system_fpga.c \
            file://drivers/ec_com_e_drv.c \
            file://drivers/ec_sysled_fpga.c \
            file://drivers/ec_sysled_fpga.h \
                 "

do_compile:prepend () {
  cp -rf ${WORKDIR}/dts/aspeed-amx3200.dts ${STAGING_KERNEL_DIR}/arch/${ARCH}/boot/dts/
  cp -rf ${WORKDIR}/drivers/ec_fan_cpld.c ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_fpga_mux.c ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_system_fpga.c ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_com_e_drv.c ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_sysled_fpga.c ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_sysled_fpga.h ${STAGING_KERNEL_DIR}/drivers/hwmon/
  cp -rf ${WORKDIR}/drivers/ec_common_psu.c ${STAGING_KERNEL_DIR}/drivers/hwmon/pmbus/
}
