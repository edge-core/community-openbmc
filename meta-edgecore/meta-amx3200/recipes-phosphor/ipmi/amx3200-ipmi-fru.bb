SUMMARY = "amx3200 EEPROM"
PR = "r1"
LICENSE = "Apache-2.0"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/files/common-licenses/Apache-2.0;md5=89aea4e17d99a7cacdbeed46a0096b10"

inherit obmc-phosphor-systemd

S = "${WORKDIR}"

FRU_EEPROM_SRV = "fru-eeprom.service"
SYSTEMD_SERVICE:${PN} += "${FRU_EEPROM_SRV}"
SYSTEMD_ENVIRONMENT_FILE:${PN} += "obmc/eeproms/system/motherboard"
