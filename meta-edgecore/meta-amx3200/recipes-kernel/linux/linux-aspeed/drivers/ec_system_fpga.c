/*
 * ec_system_fpga.c - Part of Linux kernel modules for hardware
 *             monitoring
 *
 * Copyright (C) 2019-2029 Simon Fann <simon_fan@edge-core.com>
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

#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/hwmon.h>
#include <linux/hwmon-vid.h>
#include <linux/hwmon-sysfs.h>
#include <linux/err.h>
#include <linux/mutex.h>
#include <linux/jiffies.h>
#include <linux/ctype.h>
#ifdef CONFIG_EC_FPGA_SYSTEM_LED
#include "ec_sysled_fpga.h"
#endif

#define FPGA_CMD_GET_BUFFER_LEN    64

#define FPGA_SYS_I2C_REG_BD_INFO    0x00
#define FPGA_SYS_I2C_REG_CPLD_VER_MAJ    0x01
#define FPGA_SYS_I2C_REG_CPLD_VER_MIN    0x02
#define FPGA_SYS_I2C_REG_UART            0x03
#define FPGA_SYS_I2C_REG_RESET_1         0X05
#define FPGA_SYS_I2C_REG_RESET_2         0X06
#define FPGA_SYS_I2C_REG_PSU1            0X05
#define FPGA_SYS_I2C_REG_PSU2            0X06
#define FPGA_SYS_I2C_REG_BIOS            0X10
#define FPGA_SYS_I2C_REG_SLED1           0X12
#define FPGA_SYS_I2C_REG_SLED2           0X13
#define FPGA_SYS_I2C_REG_BMC_RELATED     0x60


#define SYS_FPGA_REG_BIT(x)              (1 << (x))

#define SYS_FPGA_ENABLE_STR(x) \
    if( !strncmp(x, "on", 2) || !strncmp(x, "enable", 6) || \
        !strncmp(x, "1", 1) )

#define SYS_FPGA_DISABLE_STR(x) \
    if( !strncmp(x, "off", 3) || !strncmp(x, "disable", 7) || \
        !strncmp(x, "0", 1) )

struct ec_sys_fpga_data {
    struct i2c_client *client;
    struct mutex update_lock;

    char valid;                     /* !=0 if following fields are valid */
    unsigned long last_updated;     /* In jiffies */
    u8  reg_offset;
#ifdef CONFIG_EC_FPGA_SYSTEM_LED
    struct fpga_system_led system_leds[NUMBER_OF_SYSTEM_LEDS];
#endif
};

static int check_same_value(int onoff, s32 reg_val, int bit)
{
   if( (onoff && (reg_val & SYS_FPGA_REG_BIT(bit)) ) ||
       (!onoff && !(reg_val & SYS_FPGA_REG_BIT(bit)) ) )
        return 1;
    else
        return -1;
}

static s32 set_reg_value(int onoff, s32 reg_val, int bit)
{
    if( onoff )
        reg_val |= SYS_FPGA_REG_BIT(bit);
    else
        reg_val &= ~(SYS_FPGA_REG_BIT(bit));

    return reg_val;
}

/* read BD Information */
static ssize_t show_fpga_bd(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_BD_INFO);

    return sprintf(buf, "0x%02x\n", value & 0x3);
}

/* read CPLD version */
static ssize_t show_fpga_version(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;

    s32 value_maj = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_CPLD_VER_MAJ);
    s32 value_min = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_CPLD_VER_MIN);

    return sprintf(buf, "0x%02x 0x%02x\n", value_maj & 0xff, value_min & 0xff);
}

/* show fpga uart register bits */
static ssize_t show_fpga_uart(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_UART);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(nr)) ? 1 : 0);
}

/* store fpga uart register bits */
static ssize_t store_fpga_uart(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int uart_status = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        uart_status = 0;
    else if( !strncmp(buf, "1", 1) )
        uart_status = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_UART);
    if( (check_same_value(uart_status, value, nr)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_UART,
            set_reg_value(uart_status, value, nr));
    mutex_unlock(&data->update_lock);
    return count;
}

/* show fpga reset_1 register bits */
static ssize_t show_fpga_reset_1(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_RESET_1);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(nr)) ? 1 : 0);
}

/* store fpga reset_1 register bits */
static ssize_t store_fpga_reset_1(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int reset_status = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        reset_status = 0;
    else if( !strncmp(buf, "1", 1) )
        reset_status = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_RESET_1);
    if( (check_same_value(reset_status, value, nr)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_RESET_1,
            set_reg_value(reset_status, value, nr));
    mutex_unlock(&data->update_lock);
    return count;
}

/* show fpga reset_2 register bits */
static ssize_t show_fpga_reset_2(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_RESET_2);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(nr)) ? 1 : 0);
}

/* store fpga reset_2 register bits */
static ssize_t store_fpga_reset_2(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int reset_status = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        reset_status = 0;
    else if( !strncmp(buf, "1", 1) )
        reset_status = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_RESET_2);
    if( (check_same_value(reset_status, value, nr)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_RESET_2,
            set_reg_value(reset_status, value, nr));
    mutex_unlock(&data->update_lock);
    return count;
}

static ssize_t show_psu1_status(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_PSU1);
    int psu_val = (value & SYS_FPGA_REG_BIT(nr % 8)) ? 1 : 0;

    if( (nr == 1) && (value & SYS_FPGA_REG_BIT(0)) ){
        return sprintf(buf, "0\n");
    }
    return sprintf(buf, "%d\n", (nr / 8) ? (psu_val ^ 1) : psu_val);
}

static ssize_t show_psu2_status(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_PSU2);
    int psu_val = (value & SYS_FPGA_REG_BIT(nr % 8)) ? 1 : 0;

    if( (nr == 1) && (value & SYS_FPGA_REG_BIT(0)) ){
        return sprintf(buf, "0\n");
    }
    return sprintf(buf, "%d\n", (nr / 8) ? (psu_val ^ 1) : psu_val);
}

/* read temperature label */
static ssize_t show_temp_label(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    switch( nr ){
    case 0:
        return snprintf(buf, FPGA_CMD_GET_BUFFER_LEN - 1, "psu0_present\n");
    case 1:
        return snprintf(buf, FPGA_CMD_GET_BUFFER_LEN - 1, "psu1_present\n");
    case 2:
        return snprintf(buf, FPGA_CMD_GET_BUFFER_LEN - 1, "psu0_power_good\n");
    case 3:
        return snprintf(buf, FPGA_CMD_GET_BUFFER_LEN - 1, "psu1_power_good\n");
    }
    return -EINVAL;
}

/* show fpga sled power register bits */
static ssize_t show_sled_power(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_SLED1 + nr);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(4)) ? 1 : 0);
}

/* store fpga sled power register bits */
static ssize_t store_sled_power(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int sled_power = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        sled_power = 0;
    else if( !strncmp(buf, "1", 1) )
        sled_power = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_SLED1 + nr);
    if( (check_same_value(sled_power, value, 4)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_SLED1 + nr,
            set_reg_value(sled_power, value, 4));
    mutex_unlock(&data->update_lock);
    return count;
}

/* show fpga bmc related register bits */
static ssize_t show_fpga_bmc_related(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_BMC_RELATED);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(nr)) ? 1 : 0);
}

/* store fpga bmc related register bits */
static ssize_t store_fpga_bmc_related(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int bmc_status = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        bmc_status = 0;
    else if( !strncmp(buf, "1", 1) )
        bmc_status = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_BMC_RELATED);
    if( (check_same_value(bmc_status, value, nr)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_BMC_RELATED,
            set_reg_value(bmc_status, value, nr));
    mutex_unlock(&data->update_lock);
    return count;
}

/* show fpga bios related register bits */
static ssize_t show_fpga_bios_related(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;

    s32 value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_BIOS);

    return sprintf(buf, "%d\n", (value & SYS_FPGA_REG_BIT(nr)) ? 1 : 0);
}

/* store fpga bios related register bits */
static ssize_t store_fpga_bios_related(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
    int nr = sensor_attr->index;
    int bmc_status = 1;
    s32 value = 0;

    if( !strncmp(buf, "0", 1) )
        bmc_status = 0;
    else if( !strncmp(buf, "1", 1) )
        bmc_status = 1;
    else
        return -EINVAL;

    mutex_lock(&data->update_lock);
    value = i2c_smbus_read_byte_data(client, FPGA_SYS_I2C_REG_BIOS);
    if( (check_same_value(bmc_status, value, nr)) == 1 ) {
        mutex_unlock(&data->update_lock);
        return count;
    }
    i2c_smbus_write_byte_data(client, FPGA_SYS_I2C_REG_BIOS,
            set_reg_value(bmc_status, value, nr));
    mutex_unlock(&data->update_lock);
    return count;
}

/* read access register offset */
static ssize_t show_register_offset(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    int ret;

    ret = snprintf(buf, FPGA_CMD_GET_BUFFER_LEN-1, "0x%02x\n", data->reg_offset);
    return ret;
}

/* write access register offset */
static ssize_t store_register_offset(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    unsigned long reg_val;

    if (kstrtoul(buf, 16, &reg_val))
        return -EINVAL;

    if( (reg_val > 255) || (reg_val < 0) ){
        return -EINVAL;
    }

    mutex_lock(&data->update_lock);
    data->reg_offset = reg_val;
    mutex_unlock(&data->update_lock);

    return count;
}

/* read access register value */
static ssize_t show_register_value(struct device *dev, struct device_attribute *attr,
        char *buf)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    int ret;
    s32 value = i2c_smbus_read_byte_data(client, data->reg_offset);

    ret = snprintf(buf, FPGA_CMD_GET_BUFFER_LEN-1, "0x%02x\n", value);

    return ret;
}

/* write access register value */
static ssize_t store_register_value(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
    struct ec_sys_fpga_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    unsigned long reg_val;

    if (kstrtoul(buf, 16, &reg_val))
        return -EINVAL;

    if( (reg_val > 255) || (reg_val < 0) ){
        return -EINVAL;
    }

    mutex_lock(&data->update_lock);
    i2c_smbus_write_byte_data(client, data->reg_offset, reg_val);
    mutex_unlock(&data->update_lock);

    return count;
}

static struct sensor_device_attribute fpga_sys_bd_info[] = {
       SENSOR_ATTR(board_ver, S_IRUGO,
               show_fpga_bd, NULL, 0),
};

static struct sensor_device_attribute fpga_sys_fpga_vers[] = {
       SENSOR_ATTR(cpld_version, S_IRUGO,
               show_fpga_version, NULL, 0),
};

static struct sensor_device_attribute fpga_sys_uart[] = {
       SENSOR_ATTR(sol_enable, S_IRUGO | S_IWUSR,
               show_fpga_uart, store_fpga_uart, 4),
};

static struct sensor_device_attribute fpga_sys_reset_1[] = {
       SENSOR_ATTR(warm_reset_mac, S_IRUGO | S_IWUSR,
               show_fpga_reset_1, store_fpga_reset_1, 6),
};

static struct sensor_device_attribute fpga_sys_reset_2[] = {
       SENSOR_ATTR(reset_manu, S_IRUGO | S_IWUSR,
               show_fpga_reset_2, store_fpga_reset_2, 3),
};

static struct sensor_device_attribute fpga_sys_psu1_status[] = {
       SENSOR_ATTR(psu1_present, S_IRUGO,
               show_psu1_status, NULL, 0),
       SENSOR_ATTR(psu1_power_good, S_IRUGO,
               show_psu1_status, NULL, 1),
       SENSOR_ATTR(temp1_input, S_IRUGO,
                show_psu1_status, NULL, 8),
       SENSOR_ATTR(temp3_input, S_IRUGO,
                show_psu1_status, NULL, 1),
};

static struct sensor_device_attribute fpga_sys_psu2_status[] = {
       SENSOR_ATTR(psu2_present, S_IRUGO,
               show_psu2_status, NULL, 0),
       SENSOR_ATTR(psu2_power_good, S_IRUGO,
               show_psu2_status, NULL, 1),
       SENSOR_ATTR(temp2_input, S_IRUGO,
                show_psu2_status, NULL, 8),
       SENSOR_ATTR(temp4_input, S_IRUGO,
                show_psu2_status, NULL, 1),
};

static struct sensor_device_attribute fpga_sys_temp_label[] = {
       SENSOR_ATTR(temp1_label, S_IRUGO,
                show_temp_label, NULL, 0),
       SENSOR_ATTR(temp2_label, S_IRUGO,
                show_temp_label, NULL, 1),
       SENSOR_ATTR(temp3_label, S_IRUGO,
                show_temp_label, NULL, 2),
       SENSOR_ATTR(temp4_label, S_IRUGO,
                show_temp_label, NULL, 3),
};

static struct sensor_device_attribute fpga_sys_sled_power[] = {
       SENSOR_ATTR(sled1_power, S_IRUGO | S_IWUSR,
               show_sled_power, store_sled_power, 0),
       SENSOR_ATTR(sled2_power, S_IRUGO | S_IWUSR,
               show_sled_power, store_sled_power, 1),
};

static struct sensor_device_attribute fpga_sys_bmc_related[] = {
       SENSOR_ATTR(uart_select, S_IRUGO | S_IWUSR,
               show_fpga_bmc_related, store_fpga_bmc_related, 0),
       SENSOR_ATTR(bmc_uart5, S_IRUGO | S_IWUSR,
               show_fpga_bmc_related, store_fpga_bmc_related, 1),
       SENSOR_ATTR(enable_hotkey, S_IRUGO | S_IWUSR,
               show_fpga_bmc_related, store_fpga_bmc_related, 2),
       SENSOR_ATTR(host_uart, S_IRUGO | S_IWUSR,
               show_fpga_bmc_related, store_fpga_bmc_related, 4),
};

static struct sensor_device_attribute fpga_sys_bios_related[] = {
       SENSOR_ATTR(bios_select, S_IRUGO | S_IWUSR,
               show_fpga_bios_related, store_fpga_bios_related, 0),
       SENSOR_ATTR(bios_connect, S_IRUGO | S_IWUSR,
               show_fpga_bios_related, store_fpga_bios_related, 4),
};

static struct sensor_device_attribute fpga_sys_reg_access[] = {
       SENSOR_ATTR(reg_offset, S_IRUGO | S_IWUSR,
               show_register_offset, store_register_offset, 0),
       SENSOR_ATTR(reg_value, S_IRUGO | S_IWUSR,
               show_register_value, store_register_value, 1),
};

static struct attribute *ec_sys_fpga_attributes[] = {
    &fpga_sys_bd_info[0].dev_attr.attr,
    &fpga_sys_fpga_vers[0].dev_attr.attr,
    &fpga_sys_uart[0].dev_attr.attr,
    &fpga_sys_reset_1[0].dev_attr.attr,
    &fpga_sys_reset_2[0].dev_attr.attr,
    &fpga_sys_sled_power[0].dev_attr.attr,
    &fpga_sys_sled_power[1].dev_attr.attr,
    &fpga_sys_psu1_status[0].dev_attr.attr,
    &fpga_sys_psu1_status[1].dev_attr.attr,
    &fpga_sys_psu1_status[2].dev_attr.attr,
    &fpga_sys_psu1_status[3].dev_attr.attr,
    &fpga_sys_psu2_status[0].dev_attr.attr,
    &fpga_sys_psu2_status[1].dev_attr.attr,
    &fpga_sys_psu2_status[2].dev_attr.attr,
    &fpga_sys_psu2_status[3].dev_attr.attr,
    &fpga_sys_temp_label[0].dev_attr.attr,
    &fpga_sys_temp_label[1].dev_attr.attr,
    &fpga_sys_temp_label[2].dev_attr.attr,
    &fpga_sys_temp_label[3].dev_attr.attr,
    &fpga_sys_bmc_related[0].dev_attr.attr,
    &fpga_sys_bmc_related[1].dev_attr.attr,
    &fpga_sys_bmc_related[2].dev_attr.attr,
    &fpga_sys_bmc_related[3].dev_attr.attr,
    &fpga_sys_bios_related[0].dev_attr.attr,
    &fpga_sys_bios_related[1].dev_attr.attr,
    &fpga_sys_reg_access[0].dev_attr.attr,
    &fpga_sys_reg_access[1].dev_attr.attr,
    NULL
};

static const struct attribute_group ec_sys_fpga_group = {
	.attrs = ec_sys_fpga_attributes,
};
__ATTRIBUTE_GROUPS(ec_sys_fpga);

static int ec_sys_fpga_probe(struct i2c_client *client,
	const struct i2c_device_id *id)
{
	struct ec_sys_fpga_data *data;
	struct device *dev = &client->dev;
	struct device *hwmon_dev;

	data = devm_kzalloc(&client->dev, sizeof(struct ec_sys_fpga_data),
			GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	i2c_set_clientdata(client, data);
	data->client = client;
	mutex_init(&data->update_lock);

	/* Everything is ready, now register the working device */
	hwmon_dev = devm_hwmon_device_register_with_groups(dev, client->name, data, ec_sys_fpga_groups);
	if (IS_ERR(hwmon_dev)) {
		return PTR_ERR(hwmon_dev);
	}

#ifdef CONFIG_EC_FPGA_SYSTEM_LED
	fpga_system_led_configure(client,  dev_of_node(&client->dev), data->system_leds, NUMBER_OF_SYSTEM_LEDS);
#endif
	dev_info(dev, "%s: sensor '%s'\n", dev_name(hwmon_dev), client->name);
	return 0;
}

static void ec_sys_fpga_shutdown(struct i2c_client *client)
{
	struct ec_sys_fpga_data *data = i2c_get_clientdata(client);

#ifdef CONFIG_EC_FPGA_SYSTEM_LED
	ec_sys_led_shutdown(data->system_leds, NUMBER_OF_SYSTEM_LEDS);
#endif
}

static const struct i2c_device_id ec_sys_fpga_id[] = {
	{ "ec_sys_fpga", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ec_sys_fpga_id);

static const struct of_device_id ec_sys_fpga_of_match[] = {
	{ .compatible = "edge-core,ec_system_fpga" },
	{}
};
MODULE_DEVICE_TABLE(of, ec_sys_fpga_of_match);

static struct i2c_driver ec_sys_fpga_driver = {
	.class          = I2C_CLASS_HWMON,
	.driver = {
		.name = "ec_sys_fpga_drv",
		.of_match_table = ec_sys_fpga_of_match,
	},
	.probe          = ec_sys_fpga_probe,
	.shutdown       = ec_sys_fpga_shutdown,
	.id_table       = ec_sys_fpga_id,
};

module_i2c_driver(ec_sys_fpga_driver);
MODULE_AUTHOR("Simon Fan <simon_fan@edge-core.com>");
MODULE_DESCRIPTION("Edge-Core Network System FPGA driver");
MODULE_LICENSE("GPL");
