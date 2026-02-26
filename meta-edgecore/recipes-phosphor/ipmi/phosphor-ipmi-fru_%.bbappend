FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI += "file://0001-Support-TLVinfo-detect-and-convert-it-into-FRU-forma.patch \
            file://0002-add_update_value_to_frudata_api.patch \
            file://0003-add_frudata_decode_6bit_api.patch \
            file://0004-add-cpuboard_hw-version_from_sysfs.patch \
            file://0005-eeprom-size-larger-avoid-using-ftell.patch \
            file://0006-add_read_bmc_eeprom_fru_info.patch \
            file://0007-adjust_API_for_checking_fru_header_format.patch \
            file://0008_add_fru_self_test.patch \
            file://0009_add_fru_sel_log.patch \
            file://0010-Remove-get-revision-from-fpga-sysfs.patch \
           "
