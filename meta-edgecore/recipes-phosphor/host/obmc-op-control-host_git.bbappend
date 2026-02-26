FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "file://control_host_obj.c \
            file://host_reboot.sh \
            file://wait_kill_app.sh \
           "

do_local_file_prepare() {
    cp ${WORKDIR}/control_host_obj.c ${WORKDIR}/git/op-hostctl/
}
addtask do_local_file_prepare after do_unpack before do_patch

do_install:append() {
        install -d ${D}${bindir}
        install -m 0755 ${WORKDIR}/host_reboot.sh ${D}${bindir}/host_reboot.sh
        install -m 0755 ${WORKDIR}/wait_kill_app.sh ${D}${bindir}/wait_kill_app.sh
}

SYSTEMD_SERVICE:${PN} += " \
        op-shutdown-host@.service \
        op-reset-host@.service \
        "

STOP_TMPL = "op-shutdown-host@.service"
STOP_TGTFMT = "obmc-host-shutdown@{1}.target"
STOP_INSTFMT = "op-shutdown-host@{0}.service"
STOP_FMT = "../${STOP_TMPL}:${STOP_TGTFMT}.requires/${STOP_INSTFMT}"

RESET_TMPL = "op-reset-host@.service"
RESET_TGTFMT = "obmc-host-force-warm-reboot@{1}.target"
RESET_INSTFMT = "op-reset-host@{0}.service"
RESET_FMT = "../${RESET_TMPL}:${RESET_TGTFMT}.requires/${RESET_INSTFMT}"

SYSTEMD_LINK:${PN} += "${@compose_list_zip(d, 'STOP_FMT', 'OBMC_HOST_INSTANCES', 'OBMC_CHASSIS_INSTANCES')}"
SYSTEMD_LINK:${PN} += "${@compose_list_zip(d, 'RESET_FMT', 'OBMC_HOST_INSTANCES', 'OBMC_CHASSIS_INSTANCES')}"
