# Copyright 2021-present Accton. All Rights Reserved.

SUMMARY = "Firmware Utility"
DESCRIPTION = "Utility to upgrade firmware and to display firmware version of various components in the system"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://boot_info.sh;beginline=4;endline=16;md5=5788319924779639da748b637bdb8ca7"

SRC_URI =+ "file://boot_info.sh \
            file://bios_boot_lib \
            file://bios_boot_lib_bdx \
            file://bmc_boot_lib \
            file://bmc_boot_lib_aspeed \
            "

S = "${WORKDIR}"

RDEPENDS:${PN} += "bash"

do_install() {
  bin="${D}/usr/local/bin"
  lib="${D}/usr/local/lib"
  install -d ${bin}
  install -d ${lib}
  install -m 755 ${WORKDIR}/boot_info.sh ${bin}/boot_info.sh

  lib_list=$(echo ${WORKDIR}/*lib)
  for f in $lib_list
  do
      f=${f##*/}
      install -m 655 ${WORKDIR}/${f} ${lib}/${f}
  done
}

FILES:${PN} += "${prefix}/local/bin ${prefix}/local/lib "
