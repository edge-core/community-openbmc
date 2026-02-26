/****************************************************************************
  * Copyright 2020 EDGE-CORE Corp.
  *
  * This program is free software; you can redistribute it and/or modify
  * it under the terms of the GNU General Public License as published by
  * the Free Software Foundation; either version 2 of the License, or
  * (at your option) any later version.
  *
  *  Description:
  *      This daemon is monitor fan & thermal sensor, then using fan policy
  *  and thermal policy to control fan speed or shutdown mainboard when
  *  temperature is too high.
  *
  *  First version: 2020/03/10
  *         Author: Michael Shih
  ******************************************************************************/
#ifndef _EC_FAN_CTRL_HEADER_

/*Customer define*/
#define FAN_NUMBER_MAX  	5
#define LEVEL_MAX               8
#define PWM_MAX                 15
#define FULL_PWM_MAX            PWM_MAX
#define TEMP_SCALE              1

#define SYS_HWMON_PATH_FMT  	"/sys/class/hwmon/hwmon%d/"
#define SYS_I2C_DEV_PATH_FMT	"/sys/bus/i2c/devices/%d-00%x/hwmon/"
#define WATCHDOG_DEV		"/dev/watchdog0"
#define WTD_TIMEOUT		60

#define fan_i2c_bus           1
#define fan_i2c_addr          0x33
#define fpga_i2c_bus          0
#define fpga_i2c_addr         0x60
#define DBUS_PATH_MAXLEN      80

#define SLEEP_TIME     5

enum THERMAL_CHECK_STATUS
{
    THERMAL_SENSOR_ERROR = -1,
    THERMAL_SENSOR_NORMAL,
    THERMAL_SENSOR_ABNORMAL,
};

typedef struct temp_level_threshold {
    int id;
    int fall_temp;
    int rise_temp;
} temp_level_threshold_t;

typedef struct temp_sensor_threshold {
    char sensorName[40];
    temp_level_threshold_t  level_threshold[LEVEL_MAX];
} temp_sensor_threshold_t;

#define  PERSISTENT_DATA_START_I2C_SCAN  1
#define  PERSISTENT_DATA_STOP_I2C_SCAN   2
#define  PERSISTENT_DATA_START_FAN_CTRL  3
#define  PERSISTENT_DATA_STOP_FAN_CTRL   4

#define   MAX_LED_MEM   3
#define   LED_MEM_FAULT  0
#define   LED_MEM_NORMAL 1
#define   LED_MEM_ERROR  2
#define   SYS_LED_FAN_OFF   0
#define   SYS_LED_FAN_NOOP 1
#define   SYS_LED_FAN_OPER 2
#define   SYS_LED_FAN_ERROR 3
#define   SHUTDOWN_RETRY_TIMES  2
#define   SHUTDOWN_TYPE_ABSOLUTE   0
#define   SHUTDOWN_TYPE_NO_SENSOR  1
#define   SHUTDOWN_TYPE_HI_TEMP    2
#define   SHUTDOWN_TYPE_LO_TEMP    3

#define _WITH_SHUTDOWN_

#endif
