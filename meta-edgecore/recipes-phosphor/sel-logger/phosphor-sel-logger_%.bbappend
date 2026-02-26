FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"

PACKAGECONFIG:append = "send-to-logger \
                        log-alarm \
                        log-watchdog \
                       "

SRC_URI += " file://0001-add-sel-create-critical-event.patch \
             file://threshold_alarm_event_monitor_filter.hpp \
           "

do_compile:prepend () {
  cp ${WORKDIR}/threshold_alarm_event_monitor_filter.hpp ${WORKDIR}/git/include/threshold_alarm_event_monitor_filter.hpp
}
