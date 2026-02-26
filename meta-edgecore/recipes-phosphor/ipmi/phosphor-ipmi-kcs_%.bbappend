# KCS1/2/3/4: LPC-KCS
# KCS6/7/8/9: PCIe-KCS

KCS_DEVICE = " \
    ipmi-kcs3 \
"

SYSTEMD_SERVICE:${PN} = " \
    ${PN}@ipmi-kcs3.service \
"

