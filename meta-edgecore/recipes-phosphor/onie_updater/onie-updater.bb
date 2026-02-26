SUMMARY = "A basic image updater for ONIE"

LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COREBASE}/meta/COPYING.MIT;md5=3da9cfbcb788c80a0384361b4de20420"

PN = 'onie-updater'
PV = '1'

SRC_URI = "file://build_bmc_updater \
           file://installer/        \
          "

do_ecupdater() {
    echo "The machine is ${MACHINE}"
    ONIE_MACHINE_NAME=`echo ${MACHINE} | sed 's/-/_/g'`

    if [ ! -d "${WORKDIR}/input" ]
    then
        echo "input/ folder doesn't exist. Creating now"
        mkdir ${WORKDIR}/input
    else
        echo "clear all old files."
        rm -rf ${WORKDIR}/input/*
        rm -rf ${WORKDIR}/installer/install.sh
    fi

    cp ${DEPLOY_DIR_IMAGE}/obmc-phosphor-image-${MACHINE}.static.mtd.tar ${WORKDIR}/input/
    cp ${WORKDIR}/installer/install_normal.sh ${WORKDIR}/installer/install.sh
    chmod 755 ${WORKDIR}/installer/*
    bash ${WORKDIR}/build_bmc_updater ${ONIE_MACHINE_NAME} ${WORKDIR} obmc-phosphor-image-${MACHINE}.static.mtd.tar

    cp ${DEPLOY_DIR_IMAGE}/obmc-phosphor-image-${MACHINE}.static.mtd ${WORKDIR}/input/
    cp ${WORKDIR}/installer/install_recovery.sh ${WORKDIR}/installer/install.sh
    chmod 755 ${WORKDIR}/installer/*
    IMAGE_VERSION=`cat ${WORKDIR}/input/machine.conf |grep image_version |awk -F "=" '{print $2}'`
    bash ${WORKDIR}/build_bmc_updater ${ONIE_MACHINE_NAME} ${WORKDIR} obmc-phosphor-image-${MACHINE}.static.mtd $IMAGE_VERSION

    #do deploy
    rm -rf ${DEPLOY_DIR_IMAGE}/*.updater
    mv ${WORKDIR}/output/*.updater ${DEPLOY_DIR_IMAGE}/
}

do_ecupdater_dcscm() {
    pfr_dir="pfr_images"
    echo "The machine is ${MACHINE}"
    ONIE_MACHINE_NAME=`echo ${MACHINE} | sed 's/-/_/g'`

    if [ ! -d "${WORKDIR}/input" ]
    then
        echo "input/ folder doesn't exist. Creating now"
        mkdir ${WORKDIR}/input
    else
        echo "clear all old files."
        rm -rf ${WORKDIR}/input/*
        rm -rf ${WORKDIR}/installer/install.sh
    fi

    cp ${DEPLOY_DIR_IMAGE}/${pfr_dir}/signed_cap.tar ${WORKDIR}/input/
    cp ${WORKDIR}/installer/install_dcscm.sh ${WORKDIR}/installer/install.sh
    chmod 755 ${WORKDIR}/installer/*
    bash ${WORKDIR}/build_bmc_updater ${ONIE_MACHINE_NAME} ${WORKDIR} signed_cap.tar

    #cp ${DEPLOY_DIR_IMAGE}/${pfr_dir}/bmc_signed_cap.bin ${WORKDIR}/input/
    #cp ${WORKDIR}/installer/install_recovery.sh ${WORKDIR}/installer/install.sh
    #IMAGE_VERSION=`cat ${WORKDIR}/input/machine.conf |grep image_version |awk -F "=" '{print $2}'`
    #bash ${WORKDIR}/build_bmc_updater ${ONIE_MACHINE_NAME} ${WORKDIR} bmc_signed_cap.bin $IMAGE_VERSION

    #do deploy
    rm -rf ${DEPLOY_DIR_IMAGE}/*.updater
    mv ${WORKDIR}/output/*.updater ${DEPLOY_DIR_IMAGE}/
}

addtask ecupdater after do_install
addtask ecupdater_dcscm after do_install
