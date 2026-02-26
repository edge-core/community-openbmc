#
#POSIX not support '==' for string comparison, use '=' instead
#POSIX not support '{}' for string concatenation, use '${str1}str2' instead
#$1,$2=CFGFILE, config.mk
. $1
. $2

DEVICE_FILE=${TOPDIR}/jtags/gen_device.c

generate_device_file() {

    local index=0
    local extern_type
    local extern_jtag
    local dev_struct

    #clear device file
    rm -f $DEVICE_FILE

    eval devname='$'DEV${index}_Name
    eval devtype='$'DEV${index}_Type
    eval devjtag='$'DEV${index}_Jtag
    devjtag=${TOPDIR}/jtags/${devjtag}
    eval devconf='$'DEV${index}_Conf
    eval devmsgs='$'DEV${index}_Msgs

    while [ "$devname" != "" ];do

#check device name
        if [ "$(printf "${dev_struct}" | grep \"${devname}\")" = "" ];then
            dev_struct="${dev_struct}\t{\n\t\t\"$devname\",\n"
        else
            printf "DEV${index}_Name $devname is duplicated\n"
            printf "${dev_struct}" 
            return 1
        fi

#check CPLD_Interface
        eval cfg_devtype='$'CONFIG_${devtype}
        if [ "$(printf "${dev_struct}" | grep CPLD_${devtype})" = "" ];then
            extern_type="${extern_type}extern struct CPLD_Interface CPLD_${devtype};\n"
        fi
        dev_struct="${dev_struct}\t\t&CPLD_${devtype},\n"

#check JTAG_Interface name
        if [ ! -e "${devjtag}" ];then
            printf "DEV${index}_Jtag ${devjtag} does not exist\n"
            printf "${dev_struct}" 
            return 1
        fi

        local intf_name=$(grep -oEi "struct\s+JTAG_Interface\s+.+" ${devjtag} | sed -n 's/struct\s\+JTAG_Interface\s\+\([^ =]\+\).*/\1/p')

        if [ "$intf_name" = "" ];then
            printf "can't find struct JTAG_Interface in file ${devjtag}\n"
            return 1
        else 
            #check duplicate 
            #if [ "$(printf "${dev_struct}" | grep $intf_name)" != "" ];then
            #    printf "DEV${index}_Jtag $intf_name is duplicated\n"
            #    return 1
            #fi
            extern_jtag="${extern_jtag}extern struct JTAG_Interface ${intf_name};\n"
            dev_struct="${dev_struct}\t\t&${intf_name},\n"
        fi

#check Configuration
        if [ "$devconf" != "" ];then

            local end_brace=""
            local conf_index=1
            while [ 1 -eq 1 ];do
                local conf_list=$(printf "$devconf" | awk -v n=$conf_index 'NR==n {printf "conf_name=%s\nconf_value=%s\n",$1,$2}')

                if [ "$conf_list" = "" ];then
                    dev_struct="${dev_struct}\t\tNULL"
                    break
                fi

                eval $conf_list
                dev_struct="${dev_struct}\t\t(struct CpldUpd_Config []){{ \"$conf_name\", $conf_value,\n"
                end_brace="${end_brace}}}"

                conf_index=$(($conf_index+1))
            done
            dev_struct="${dev_struct}${end_brace},\n"
        else
            dev_struct="${dev_struct}\t\tNULL,\n"
        fi

#check Message
        if [ "$devmsgs" != "" ];then
            devmsgs=$(printf "$devmsgs" | awk '{printf "\t\t\""''$0''"\\\\n\""''"\\\\"''"\n"}') #to create form "${MESSAGE}\n"\ 
            dev_struct="${dev_struct}${devmsgs}\n\t\t\"\",\n"
        else
            dev_struct="${dev_struct}\t\t\"\",\n"
        fi

        #last brace
        dev_struct="${dev_struct}\t},\n"
        index=$(($index+1))
        eval devname='$'DEV${index}_Name
        eval devtype='$'DEV${index}_Type
        eval devjtag='$'DEV${index}_Jtag
        devjtag=${TOPDIR}/jtags/${devjtag}
        eval devconf='$'DEV${index}_Conf
        eval devmsgs='$'DEV${index}_Msgs
    done

    printf '#include "cpldupd_device.h"\n' >> $DEVICE_FILE
    printf '#include "cpldupdif.h"\n' >> $DEVICE_FILE

    printf "$extern_type" >> $DEVICE_FILE
    printf "$extern_jtag" >> $DEVICE_FILE
    printf "struct CpldUpd_Device cpldupd_devices[]=\n{\n" >> $DEVICE_FILE
    printf "$dev_struct" >> $DEVICE_FILE
    printf '};' >> $DEVICE_FILE

    printf "\n\n" >> $DEVICE_FILE
    printf "int cpldupd_devices_num=sizeof(cpldupd_devices)/sizeof(struct CpldUpd_Device);" >> $DEVICE_FILE
}

generate_device_file
