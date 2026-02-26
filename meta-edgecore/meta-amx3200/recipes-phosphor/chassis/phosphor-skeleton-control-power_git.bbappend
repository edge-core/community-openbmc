FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "file://power_control_obj.c \
           "

do_local_file_prepare() {
    cp ${WORKDIR}/power_control_obj.c ${WORKDIR}/git/op-pwrctl/
}
addtask do_local_file_prepare after do_unpack before do_patch
