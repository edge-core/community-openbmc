FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "  file://leds_sysfs_names.hpp \
              file://ast2600-led-group-config.json \
           "

do_compile:prepend () {
  cp ${WORKDIR}/leds_sysfs_names.hpp ${WORKDIR}/git/
}
do_install:append() {
        install -m 0644 ${WORKDIR}/ast2600-led-group-config.json \
            ${D}${datadir}/phosphor-led-manager/led-group-config.json
}