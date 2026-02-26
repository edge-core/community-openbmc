# Copyright 2021-present Accton. All Rights Reserved.

SUMMARY = "Jtag tool"
DESCRIPTION = "Jtag tool"
SECTION = "utils"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://README;beginline=4;endline=16;md5=c45476e947a5cd3fcbbdb42a721491d6"

SRC_URI =+ "file://firmwareupdater/ \
           "

S = "${WORKDIR}/firmwareupdater"

DEPENDS += "libgpio liblog"

do_install() {
    bin="${D}/usr/local/bin"
    install -d ${bin}
    install -m 0755 ${S}/build/cpldupd ${bin}/cpldupd
}

FILES:${PN} = "/usr/local/bin"

