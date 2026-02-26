#Using echo grep, awk

ret=0

if [ ! -e ${TOPDIR}/.config.board ];then
    echo "File ${TOPDIR}/.config.board not exist"
    exit 1
fi

#generate ${TOPDIR}/chips/Makefile
CHIP_FILES=$(cat ${TOPDIR}/.config.board | grep 'Type=' | awk -F= '{printf $2 " "}')
SUBDIR_LIST=""
for chip_file in $CHIP_FILES;do

    if [ "${chip_file}" = "ALTERA" ];then
        chip_dir="altera"
    elif [ "${chip_file}" = "LATTICE" ];then
        chip_dir="lattice/jtag"
    elif [ "${chip_file}" = "MACHXO3" ];then
        chip_dir="lattice/message"
    elif [ "${chip_file}" = "MACHXO3_ASC" ];then
        chip_dir="lattice/message"
    elif [ "${chip_file}" = "MICROSEMI" ];then
        chip_dir="microsemi"
    elif [ "${chip_file}" = "XILINX" ];then
        chip_dir="xilinx"
    else
        echo "Unknown type $chip_file"
        echo "Avaliable type: ALTERA|LATTICE|MACHXO3|MACHXO3_ASC|MICROSEMI|XILINX"
        ret=1
    fi

    if [ "$(echo $SUBDIR_LIST | grep ${chip_dir})" = "" ];then
        if [ "${SUBDIR_LIST}" != "" ];then
            SUBDIR_LIST="${SUBDIR_LIST} ${chip_dir} "
        else
            SUBDIR_LIST="${chip_dir} "
        fi
	echo "$SUBDIR_LIST"
    fi
done

if [ $ret -eq 1 ];then
    exit 1
fi

if [ -e ${TOPDIR}/chips/Makefile ];then
    rm ${TOPDIR}/chips/Makefile
fi

echo "SUBDIRS:=${SUBDIR_LIST}" >> ${TOPDIR}/chips/Makefile
echo 'include $(TOPDIR)/subdir.mk' >> ${TOPDIR}/chips/Makefile
