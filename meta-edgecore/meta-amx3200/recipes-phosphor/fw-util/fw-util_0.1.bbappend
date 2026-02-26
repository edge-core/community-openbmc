# Copyright 2021-present Accton. All Rights Reserved.
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

SRC_URI =+ "file://mb_lib \
            file://platform_fru_list \
           "

do_install:append() {
  list="${D}${sysconfdir}/fru_list"
  lib_list=$(echo ${WORKDIR}/*lib)

  for f in $lib_list
  do
      f=${f##*/}
      install -m 655 ${WORKDIR}/${f} ${lib}/${f}
  done

  cp -rfv ${WORKDIR}/platform_fru_list/* ${list}
}

addtask do_install_prepare after do_patch before do_configure
