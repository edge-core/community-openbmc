#! /bin/bash
#
# Copyright 2021-present Accton. All Rights Reserved.
#


PATH=/sbin:/bin:/usr/sbin:/usr/bin

TTY_DEVICE=ttyS4

orig_bootargs=$(fw_printenv | grep bootargs)
orig_bootargs=${orig_bootargs#*=}
orig_tty=$(echo "$orig_bootargs" | cut -d "=" -f 2 | cut -d "," -f 1)
bootargs=${orig_bootargs/$orig_tty/$TTY_DEVICE}
if [[ ${bootargs} = *copy-files-to-ram* ]] || 
   [[ ${bootargs} = *copy-base-filesystem-to-ram* ]]; then
    fw_setenv bootargs "$bootargs"
else
    fw_setenv bootargs "$bootargs copy-files-to-ram copy-base-filesystem-to-ram"
fi

echo "Correct bootargs for BMC."
