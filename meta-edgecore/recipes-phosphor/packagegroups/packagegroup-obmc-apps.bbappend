RDEPENDS:${PN}-extras:append = " boot-info \
                                 eeprom-util \
                                 fw-util \
                                 gpiocli \
                                 phytool \
                                 phosphor-misc-usb-ctrl \
                                 usb-control \
                                 ipmi-frugen-util \
                                 ipmi-fruparse-util \
                                 jbi \
                                 cpldupdate \
                                 cpldupdate-jtag \
                                 libcpldupdate-dll-echo \
                                 libcpldupdate-dll-gpio \
                                 libcpldupdate-dll-ast-jtag \
                                 phosphor-ipmi-ipmb \
                               "

RDEPENDS:${PN}-extras:remove = "obmc-ikvm"
RDEPENDS:${PN}-fan-control:remove = "phosphor-fan-monitor phosphor-fan-control"
RDEPENDS:${PN}-inventory:remove = "phosphor-fan-presence-tach"