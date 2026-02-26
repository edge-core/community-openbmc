# Copyright 2021-present Accton. All Rights Reserved.

SUMMARY = "Firmware Utility"
DESCRIPTION = "Utility to upgrade firmware and to display firmware version of various components in the system"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://fw-util;beginline=2;endline=5;md5=784802501161000cd8774bec7b55002a"

SRC_URI =+ "file://fw-util \
            file://dcscm_lib \
            file://common_lib \
            file://print_fru_comp_lib \
            file://fru_list \
            "

S = "${WORKDIR}"

RDEPENDS:${PN} += "bash"

do_install() {
  bin="${D}/usr/local/bin"
  lib="${D}/usr/local/lib"
  list="${D}${sysconfdir}/fru_list"
  install -d ${bin}
  install -d ${lib}
  install -d ${list}
  install -m 755 ${WORKDIR}/fw-util ${bin}/fw-util

  lib_list=$(echo ${WORKDIR}/*lib)
  for f in $lib_list
  do
      f=${f##*/}
      install -m 655 ${WORKDIR}/${f} ${lib}/${f}
  done

  cp -rfv ${WORKDIR}/fru_list/* ${list}
}

FILES:${PN} += "${prefix}/local/bin ${prefix}/local/lib ${sysconfdir}/fru_list "
