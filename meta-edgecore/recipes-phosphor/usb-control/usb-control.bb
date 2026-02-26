# Copyright 2014-present Facebook. All Rights Reserved.
#
# This program file is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the
# Free Software Foundation; version 2 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT
# ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
# FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
# for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program in a file named COPYING; if not, write to the
# Free Software Foundation, Inc.,
# 51 Franklin Street, Fifth Floor,
# Boston, MA 02110-1301 USA

SUMMARY = "Set up USB control features"
DESCRIPTION = "Sets up USB control features"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://usbcons.sh;beginline=5;endline=18;md5=0b1ee7d6f844d472fa306b2fee2167e0"

DEPENDS:append = " update-rc.d-native"

SRC_URI = "file://usbcons.sh \
           file://usbmon.sh \
           file://usbcons.service \
          "

RDEPENDS:${PN} += "bash"

S = "${WORKDIR}"

inherit systemd

do_install() {
  localbindir="${D}/usr/local/bin"
  install -d ${localbindir}
  install -m 755 usbcons.sh ${localbindir}/usbcons.sh
  install -m 755 usbmon.sh ${localbindir}/usbmon.sh
  install -d "${D}${systemd_system_unitdir}"
  install -m 0644 usbcons.service ${D}${systemd_system_unitdir}/usbcons.service
}

FILES:${PN} = " ${sysconfdir} /usr/local"
FILES:${PN} += "${@bb.utils.contains('DISTRO_FEATURES', 'systemd', '${systemd_system_unitdir}', '', d)}"
SYSTEMD_SERVICE:${PN} = "usbcons.service"
