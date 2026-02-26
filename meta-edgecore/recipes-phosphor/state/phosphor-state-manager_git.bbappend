FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "file://host_check.cpp \
            file://phosphor-reset-sensor-states@.service \
           "

do_local_file_prepare() {
    cp ${WORKDIR}/host_check.cpp ${WORKDIR}/git/host_check.cpp
    cp ${WORKDIR}/phosphor-reset-sensor-states@.service ${WORKDIR}/git/service_files/phosphor-reset-sensor-states@.service

}
addtask do_local_file_prepare after do_unpack before do_patch
