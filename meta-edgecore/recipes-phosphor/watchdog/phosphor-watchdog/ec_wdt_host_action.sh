app_name=$0

usage_show() {
    echo $app_name [action: hard_reset/shutdown/power_cycle]
    exit 1
}

action_hard_reset() {
    busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
        xyz.openbmc_project.State.Host RestartCause s \
        xyz.openbmc_project.State.Host.RestartCause.WatchdogTimer
    busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
        xyz.openbmc_project.State.Host RequestedHostTransition s \
        xyz.openbmc_project.State.Host.Transition.ForceWarmReboot
}

action_shutdown() {
    busctl set-property xyz.openbmc_project.Ipmi.Internal.SoftPowerOff /xyz/openbmc_project/ipmi/internal/soft_power_off \
        xyz.openbmc_project.Ipmi.Internal.SoftPowerOff ResponseReceived s \
        xyz.openbmc_project.Ipmi.Internal.SoftPowerOff.HostResponse.HostShutdown

    soft_result=$?
    if [ $soft_result -eq 0 ]; then
        echo Soft off is running
    else
        if [ ! -d /run/openbmc ]; then
            mkdir /run/openbmc
        fi
        echo y > /run/openbmc/host@0-request
        busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
            xyz.openbmc_project.State.Host RestartCause s \
            xyz.openbmc_project.State.Host.RestartCause.WatchdogTimer
        busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
            xyz.openbmc_project.State.Host RequestedHostTransition s \
            xyz.openbmc_project.State.Host.Transition.Off
    fi
}

action_power_cycle() {
    if [ ! -d /run/openbmc ]; then
        mkdir /run/openbmc
    fi

    echo y > /run/openbmc/host@0-request
    busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
        xyz.openbmc_project.State.Host RestartCause s \
        xyz.openbmc_project.State.Host.RestartCause.WatchdogTimer
    busctl set-property xyz.openbmc_project.State.Host /xyz/openbmc_project/state/host0 \
        xyz.openbmc_project.State.Host RequestedHostTransition s \
        xyz.openbmc_project.State.Host.Transition.Reboot
        #requirement from edgecore, need Synchronous start cpu and mac
        #so power cycle behavior is different than ipmi sepc.
        #wait 5 seconds, for service to power off cpu
        sleep 5
        #then warm reset mac
        control_dev_power.sh warm_reset_mac
}

if [ $# -ne 1 ]; then
    usage_show
fi

action_name=$1

case $action_name in
hard_reset)
    action_hard_reset
    ;;
shutdown)
    action_shutdown
    ;;
power_cycle)
    action_power_cycle
    ;;
*)
    usage_show
esac
