FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI:append = " file://0001-add-amx3200-uboot-dts.patch \
                   file://0002-Add-fru-eeprom-parsing.patch \
                   file://0003-uboot-wtd2-for-abr.patch \
                   file://code/ \
                   file://dts/amx3200.dts \
                   file://amx3200.cfg \
                 "

ARCH_MACH_ASPEED_AST2600_PATH="arch/arm/mach-aspeed/ast2600"
ARCH_INCLUDE_ARCH_ASPEED_PATH="arch/arm/include/asm/arch-aspeed"

do_compile:prepend () {
    cp -rf ${WORKDIR}/dts/amx3200.dts ${S}/arch/arm/dts/amx3200.dts
    cp -rf ${WORKDIR}/code/${ARCH_MACH_ASPEED_AST2600_PATH}/fru_parsing.c ${S}/${ARCH_MACH_ASPEED_AST2600_PATH}/fru_parsing.c
    cp -rf ${WORKDIR}/code/${ARCH_MACH_ASPEED_AST2600_PATH}/fmc_dual_boot.c ${S}/${ARCH_MACH_ASPEED_AST2600_PATH}/
    cp -rf ${WORKDIR}/code/${ARCH_INCLUDE_ARCH_ASPEED_PATH}/fru_parsing.h ${S}/${ARCH_INCLUDE_ARCH_ASPEED_PATH}/fru_parsing.h
    cp -rf ${WORKDIR}/code/cmd/i2c.c ${S}/cmd/i2c.c
    cp -rf ${WORKDIR}/code/include/ec_i2c_config.h ${S}/include/ec_i2c_config.h
    cp -rf ${WORKDIR}/code/include/fmc_dual_boot_ast2600.h ${S}/${ARCH_INCLUDE_ARCH_ASPEED_PATH}/
    cp -rf ${WORKDIR}/code/include/configs/aspeed-common.h ${S}/include/configs/aspeed-common.h
    cp -rf ${WORKDIR}/code/net/eth-uclass.c ${S}/net/eth-uclass.c
}
