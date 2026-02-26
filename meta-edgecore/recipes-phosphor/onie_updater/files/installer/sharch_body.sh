#!/bin/sh

#  Copyright (C) 2013-2014 Curt Brune <curt@cumulusnetworks.com>
#  Copyright (C) 2019 Accton Technology Corporation
#
#  SPDX-License-Identifier:     GPL-2.0

##
## ONIE Update Installer
## DO NOT remove the following line:
##   ONIE-UPDATER-COOKIE
##
## Shell archive template
##
## Strings of the form %%VAR%% are replaced during construction.
##

dump_info=no
quiet=no
args=":iq"
while getopts "$args" a ; do
    case $a in
        i)
            dump_info=yes
            ;;
        q)
            quiet=yes
            ;;
        *)
            ;;
    esac
done

[ "$quiet" = "no" ] && echo -n "Verifying image checksum ..."
sha1=$(sed -e '1,/^exit_marker$/d' "$0" | sha1sum | awk '{ print $1 }')

payload_sha1=%%IMAGE_SHA1%%

if [ "$sha1" != "$payload_sha1" ] ; then
    echo
    echo "ERROR: Unable to verify archive checksum"
    echo "Expected: $payload_sha1"
    echo "Found   : $sha1"
    exit 1
fi

[ "$quiet" = "no" ] && echo " OK."

tmp_dir=
clean_up() {
    if [ "$(id -u)" = "0" ] ; then
        umount $tmp_dir > /dev/null 2>&1
    fi
    rm -rf $tmp_dir
    exit $1
}

# Untar and launch install script in a tmpfs
cur_wd=$(pwd)
archive_path=$(realpath "$0")
tmp_dir=$(mktemp -d)
if [ "$(id -u)" = "0" ] ; then
    mount -t tmpfs tmpfs-installer $tmp_dir || clean_up 1
fi
cd $tmp_dir
[ "$quiet" = "no" ] && echo -n "Preparing image archive ..."
sed -e '1,/^exit_marker$/d' $archive_path | gzip -d -c - | tar xf - || clean_up 1
[ "$quiet" = "no" ] && echo " OK."
cd $cur_wd

if [ "$dump_info" = "yes" ] ; then
    cat $tmp_dir/accton_installer/machine.conf
    clean_up 0
fi

$tmp_dir/accton_installer/install.sh
rc="$?"
clean_up $rc
exit_marker
