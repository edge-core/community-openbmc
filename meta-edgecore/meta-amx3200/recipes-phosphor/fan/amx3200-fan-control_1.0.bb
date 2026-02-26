# Copyright 2020 EdgeCore. All Rights Reserved.

DESCRIPTION = "Thermal Plan - Fan Control"
PR = "r1"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/files/common-licenses/Apache-2.0;md5=89aea4e17d99a7cacdbeed46a0096b10"

inherit obmc-phosphor-systemd
inherit obmc-phosphor-dbus-service

TARGET_NAME = "ec-fan-ctrld"
INSANE_SKIP:${PN} += "ldflags"

LDFLAGS += ""
INSANE_SKIP_${PN} = "ldflags"

DEPENDS += "sdbusplus"
DEPENDS += "sdeventplus"
DEPENDS += "phosphor-logging"
DEPENDS += "phosphor-dbus-interfaces"
DEPENDS += "libcereal"
DEPENDS += "cli11"
DEPENDS += "nlohmann-json"
DEPENDS:append = " update-rc.d-native"

SRC_URI += "file://ec-fan-ctrl.cpp \
            file://Makefile \
            file://include \
            file://ec-fan-ctrl.service \
            file://ec-fan-ctrl.json \
           "

S = "${WORKDIR}"

do_compile() {
    make -f Makefile
}

do_install() {
  install -d ${D}${systemd_system_unitdir}
  install -d ${D}/usr/share/edgecore/
  install -m 0644 ${WORKDIR}/ec-fan-ctrl.service ${D}${systemd_system_unitdir}/
  install -m 0755 -d ${D}${bindir}
  install -m 0755 ${TARGET_NAME} ${D}${bindir}
  install -m 0644 -D ${WORKDIR}/ec-fan-ctrl.json ${D}/usr/share/edgecore/
}

# Install package
FILES:${PN} = " ${bindir} ${systemd_system_unitdir}/ec-fan-control.service"
FILES:${PN} += "/usr/share/edgecore/ec-fan-ctrl.json"

# Create system service
EC_FAN_CTRL_SERVICE = "ec-fan-ctrl.service"
SYSTEMD_SERVICE:${PN} += "${EC_FAN_CTRL_SERVICE}"
