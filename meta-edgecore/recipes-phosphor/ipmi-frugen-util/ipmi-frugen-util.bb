# Copyright 2020-present Accton. All Rights Reserved.

SUMMARY = "IPMI FRU Generator Utility"
DESCRIPTION = "Utility to generate IPMI FRU binary"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"

LIC_FILES_CHKSUM = "file://README.md;beginline=5;endline=7;md5=e9dc6352a00dfe684f975f8534c65f7f"
inherit cmake

SRC_URI = "git://github.com/ipmitool/frugen;branch=master;protocol=https \
           file://ipmi-frugen-util \
          "

PV = "0.1+git${SRCPV}"
SRCREV = "b043fef77999ce7df221e043428f47e78e30e288"

S = "${WORKDIR}/git"

RDEPENDS:${PN} += "bash"

do_build() {
  cd ${S}
  cmake .
  make
}

do_install() {
  bin="${D}/usr/local/bin"
  install -d ${bin}
  install -m 0755 frugen-static ${bin}/frugen
  install -m 0755 ../ipmi-frugen-util ${bin}/ipmi-frugen-util
}

FILES:${PN} = "/usr/local/bin"

INHIBIT_PACKAGE_DEBUG_SPLIT = "1"
INHIBIT_PACKAGE_STRIP = "1"
