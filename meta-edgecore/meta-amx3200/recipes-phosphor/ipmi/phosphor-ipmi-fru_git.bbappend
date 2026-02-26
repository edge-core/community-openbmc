FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://files/ec_fru_manager.cpp \
            file://files/ec_fru_manager.hpp \
           "

do_compile:prepend() {
    cp ${WORKDIR}/files/ec_fru_manager.cpp ${WORKDIR}/git/
    cp ${WORKDIR}/files/ec_fru_manager.hpp ${WORKDIR}/git/
}

