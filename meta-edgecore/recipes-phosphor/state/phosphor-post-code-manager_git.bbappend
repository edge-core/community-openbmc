FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "  \
             file://0001-Change-file-when-post-code-is-2.patch \
             file://0002-Use-JSON-serialization-instead-of-binary.patch \
             file://0003-change-to-milliseconds.patch \
             file://0004-change-PostCode-to-hex.patch \
             file://meson_options.txt \
           "

do_configure:prepend() {
    cp ${WORKDIR}/meson_options.txt ${WORKDIR}/git/
}
