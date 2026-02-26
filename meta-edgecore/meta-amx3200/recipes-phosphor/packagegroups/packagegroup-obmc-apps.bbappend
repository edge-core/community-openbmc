RDEPENDS:${PN}-extras:append = " tcpdump \
                                 post-boot \
                                 amx3200-ipmi-fru \
                                 phosphor-hwmon \
                                 psu-state-monitor \
                                 amx3200-fan-control \
                               "

RDEPENDS:${PN}-extras:remove = " dbus-sensor \
                               "
RDEPENDS:${PN}:remove = " dbus-sensor \
                               "
