SUMMARY = "Edge-Core OpenBMC Post Boot"
PR = "r1"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/files/common-licenses/Apache-2.0;md5=89aea4e17d99a7cacdbeed46a0096b10"

inherit obmc-phosphor-systemd

S = "${WORKDIR}"

RDEPENDS:${PN} += "bash"

SRC_URI += " \
    file://post_boot.sh \
    file://finish_boot.sh \
    file://peci_rebind.sh \
    file://recovery_flash.sh \
    file://get_bios_version.sh \
    file://update_bios.sh \
    file://journal.sh \
    "

do_install() {
        install -d ${D}${bindir}
        install -m 0755 ${S}/post_boot.sh ${D}${bindir}/post_boot.sh
        install -m 0755 ${S}/finish_boot.sh ${D}${bindir}/finish_boot.sh
        install -m 0755 ${S}/peci_rebind.sh ${D}${bindir}/peci_rebind.sh
        install -m 0755 ${S}/recovery_flash.sh ${D}${bindir}/recovery_flash.sh
        install -m 0755 ${S}/get_bios_version.sh ${D}${bindir}/get_bios_version.sh
        install -m 0755 ${S}/update_bios.sh ${D}${bindir}/update_bios.sh
        install -m 0755 ${S}/journal.sh ${D}${bindir}/journal.sh
}

POST_BOOT_SRV = "post-boot.service"
FINISH_BOOT_SRV = "finish-boot.service"
SYSTEMD_SERVICE:${PN} += "${POST_BOOT_SRV}"
SYSTEMD_SERVICE:${PN} += "${FINISH_BOOT_SRV}"
OEM_JOURNAL_SRV = "oem-journal-log.service"
SYSTEMD_SERVICE:${PN} += "${OEM_JOURNAL_SRV}"