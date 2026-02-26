FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://0001-led-sysfs-set-brightness.patch \
            file://0002-Fix-performance-move-const-arg.patch \
            file://0003-Fix-incorrect-LED-initial-value.patch \
           "
