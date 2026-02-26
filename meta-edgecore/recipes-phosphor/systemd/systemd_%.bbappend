FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI += "file://network/00-bmc-usb0.network \
            file://network/00-bmc-usb1.network \
           "

do_install:append () {
    install -d ${D}${sysconfdir_native}/systemd/network/
    install -m 0644 ${WORKDIR}/network/00-bmc-usb0.network ${D}${sysconfdir_native}/systemd/network/
    install -m 0644 ${WORKDIR}/network/00-bmc-usb1.network ${D}${sysconfdir_native}/systemd/network/
}

FILES:${PN} += "${sysconfdir_native}/systemd/network/00-bmc-usb0.network"
FILES:${PN} += "${sysconfdir_native}/systemd/network/00-bmc-usb1.network"
