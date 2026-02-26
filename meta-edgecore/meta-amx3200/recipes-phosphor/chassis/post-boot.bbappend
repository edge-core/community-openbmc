FILESEXTRAPATHS:append := ":${THISDIR}/${PN}"
SRC_URI += " \
    file://post_boot.sh \
    file://i2c_mux72_76.sh \
    file://control_dev_power.sh \
    file://bmchalt.sh \
    file://mac_cold_start.sh \
    file://oem_reset_chip.sh \
    file://gpio-setup \
    "

do_install:append() {
        install -d ${D}${bindir}
        install -m 0755 ${S}/post_boot.sh ${D}${bindir}/post_boot.sh
        install -m 0755 ${S}/i2c_mux72_76.sh ${D}${bindir}/i2c_mux72_76.sh
        install -m 0755 ${S}/control_dev_power.sh ${D}${bindir}/control_dev_power.sh
        install -m 0755 ${S}/bmchalt.sh ${D}${bindir}/bmchalt.sh
        install -m 0755 ${S}/mac_cold_start.sh ${D}${bindir}/mac_cold_start.sh
        install -m 0755 ${S}/oem_reset_chip.sh ${D}${bindir}/oem_reset_chip.sh
        install -m 0755 ${S}/gpio-setup ${D}${bindir}/gpio-setup
}

OEM_RESET_SRV = "oem-reset-chip@.service"
SYSTEMD_SERVICE:${PN} += "${OEM_RESET_SRV}"
