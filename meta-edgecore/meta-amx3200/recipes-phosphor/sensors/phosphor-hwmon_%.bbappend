FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

NAMES = " \
        bus@1e78a000/i2c-bus@80/sys_fpga@60 \
        bus@1e78a000/i2c-bus@100/fancpld@33 \
        bus@1e78a000/i2c-bus@180/lm75_1@4a \
        bus@1e78a000/i2c-bus@180/lm75_2@4b \
        bus@1e78a000/i2c-bus@180/lm75_3@4d \
        bus@1e78a000/i2c-bus@180/lm75_4@4e \
        bus@1e78a000/i2c-bus@280/ucd9090@34 \
        bus@1e78a000/i2c-bus@380/psu_1@58 \
        bus@1e78a000/i2c-bus@400/psu_2@58 \
        "
ITEMSFMT = "ahb/apb/{0}.conf"

ITEMS = "${@compose_list(d, 'ITEMSFMT', 'NAMES')}"

ENVS = "obmc/hwmon/{0}"
SYSTEMD_ENVIRONMENT_FILE:${PN}:append = "${@compose_list(d, 'ENVS', 'ITEMS')}"


