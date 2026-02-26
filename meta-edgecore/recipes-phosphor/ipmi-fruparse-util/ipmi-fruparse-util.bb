# Copyright 2021-present Accton. All Rights Reserved.

SUMMARY = "IPMI FRU parse Utility"
DESCRIPTION = "Utility to parse IPMI FRU"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
TARGET_CC_ARCH += "${LDFLAGS}"

LIC_FILES_CHKSUM = "file://LICENSE;md5=a23a74b3f4caf9616230789d94217acb"

SRC_URI = "file://ipmi-fru-parser \
          "

S = "${WORKDIR}/ipmi-fru-parser"

do_build() {
  cd ${S}
  make
}

do_install() {
  bin="${D}/usr/local/bin"
  install -d ${bin}
  install -m 0755 ipmi-fruparse-util ${bin}/ipmi-fruparse-util
}

FILES:${PN} = "/usr/local/bin"

INHIBIT_PACKAGE_DEBUG_SPLIT = "1"
INHIBIT_PACKAGE_STRIP = "1"
