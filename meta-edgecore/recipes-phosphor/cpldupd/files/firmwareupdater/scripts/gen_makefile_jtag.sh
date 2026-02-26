#Using echo grep, awk

ret=0

if [ ! -e ${TOPDIR}/.config.board ];then
    echo "File ${TOPDIR}/.config.board not exist"
    exit 1
fi

#generate ${TOPDIR}/jtags/Makefile
JTAG_FILES=$(cat ${TOPDIR}/.config.board | grep 'Jtag=' | awk -F= '{printf $2 " "}')

for jtag_file in $JTAG_FILES;do
    if [ ! -e "${TOPDIR}/jtags/${jtag_file}" ];then
        echo "File $jtag_file not exist"
        ret=1
    fi
done

if [ $ret -eq 1 ];then
    exit 1
fi

if [ -e ${TOPDIR}/jtags/Makefile ];then
    rm ${TOPDIR}/jtags/Makefile
fi

echo 'SUBDIRS:=' >> ${TOPDIR}/jtags/Makefile
echo 'SRCS:=gen_device.c' >> ${TOPDIR}/jtags/Makefile

for jtag_file in $JTAG_FILES; do
    echo "SRCS+=${jtag_file}" >> ${TOPDIR}/jtags/Makefile
done

echo 'include $(TOPDIR)/subdir.mk' >> ${TOPDIR}/jtags/Makefile
echo 'include $(TOPDIR)/depend.mk' >> ${TOPDIR}/jtags/Makefile
