SUMMARY = "Edge-Core Watchdog application"
DESCRIPTION = "Application that implements ipmi watchdog"
HOMEPAGE = "http://github.com/openbmc/phosphor-watchdog"
PR = "r1"
PV = "1.0+git${SRCPV}"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://LICENSE;md5=e3fc50a88d0a364313df4b21ef20c29e"

inherit meson pkgconfig
inherit obmc-phosphor-dbus-service

RPROVIDES:${PN} += "virtual/obmc-watchdog"
PROVIDES += "virtual/obmc-watchdog"

DEPENDS += "cli11"
DEPENDS += "sdbusplus"
DEPENDS += "sdeventplus"
DEPENDS += "phosphor-dbus-interfaces"
DEPENDS += "phosphor-logging"
DEPENDS += "systemd"

SRC_URI += "git://github.com/openbmc/phosphor-watchdog;branch=master;protocol=https"
SRCREV = "d1b1e79b74238694c7a25f873ace2ff6dab1b683"
S = "${WORKDIR}/git"


SRC_URI += " \
            file://0001-Change-service-start-to-service-restart.patch \
            file://0002-suppport-snapshot-watchdog-parameters.patch \
            file://ec_wdt_host_action.sh \
            file://watchdogutil \
           "

EXTRA_OEMESON = " \
        -Dtests=disabled \
        "

# This is really a DBUS service but the service name is
# an argument, so making it this way.
WATCHDOG_TMPL = "phosphor-watchdog@.service"
SYSTEMD_SERVICE:${PN} += "${WATCHDOG_TMPL}"

SYSTEMD_SERVICE:${PN} += "wdt-host-shutdown@.service"
SYSTEMD_SERVICE:${PN} += "wdt-host-hard_reset@.service"
SYSTEMD_SERVICE:${PN} += "wdt-host-power_cycle@.service"

WATCHDOG_TGTFMT = "phosphor-watchdog@{0}.service"

SYSTEMD_ENVIRONMENT_FILE:${PN} +="obmc/watchdog/host0"
OBMC_HOST_WATCHDOG_INSTANCES_EC = "0"
WATCHDOG_FMT_EC = "../${WATCHDOG_TMPL}:multi-user.target.wants/${WATCHDOG_TGTFMT}"
SYSTEMD_LINK:${PN} += "${@compose_list(d, 'WATCHDOG_FMT_EC', 'OBMC_HOST_WATCHDOG_INSTANCES_EC', 'OBMC_HOST_INSTANCES')}"

do_install:append() {
        install -d ${D}${bindir}
        install -m 0755 ${WORKDIR}/watchdogutil ${D}${bindir}/watchdogutil
        install -m 0755 ${WORKDIR}/ec_wdt_host_action.sh ${D}${bindir}/ec_wdt_host_action.sh
}
