# Copyright 2021-present Accton. All Rights Reserved.

SUMMARY = "EEPROM Utility"
DESCRIPTION = "Utility to dump eeprom and to do write protect of eeprom"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://eeprom-util;beginline=4;endline=16;md5=c5df8524e560f89f6fe75bb131d6e14d"

SRC_URI =+ "file://eeprom-util \
            file://bmc_eeprom_lib \
            file://common_eeprom_lib \
            file://print_eeprom_comp_lib \
            file://eeprom_list \
            "

S = "${WORKDIR}"

RDEPENDS:${PN} += "bash"

do_install() {
  bin="${D}/usr/local/bin"
  lib="${D}/usr/local/lib"
  list="${D}${sysconfdir}/eeprom_list"
  install -d ${bin}
  install -d ${lib}
  install -d ${list}
  install -m 755 ${WORKDIR}/eeprom-util ${bin}/eeprom-util

  lib_list=$(echo ${WORKDIR}/*lib)
  for f in $lib_list
  do
      f=${f##*/}
      install -m 655 ${WORKDIR}/${f} ${lib}/${f}
  done

  cp -rfv ${WORKDIR}/eeprom_list/* ${list}
}

FILES:${PN} += "${prefix}/local/bin ${prefix}/local/lib ${sysconfdir}/eeprom_list "
