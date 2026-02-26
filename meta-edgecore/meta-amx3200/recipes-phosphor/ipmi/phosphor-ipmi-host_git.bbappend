FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

CXXFLAGS:prepend = "-DEEPROM_I2C_BUS=17 -DEEPROM_I2C_ADDR=0x56"

SRC_URI += "file://ec_files/oem_ec_handler.cpp \
            file://ec_files/oem_ec_handler.hpp \
            file://chassishandler.cpp \
            file://ipmi_fru_info_area.cpp \
            file://ec_files/picmg_fw_handler.cpp \
            file://ec_files/picmg_fw_handler.hpp \
            file://ec_files/picmg_cap.json \
            file://ec_files/picmg_prop.json \
            file://ec_files/hpm_upgrade_img.sh \
            file://0002-Add-picmg_fw_handler.patch \
           "

do_configure:prepend() {
    cp -fv ${WORKDIR}/ec_files/picmg_fw_handler.cpp ${WORKDIR}/git/picmg_fw_handler.cpp
    cp -fv ${WORKDIR}/ec_files/picmg_fw_handler.hpp ${WORKDIR}/git/picmg_fw_handler.hpp
}

do_compile:prepend() {
    cp -rfv ${WORKDIR}/ec_files/oem_ec_handler.cpp ${WORKDIR}/git/oem_ec_handler.cpp
    cp -rfv ${WORKDIR}/ec_files/oem_ec_handler.hpp ${WORKDIR}/git/oem_ec_handler.hpp
    cp -rfv ${WORKDIR}/chassishandler.cpp ${WORKDIR}/git/chassishandler.cpp
    cp -rfv ${WORKDIR}/ipmi_fru_info_area.cpp ${WORKDIR}/git/ipmi_fru_info_area.cpp
    cp -rfv ${WORKDIR}/ec_files/picmg_cap.json ${WORKDIR}/git/picmg_cap.json
    cp -rfv ${WORKDIR}/ec_files/picmg_prop.json ${WORKDIR}/git/picmg_prop.json
}

do_install:append() {
    install -d ${D}/usr/share/ipmi-providers/
    install -m 0644 -D ${WORKDIR}/ec_files/picmg_cap.json ${D}/usr/share/ipmi-providers/picmg_cap.json
    install -m 0644 -D ${WORKDIR}/ec_files/picmg_prop.json ${D}/usr/share/ipmi-providers/picmg_prop.json
    install -m 0755 ${WORKDIR}/ec_files/hpm_upgrade_img.sh ${D}${bindir}/hpm_upgrade_img.sh
}

FILES:${PN} += "/usr/share/ipmi-providers/picmg_cap.json"
FILES:${PN} += "/usr/share/ipmi-providers/picmg_prop.json"
