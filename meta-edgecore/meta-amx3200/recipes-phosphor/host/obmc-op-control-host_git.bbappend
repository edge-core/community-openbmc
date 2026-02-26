FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += " file://host_reboot.sh  \
           "

do_install:append() {
        install -d ${D}${bindir}
        install -m 0755 ${WORKDIR}/host_reboot.sh ${D}${bindir}/host_reboot.sh
}
