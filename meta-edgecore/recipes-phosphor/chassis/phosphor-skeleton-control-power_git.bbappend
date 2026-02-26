FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "file://power_control_obj.c \
            file://power_control_obj.h \
           "
do_compile:prepend() {
    cp ${WORKDIR}/power_control_obj.c ${WORKDIR}/git/op-pwrctl/
    cp ${WORKDIR}/power_control_obj.h ${WORKDIR}/git/op-pwrctl/
}


