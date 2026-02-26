#pragma once

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/inotify.h>
#include <unistd.h>
#include <iostream>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include "leds_sysfs_names.hpp"
#include <phosphor-logging/elog-errors.hpp>
#include "ledlayout.hpp"
#include "utils.hpp"

using namespace phosphor::logging;

namespace phosphor
{
namespace led
{

constexpr auto LED_CTRL_MODE_FILE = "/run/initramfs/rw/cow/edgecore/led_ctrl_mode";
constexpr auto LED_CTRL_MODE_PATH = "/run/initramfs/rw/cow/edgecore";
constexpr auto LED_WATCHER_FILE = "led_ctrl_mode";

#define  SYS_LEDS_PATH_FMT  "/sys/class/leds/%s/brightness"
#define  SYS_LEDS_BLINK_PATH_FMT  "/sys/class/leds/%s/trigger"

int map_obmc_color2_physical(Layout::Color color)
{
    switch( color ){
    case Layout::Color::Red :
        return 4;
    case Layout::Color::Green :
        return 2;
    case Layout::Color::Blue :
        return 1;
    case Layout::Color::Yellow :
        return 6;
    case Layout::Color::Cyan :
        return 3;
    case Layout::Color::Magenta :
        return 5;
    case Layout::Color::Amber :
        return 8;
    case Layout::Color::Orange :
        return 9;
    case Layout::Color::White :
        return 7;
    case Layout::Color::Unknown :
    default:
        return 0;
    }
}

int get_led_ctrl_mode(void)
{
    int local_LedMode;

    FILE *io = fopen(LED_CTRL_MODE_FILE, "r");
    if( !io ){
        return -1;
    }
    int ret = std::fscanf(io, "%d", &local_LedMode);
    fclose(io);

    if( ret > 0 ){
        return local_LedMode;
    }
    else{
        return -1;
    }
}

int lightColorLED(const char* led_type, int led_value)
{
    char path[56];

    sprintf(path, SYS_LEDS_PATH_FMT, led_type);

    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%d\n", led_value);
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
}

int triggerActionLED(const char* led_type, int blink)
{
    char path[56];

    sprintf(path, SYS_LEDS_BLINK_PATH_FMT, led_type);

    FILE *io = fopen(path, "w");
    if( !io ){
        return -1;
    }
    int ret = std::fprintf(io, "%s\n", blink ? "timer" : "none");
    fclose(io);
    if( ret > 0 ){
        return 0;
    }
    else{
        return -1;
    }
}

void turnoffLEDs(void)
{
    int i = 0;
    for( i=0; Led_Names[i]; ++i ){
        triggerActionLED(Led_Names[i], 0);
        lightColorLED(Led_Names[i], 0);
    }
}

int find_led_name_index(const char *chk_name)
{
    int i = 0;
    for( i=0; Led_Names[i]; ++i ){
        if( !strcmp(Led_Names[i], chk_name) ){
            return i;
        }
    }
    return -1;
}

int get_ctrl_leds_number(void)
{
    int i = 0;

    while( Led_Names[++i] ){ }

    return i;
}

void refresh_physical_leds(ActionSet& ledsAssert)
{
    if (ledsAssert.size())
    {
        for (const auto& it : ledsAssert)
        {
            int led_idx = find_led_name_index(it.name.c_str());
            if (led_idx < 0 ){
                continue;
            }
            if (it.action == Layout::Action::Blink)
            {
                triggerActionLED(Led_Names[led_idx], 1);
            }
            lightColorLED(Led_Names[led_idx], map_obmc_color2_physical(it.color));
        }
    }
}

/** @class CtrlMode
 *  @brief Manages group of LEDs and applies action on the elements of group
 */
class CtrlMode
{
  public:
    CtrlMode(Manager& manager, int localLedMode) :
          _path_file(LED_CTRL_MODE_FILE),
          _path(LED_CTRL_MODE_PATH),
          _watch_file(LED_WATCHER_FILE),
          _manager(manager)
    {
        _manager.localLedMode = localLedMode ? true : false;
        _manager.ctrlLeds.assign(Led_Names, Led_Names + get_ctrl_leds_number());
    }

    void file_watcher(void)
    {
        int fd, poll_num;
        int wd;
        nfds_t nfds;
        struct pollfd fds[2];

        fd = inotify_init1(IN_NONBLOCK);
        if (fd == -1) {
            exit(EXIT_FAILURE);
        }
        wd = inotify_add_watch(fd, _path.c_str(), IN_MODIFY);
        if (wd == -1) {
            close(fd);
            exit(EXIT_FAILURE);
        }

        nfds = 1;

        fds[0].fd = fd;                 /* Inotify input */
        fds[0].events = POLLIN;

        while (1) {
            poll_num = poll(fds, nfds, -1);
            if (poll_num == -1) {
                if (errno == EINTR)
                    continue;
                perror("poll");
                close(fd);
                exit(EXIT_FAILURE);
            }

            if (poll_num > 0) {
                if (fds[0].revents & POLLIN) {
                    handle_events(fd);
                }
            }
        }
        close(fd);
    }

  private:
    std::string _path_file;
    std::string _path;
    std::string _watch_file;
    Manager& _manager;
    void handle_events(int fd);
};

void CtrlMode::handle_events(int fd)
{
    char buf[4096]
           __attribute__ ((aligned(__alignof__(struct inotify_event))));
    const struct inotify_event *event;
    ssize_t len;

    for (;;) {
        len = read(fd, buf, sizeof(buf));
        if (len == -1 && errno != EAGAIN) {
            exit(EXIT_FAILURE);
        }
        if (len <= 0)
            break;

        for (char *ptr = buf; ptr < buf + len;
               ptr += sizeof(struct inotify_event) + event->len) {

            event = (const struct inotify_event *) ptr;

            if( strcmp(basename((char*)event->name), _watch_file.c_str()) ){
                continue;
            }

            if (event->mask & IN_MODIFY){
                int curr_mode = get_led_ctrl_mode();
                if( (curr_mode > 1) || (curr_mode < 0) ){
                    continue;
                }
                if( curr_mode && (_manager.localLedMode == false) ){
                    turnoffLEDs();
                    ActionSet ledsAssert;

                    _manager.localLedMode = true;
                    /* get current active asserted led actions from led-manager currentState */
                    _manager.getCurrentLEDs(ledsAssert);
                    refresh_physical_leds(ledsAssert);
                }
                else if( !curr_mode && (_manager.localLedMode == true) ){
                    turnoffLEDs();
                    _manager.localLedMode = false;
                }
            }
        }
    }
}

void ctrlmode_thread(Manager& manager)
{
    int led_mode_ = get_led_ctrl_mode();
    CtrlMode ctrmode(manager, led_mode_);
    ctrmode.file_watcher();
}

} // namespace led
} // namespace phosphor
