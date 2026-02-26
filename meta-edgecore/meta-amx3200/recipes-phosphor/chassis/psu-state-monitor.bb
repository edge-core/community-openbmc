SUMMARY = "PSU State Monitor"
DESCRIPTION = "PSU State Monitor provides a monitor daemons."
PR = "r1"
PV = "1.0"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://LICENSE;md5=e3fc50a88d0a364313df4b21ef20c29e"

inherit autotools pkgconfig
inherit obmc-phosphor-systemd
inherit obmc-phosphor-dbus-service


DEPENDS += "phosphor-logging"
DEPENDS += "phosphor-dbus-interfaces"
DEPENDS += "libcereal"
DEPENDS += "cli11"
DEPENDS += "nlohmann-json"
DEPENDS += "sdbusplus"
DEPENDS += "sdeventplus"

PSU_STATUS_MON_SRV = "psu-state-monitor.service"
SYSTEMD_SERVICE:${PN} += "${PSU_STATUS_MON_SRV}"

SRCREV = "d6fe3150e1949fbada806d271644eb7590535047"

SRC_URI = "file://LICENSE \
           file://Makefile.am \
           file://README.md \
           file://configure.ac \
           file://ec_psu_status_monitor.cpp \
           file://ec_dbus_access.cpp \
           file://ec_dbus_access.hpp \
           file://dcmi_power.cpp \
           file://dcmi_power.hpp \
          "

S = "${WORKDIR}"
B = "${WORKDIR}/build"

do_install() {
        install -d ${D}${bindir}
        install -m 0755 ${B}/psu_state_monitor ${D}${bindir}/
}
