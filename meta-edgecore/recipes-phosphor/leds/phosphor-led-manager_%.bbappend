FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://ast2600-led-group-config.json \
            file://scripts \
            file://manager \
           "

PACKAGECONFIG:append = " use-json"


do_install:append() {
        install -m 0644 ${WORKDIR}/ast2600-led-group-config.json \
            ${D}${datadir}/phosphor-led-manager/led-group-config.json
}

do_local_file_prepare() {
    cp ${WORKDIR}/manager/json-parser.hpp ${WORKDIR}/git/manager/json-parser.hpp
    cp ${WORKDIR}/manager/ledlayout.hpp ${WORKDIR}/git/manager/ledlayout.hpp
    cp ${WORKDIR}/manager/manager.hpp ${WORKDIR}/git/manager/manager.hpp
    cp ${WORKDIR}/manager/manager.cpp ${WORKDIR}/git/manager/manager.cpp
    cp ${WORKDIR}/manager/ctrlmode.hpp ${WORKDIR}/git/manager/ctrlmode.hpp
    cp ${WORKDIR}/manager/led-main.cpp ${WORKDIR}/git/manager/led-main.cpp
    cp ${WORKDIR}/scripts/parse_led.py ${WORKDIR}/git/scripts/parse_led.py
}
addtask do_local_file_prepare after do_unpack before do_patch