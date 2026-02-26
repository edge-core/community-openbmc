FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

PACKAGECONFIG:append = " sensors-cache"

SRC_URI += "file://ec_files/oem_ec_handler.cpp \
            file://ec_files/oem_ec_handler.hpp \
            file://ec_files/record_ipmi_msg.cpp \
            file://ec_files/record_ipmi_msg.hpp \
            file://ec_files/host-ipmid-whitelist.conf \
            file://0001-add-oem-ec-functions.patch \
            file://0002-Fix-vin-vout-get-data-error.patch \
            file://0003-add-asset-tag-filed-in-fru-product.patch \
            file://0004-fix-sel-event-function.patch \
            file://0005-invalid-sdr-threshold-cache-if-threshold-values-chan.patch \
            file://0006-handle-app-clear-flag-cmd.patch \
            file://0007-Global-enable-setting-can-set-bits-0-2.patch \
            file://0008-Add-ipmi-packet-analyzer.patch \
            file://0009-support-log-buffer-full-state.patch \
            file://0010-sel-log-sort-by-timestamp.patch \
            file://0011-set-bios-version.patch \
            file://0012-add_sdr_fru_self_test.patch \
           "

do_configure:prepend() {
    cp ${WORKDIR}/ec_files/oem_ec_handler.cpp ${WORKDIR}/git/oem_ec_handler.cpp
    cp ${WORKDIR}/ec_files/oem_ec_handler.hpp ${WORKDIR}/git/oem_ec_handler.hpp
    cp ${WORKDIR}/ec_files/record_ipmi_msg.cpp ${WORKDIR}/git/record_ipmi_msg.cpp
    cp ${WORKDIR}/ec_files/record_ipmi_msg.hpp ${WORKDIR}/git/record_ipmi_msg.hpp
}

do_install:append() {
    install -d ${D}/usr/share/ipmi-providers/
    install -m 0644 -D ${WORKDIR}/ec_files/host-ipmid-whitelist.conf ${D}/usr/share/ipmi-providers/host-ipmid-whitelist.conf
}

FILES:${PN} += "/usr/share/ipmi-providers/host-ipmid-whitelist.conf"
