FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://0028-MCTP-Daemon-D-Bus-interface-definition.patch \
            file://0032-update-meson-build-for-MCTP-interfaces.patch \
            file://0001-add-Custom-Field-3.patch \
            file://Host.interface.yaml \
            file://Physical.interface.yaml \
            file://SEL.errors.yaml \
            file://SEL.metadata.yaml \
            file://IPMI.interface.yaml \
            "

do_local_file_prepare() {
    cp ${WORKDIR}/Host.interface.yaml ${WORKDIR}/git/yaml/xyz/openbmc_project/State/Host.interface.yaml
    cp ${WORKDIR}/Physical.interface.yaml ${WORKDIR}/git/yaml/xyz/openbmc_project/Led/Physical.interface.yaml
    cp ${WORKDIR}/SEL.errors.yaml ${WORKDIR}/git/yaml/xyz/openbmc_project/Logging/SEL.errors.yaml
    cp ${WORKDIR}/SEL.metadata.yaml ${WORKDIR}/git/yaml/xyz/openbmc_project/Logging/SEL.metadata.yaml
    cp ${WORKDIR}/IPMI.interface.yaml ${WORKDIR}/git/yaml/xyz/openbmc_project/Logging/IPMI.interface.yaml

}
addtask do_local_file_prepare after do_unpack before do_patch