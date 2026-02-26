/*
 * ec_sysled_fpga.h - The led driver header file for Edge-core system fpga.
 *
 * Copyright 2023-present Edge-core. All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#include <linux/leds.h>
#include <linux/of.h>
#include <linux/of_device.h>

#define FPGA_REG_SYS_LED_BASE  0x80

enum fpga_color_index {
    fpga_blue = 0,
    fpga_green,
    fpga_red,
    fpga_colors_num
};

enum fpga_systemleds_index {
    fpga_led_psu = 0,
    fpga_led_location,
    fpga_led_fan,
    fpga_led_diag,
    fpga_leds_num
};
#define NUMBER_OF_SYSTEM_LEDS  fpga_leds_num

enum fpga_led_polarity {
    FPGA_LED_ACT_LO   = 0x0,
    FPGA_LED_ACT_HI  = 0x1,
};

enum fpga_led_color {
    FPGA_LED_COLOR_OFF   = 0x0,
    FPGA_LED_COLOR_GREEN  = 0x1,
    FPGA_LED_COLOR_AMBER = 0x02,
    FPGA_LED_COLOR_NUM,
    FPGA_LED_COLOR_BLUE   = 0x0,
    FPGA_LED_COLOR_CYAN  = 0x0,
    FPGA_LED_COLOR_RED  = 0x0,
    FPGA_LED_COLOR_MAGENTA  = 0x0,
    FPGA_LED_COLOR_YELLOW  = 0x0,
    FPGA_LED_COLOR_WHITE = 0x0,
    FPGA_LED_COLOR_ORANGE = 0x0
};

#define FPGA_LED_POLARITY_SYSTEM FPGA_LED_ACT_HI
#define FPGA_LED_COLOR_INIT     FPGA_LED_COLOR_OFF
#define FPGALED_BRIGHT_MAX      FPGA_LED_COLOR_NUM

#define FPGA_SYSTEM_LED_BITS   2
#define FPGA_SYSTEM_LED_BITBASK ((1 << FPGA_SYSTEM_LED_BITS) - 1)

#define EC_FPGA_BLINK_RATE_MS  250

#define EC_LEDS_SHUTDOWN    1
#define EC_LEDS_READ_ONLY   2
#define EC_LEDS_NO_TIMER    4
#define EC_LEDS_ACTIVE_LOW  8

#define LED_SYSFPGA_REG_BIT(x, y)              ((y) << (x))

struct fpga_system_led {
    struct i2c_client *client;
    char name[12];
    u8 id;
    u8 ledbits;
    u32 reg_offset;
    u32 reg_bit;
    u32 ledmask;
    u32 ec_leds_flag;
    struct led_classdev ldev;
    enum fpga_led_polarity polarity;
    enum fpga_led_color color;
    enum fpga_led_color color_display;
    enum fpga_led_color color_shutdown;
    const char *default_trigger;
};
#define ldev_to_systemled(c)       container_of(c, struct fpga_system_led, ldev)

struct ec_sys_fpga_data_seudo {
    struct i2c_client *client;
    struct mutex update_lock;
};

int fpga_system_led_configure(struct i2c_client *client, struct device_node *node,
        struct fpga_system_led sys_leds[], int led_num);
void ec_sys_led_shutdown(struct fpga_system_led sys_leds[], int led_num);
