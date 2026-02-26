FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

SRC_URI += "file://0001-Not-to-clean-association-when-resolved-true.patch \
            file://0002-Check-Log-Full-State.patch \
            file://0003-Limit-entryid-to-65535.patch \
            file://0004-Restore-Entryid-to-lastest-timestamp.patch \
           "
