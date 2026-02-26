# Copyright 2021-present Accton. All Rights Reserved.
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

SUMMARY = "Set up u-boot enviroment for BMC bootargs"
DESCRIPTION = "Set up u-boot enviroment for BMC bootargs"
SECTION = "base"
PR = "r1"
LICENSE = "GPL-2.0-only"
LIC_FILES_CHKSUM = "file://bmc-bootargs.sh;beginline=1;endline=4;md5=a2739719aedd457e03374341061a5548"

DEPENDS:append = " update-rc.d-native"

SRC_URI = "file://bmc-bootargs.sh \
           file://bmc-bootargs.service \
          "

S = "${WORKDIR}"

RDEPENDS:${PN} += "bash"

inherit systemd

do_install() {
  if [ -f bmc-bootargs ] && [ -s bmc-bootargs ]; then
    tty=$(head -n1 bmc-bootargs)
    sed -i "s/TTY_DEVICE=ttyS1/TTY_DEVICE=$tty/g" bmc-bootargs.sh
  fi

  localbindir="${D}/usr/local/bin"
  install -d ${localbindir}
  install -m 755 bmc-bootargs.sh ${localbindir}/bmc-bootargs.sh
  install -d "${D}${systemd_system_unitdir}"
  install -m 0644 bmc-bootargs.service ${D}${systemd_system_unitdir}/bmc-bootargs.service
}

FILES:${PN} = " ${sysconfdir} /usr/local"
FILES:${PN} += "${@bb.utils.contains('DISTRO_FEATURES', 'systemd', '${systemd_system_unitdir}', '', d)}"
SYSTEMD_SERVICE:${PN} = "bmc-bootargs.service"
