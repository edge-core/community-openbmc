FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI:append = " file://fw_env_ast2600_nor.config \
                   file://amx3200.cfg \
                 "

ENV_CONFIG_FILE = "fw_env_ast2600_nor.config"
