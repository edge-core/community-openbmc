/*
 * ec_sysled_fpga.c - The led driver for Edge-core system fpga.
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

#include <linux/i2c.h>
#include "ec_sysled_fpga.h"

#if 0
static const int customer_color_pallete[2][3] = {
   {0, 191, 255},  /* amber */
   {0, 165, 255}   /* orange */
};
#endif

static int check_same_value(int setval, s32 reg_val, int bit, int mask)
{
    if (( reg_val & LED_SYSFPGA_REG_BIT(bit, mask)) == LED_SYSFPGA_REG_BIT(bit, setval) ){
        return 1;
    }

    return 0;
}

static s32 set_reg_value(int setval, s32 reg_val, u8 bit, u8 mask)
{
    reg_val &= ~(LED_SYSFPGA_REG_BIT(bit, mask));
    reg_val |= LED_SYSFPGA_REG_BIT(bit, setval);

    return reg_val;
}

static int fpga_led_set_color(struct i2c_client *client, struct ec_sys_fpga_data_seudo *data,
                              struct fpga_system_led *led)
{
    u8 value, conv_val;

    mutex_lock(&data->update_lock);
    conv_val = (led->ec_leds_flag & EC_LEDS_ACTIVE_LOW) ? (~led->color) : led->color;
    value = i2c_smbus_read_byte_data(client, led->reg_offset);

    if( (check_same_value(conv_val, value, led->reg_bit, led->ledmask)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return 1;
    }

    i2c_smbus_write_byte_data(client, led->reg_offset,
        set_reg_value(conv_val & led->ledmask, value, led->reg_bit, led->ledmask));
    mutex_unlock(&data->update_lock);
    return 0;
}

static int systemled_set_brightness(struct led_classdev *led_cdev,
        enum led_brightness value)
{
    struct fpga_system_led *led = ldev_to_systemled(led_cdev);
    struct i2c_client *client;
    struct ec_sys_fpga_data_seudo *data;
    int rc;

    if( (enum fpga_led_color)value > FPGALED_BRIGHT_MAX ){
        return -EINVAL;
    }

    client = led->client;
    data = i2c_get_clientdata(client);
    led->color = value;

    if ( !test_bit(LED_BLINK_SW, &led_cdev->work_flags) ) {
        led->color_display = value;
    }
    else if( (value != FPGA_LED_COLOR_OFF) && (led->color_display != value) ) { /* trigger set heartbeat */
        led->color_display = value;
    }

    fpga_led_set_color(client, data, led);

    return 0;
}

static enum led_brightness systemled_get_brightness(struct led_classdev *led_cdev)
{
    struct fpga_system_led *led = ldev_to_systemled(led_cdev);

    return (enum led_brightness)led->color_display;
}

int fpga_system_led_configure(struct i2c_client *client, struct device_node *node,
        struct fpga_system_led sys_leds[], int led_num)
{
    int rc = 0, i = 0, j = 0;
    struct ec_sys_fpga_data_seudo *data;
    struct device_node *child;
    struct device_node *grandchild;
    u8  color;
    const char *compatible_name;
    const char *name;
    u32  conv_val;
    u32  reg_val[2];

    data = i2c_get_clientdata(client);
    for_each_child_of_node(node, child) {
        compatible_name = of_get_property(child,
                    "led-compatible", NULL);
        if( compatible_name ){
            for_each_child_of_node(child, grandchild) {
                if (of_property_read_string(grandchild, "name", &name) &&
                    of_property_read_string(grandchild, "led-name", &name) ) {
                    dev_err(&client->dev,
                            "couldn't get led name(index:%d)\n", j);
                    j++;
                    continue;
                }
                if (of_property_read_u32_array(grandchild, "reg", reg_val, ARRAY_SIZE(reg_val) ) ) {
                    dev_err(&client->dev,
                            "couldn't get led property reg(index:%d, led name:%s)\n", j, name);
                    j++;
                    continue;
                }
                sys_leds[i].reg_offset = reg_val[0];
                sys_leds[i].reg_bit = reg_val[1];

                if ( of_get_property(grandchild, "active-low", NULL)) {
                    sys_leds[i].ec_leds_flag |= EC_LEDS_ACTIVE_LOW;
                }

                strncpy(sys_leds[i].name, name, sizeof(sys_leds[i].name) - 1);
                sys_leds[i].client = client;
                sys_leds[i].ledbits = FPGA_SYSTEM_LED_BITS;
                sys_leds[i].ledmask = FPGA_SYSTEM_LED_BITBASK;
                sys_leds[i].id = i;

                if ( !of_property_read_u8(grandchild, "color", &color) ) {
                    sys_leds[i].color = (enum led_brightness)color;
                }
                else{
                    sys_leds[i].color = FPGA_LED_COLOR_INIT;
                }
                sys_leds[i].color_display = sys_leds[i].color;

                if ( !of_property_read_u8(grandchild, "shutdown-color", &color) ) {
                    sys_leds[i].color_shutdown = (enum led_brightness)color;
                    sys_leds[i].ec_leds_flag |= EC_LEDS_SHUTDOWN;
                }
                else{
                    sys_leds[i].color_shutdown = 0;
                    sys_leds[i].ec_leds_flag &= ~EC_LEDS_SHUTDOWN;
                }

                sys_leds[i].ldev.name = sys_leds[i].name;

                sys_leds[i].ldev.brightness = sys_leds[i].color;
                sys_leds[i].ldev.max_brightness = FPGALED_BRIGHT_MAX;
                sys_leds[i].ldev.brightness_set_blocking = systemled_set_brightness;
                sys_leds[i].ldev.brightness_get = systemled_get_brightness;

                rc = devm_led_classdev_register(&client->dev, &sys_leds[i].ldev);
                if (rc < 0) {
                    dev_err(&client->dev,
                            "couldn't register LED %s, rc:%d\n", sys_leds[i].ldev.name, rc);
                    return rc;
                }
                fpga_led_set_color(client, data, &sys_leds[i]);

                i++;
                j++;
                if( i >= led_num ){
                    break;
                }
            } /* scan led name */
        } /* led compatible key */
    } /* scan client nodes */

    return rc;
}
EXPORT_SYMBOL(fpga_system_led_configure);

void ec_sys_led_shutdown(struct fpga_system_led sys_leds[], int led_num)
{
    int i = 0;
    for( i=0; i< led_num; i++ )
    {
        if( sys_leds[i].ec_leds_flag & EC_LEDS_SHUTDOWN )
        {
            systemled_set_brightness(&sys_leds[i].ldev, sys_leds[i].color_shutdown);
        }
    }
}
EXPORT_SYMBOL(ec_sys_led_shutdown);
