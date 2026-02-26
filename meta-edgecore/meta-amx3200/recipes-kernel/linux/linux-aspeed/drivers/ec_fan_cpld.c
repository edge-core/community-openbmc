/*
 * ec_fan_cpld.c - Part of lm_sensors, Linux kernel modules for hardware
 *             monitoring
 *
 * Copyright (C) 2019-2029 Simon Fannin <simon_fan@edge-core.com>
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

#define CPLD_CMD_GET_BUFFER_LEN                64
#define NUMBER_OF_FANIN         7

#define CPLD_TEMP_MAX    (255*1000)
#define CPLD_TEMP_MIN    (-127*1000)

#define CPLD_FAN_I2C_REG_CPLD_VER_MAJ	0x00
#define CPLD_FAN_I2C_REG_CPLD_VER_MIN   0x01
#define CPLD_FAN_I2C_REG_BD_INFO	0x05
#define CPLD_FAN_I2C_REG_PRESENT        0x0A
#define CPLD_FAN_I2C_REG_PWR_GD         0x0D
#define CPLD_FAN_REG_FANTRAY_BIT(x) (1 << (x))

#define FAN1_PWM_F      0x20
#define FAN1_PWM_B      0x21
#define FAN1_TACH_F     0x30
#define FAN1_TACH_B     0x31

#define FAN2_PWM_F      0x22
#define FAN2_PWM_B      0x23
#define FAN2_TACH_F     0x32
#define FAN2_TACH_B     0x33

#define FAN3_PWM_F      0x24
#define FAN3_PWM_B      0x25
#define FAN3_TACH_F     0x34
#define FAN3_TACH_B     0x35

#define FAN4_PWM_F      0x26
#define FAN4_PWM_B      0x27
#define FAN4_TACH_F     0x36
#define FAN4_TACH_B     0x37

#define FAN5_PWM_F      0x28
#define FAN5_PWM_B      0x29
#define FAN5_TACH_F     0x38
#define FAN5_TACH_B     0x39

#define FAN6_PWM_F      0x2a
#define FAN6_PWM_B      0x2b
#define FAN6_TACH_F     0x3a
#define FAN6_TACH_B     0x3b

#define FAN7_PWM_F      0x2c
#define FAN7_PWM_B      0x2d
#define FAN7_TACH_F     0x3c
#define FAN7_TACH_B     0x3d

/*toby modify: rpm define*/
/*
	function : RPM = 30*N/T
	N = read value for 0x90 ~ 0x9C
	T = base time = 400ms
RPM = N* (30*1000)/400 = N*75
*/
#define CPLD_FAN_CONSTANT 150

struct ec_fan_cpld_data {
	struct i2c_client *client;
	struct mutex update_lock;

	char valid;                     /* !=0 if following fields are valid */
	unsigned long last_updated;     /* In jiffies */

	u8 reg_offset;
	int sled_temp[2];
	time64_t temp_stamptime;
};

/* read BD Information */
static ssize_t show_cpld_bd(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;
    s32 value = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_BD_INFO);

    return sprintf(buf, "0x%02x\n", (value >> 4) & 0x7);
}

/* read CPLD version */
static ssize_t show_cpld_version(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
    struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
    struct i2c_client *client = data->client;

    s32 value_maj = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_CPLD_VER_MAJ);
    s32 value_min = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_CPLD_VER_MIN);

    return sprintf(buf, "0x%02x 0x%02x\n", value_maj & 0xff, value_min & 0xff);
}

/* read front fan speed in rpm */
static ssize_t show_speed(struct device *dev, struct device_attribute *attr,
			char *buf)
{
	struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
	struct i2c_client *client = data->client;
	struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
	int reg = sensor_attr->index;
	s32 value = i2c_smbus_read_byte_data(client, reg);
	int  rpm = (value & 0xff) * CPLD_FAN_CONSTANT;

	return sprintf(buf, "%d\n", rpm);
}

/* read front fan label */
static ssize_t show_label(struct device *dev, struct device_attribute *attr,
			char *buf)
{
	struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
	int nr = sensor_attr->index;

	return sprintf(buf, "fan%d %s\n", (nr % 5) + 1, !(nr / 5) ? "front" : "rear");
}

/* read access register offset */
static ssize_t show_register_offset(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
       struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
       int ret;

       ret = snprintf(buf, CPLD_CMD_GET_BUFFER_LEN-1, "0x%02x\n", data->reg_offset);
       return ret;
}

/* write access register offset */
static ssize_t store_register_offset(struct device *dev, struct device_attribute *attr,
               const char *buf, size_t count)
{
       struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
       unsigned long reg_val;

       if (kstrtoul(buf, 16, &reg_val))
               return -EINVAL;

       if( (reg_val > 255) || (reg_val < 0) ){
               return -EINVAL;
       }

       data->reg_offset = reg_val;

       return count;
}

/* read access register value */
static ssize_t show_register_value(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
       struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
       struct i2c_client *client = data->client;
       int ret;
       s32 value = i2c_smbus_read_byte_data(client, data->reg_offset);

       ret = snprintf(buf, CPLD_CMD_GET_BUFFER_LEN-1, "0x%02x\n", value);

       return ret;
}

/* write access register value */
static ssize_t store_register_value(struct device *dev, struct device_attribute *attr,
               const char *buf, size_t count)
{
       struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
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

/* read FAN present */
static ssize_t show_fan_present(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
        int nr = sensor_attr->index;
        s32 value = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_PRESENT);

        // convert => present: 1, unpresent: 0
        return sprintf(buf, "%d\n", (value & CPLD_FAN_REG_FANTRAY_BIT(nr)) ? 0 : 1);
}

/* read FAN mask present */
static ssize_t show_fan_mask_present(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        s32 value = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_PRESENT);

        // convert => present: 1, unpresent: 0
        return sprintf(buf, "0x%x\n", ((~value) & ((1 << NUMBER_OF_FANIN) - 1) ) >> 2);
}

/* read FAN pwr gd register */
static ssize_t show_fan_pwr_gd(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
        int nr = sensor_attr->index;
        s32 value = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_PWR_GD);

        return sprintf(buf, "%d\n", (value & CPLD_FAN_REG_FANTRAY_BIT(nr)) ? 1 : 0);
}

/* read FAN mask power good status */
static ssize_t show_fan_mask_pgd(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        s32 value = i2c_smbus_read_byte_data(client, CPLD_FAN_I2C_REG_PWR_GD);

        return sprintf(buf, "0x%x\n", (value & ((1 << NUMBER_OF_FANIN) - 1) ) >> 2);
}

/* read FAN direction status */
static ssize_t show_fan_dir(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        return sprintf(buf, "%d\n", 0);
}

/* read FAN mask direction status */
static ssize_t show_fan_mask_dir(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        return sprintf(buf, "0x%02x\n", 0);
}

/* read FAN PWM ( register 0 ~ 99 ) value */
static ssize_t show_pwm_reg(struct device *dev, struct device_attribute *attr,
                        char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
		int reg = sensor_attr->index;
        unsigned int reg_val;
        s32 value = i2c_smbus_read_byte_data(client, reg);
        reg_val= value & 0xf;
        /*if cpld value out of range, max is 99*/
        return sprintf(buf, "%d\n", reg_val);
}

/* write PWM ( register value: 0 ~ 99 ) */
static ssize_t store_pwm_reg(struct device *dev, struct device_attribute *attr,
               const char *buf, size_t count)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct i2c_client *client = data->client;
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
		int reg = sensor_attr->index;
        unsigned long reg_val;

        if (kstrtoul(buf, 10, &reg_val))
                return -EINVAL;

        if (reg_val > 15 )
                return -EINVAL;

        mutex_lock(&data->update_lock);
        unsigned long value = i2c_smbus_read_byte_data(client, reg);
        value &= 0xf0;
        value |= reg_val;
        i2c_smbus_write_byte_data(client, reg, value);
        mutex_unlock(&data->update_lock);

        return count;
}

/* read thermal plan temperatures */
static ssize_t show_thermal_plan_temp(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
        int nr = sensor_attr->index;

        switch( nr ){
        case 0:
        case 1:
            return sprintf(buf, "%d\n", data->sled_temp[nr]);
        }
        return -EINVAL;
}

/* write thermal plan temperatures */
static ssize_t store_thermal_plan_temp(struct device *dev, struct device_attribute *attr,
        const char *buf, size_t count)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);
        int nr = 0;
        int temp_val;
        char *token, *cur = buf;
        const char *delimit = " \t\n;,";

        do{
            token = strsep(&cur, delimit);

            switch( nr ){
            case 0:
            case 1:
                if( token == NULL )
                    return -EINVAL;
                if (kstrtoint(token, 10, &temp_val))
                    return -EINVAL;
                if( (temp_val > CPLD_TEMP_MAX) || (temp_val < CPLD_TEMP_MIN) ){
                    return -EINVAL;
                }
                data->sled_temp[nr] = temp_val;
                break;
            }
        } while( ++nr < 2 );

        data->temp_stamptime = ktime_get_boottime_seconds();
        return count;
}

/* read temp set info */
static ssize_t show_temp_info(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
        struct ec_fan_cpld_data *data = dev_get_drvdata(dev);

        return sprintf(buf, "%d\n", data->temp_stamptime);
}

static ssize_t show_temp_label(struct device *dev, struct device_attribute *attr,
                       char *buf)
{
        struct sensor_device_attribute *sensor_attr = to_sensor_dev_attr(attr);
        int nr = sensor_attr->index;

        switch( nr ){
        case 0:
        case 1:
            return snprintf(buf, CPLD_CMD_GET_BUFFER_LEN - 1, "SLED%d 0x4C remote sensor\n", nr + 1);
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
            return snprintf(buf, CPLD_CMD_GET_BUFFER_LEN - 1, "fan%d_present\n", nr - 1);
        }
        return -EINVAL;
}

static struct sensor_device_attribute cpld_fan_bd_info[] = {
	SENSOR_ATTR(board_ver, S_IRUGO,
		show_cpld_bd, NULL, 0),
};

static struct sensor_device_attribute cpld_fan_cpld_vers[] = {
	SENSOR_ATTR(cpld_version, S_IRUGO,
		show_cpld_version, NULL, 0),
};

static struct sensor_device_attribute cpld_fan_speed[] = {
	SENSOR_ATTR(fan1_input, S_IRUGO,
		show_speed, NULL, FAN1_TACH_F),
	SENSOR_ATTR(fan2_input, S_IRUGO,
		show_speed, NULL, FAN2_TACH_F),
	SENSOR_ATTR(fan3_input, S_IRUGO,
		show_speed, NULL, FAN3_TACH_F),
	SENSOR_ATTR(fan4_input, S_IRUGO,
		show_speed, NULL, FAN4_TACH_F),
	SENSOR_ATTR(fan5_input, S_IRUGO,
		show_speed, NULL, FAN5_TACH_F),
	SENSOR_ATTR(fan6_input, S_IRUGO,
		show_speed, NULL, FAN1_TACH_B),
	SENSOR_ATTR(fan7_input, S_IRUGO,
		show_speed, NULL, FAN2_TACH_B),
	SENSOR_ATTR(fan8_input, S_IRUGO,
		show_speed, NULL, FAN3_TACH_B),
	SENSOR_ATTR(fan9_input, S_IRUGO,
		show_speed, NULL, FAN4_TACH_B),
	SENSOR_ATTR(fan10_input, S_IRUGO,
		show_speed, NULL, FAN5_TACH_B),
};

static struct sensor_device_attribute cpld_fan_label[] = {
	SENSOR_ATTR(fan1_label, S_IRUGO,
		show_label, NULL, 0),
	SENSOR_ATTR(fan2_label, S_IRUGO,
		show_label, NULL, 1),
	SENSOR_ATTR(fan3_label, S_IRUGO,
		show_label, NULL, 2),
	SENSOR_ATTR(fan4_label, S_IRUGO,
		show_label, NULL, 3),
	SENSOR_ATTR(fan5_label, S_IRUGO,
		show_label, NULL, 4),
	SENSOR_ATTR(fan6_label, S_IRUGO,
		show_label, NULL, 5),
	SENSOR_ATTR(fan7_label, S_IRUGO,
		show_label, NULL, 6),
	SENSOR_ATTR(fan8_label, S_IRUGO,
		show_label, NULL, 7),
	SENSOR_ATTR(fan9_label, S_IRUGO,
		show_label, NULL, 8),
	SENSOR_ATTR(fan10_label, S_IRUGO,
		show_label, NULL, 9),
};

static struct sensor_device_attribute cpld_fan_reg_access[] = {
       SENSOR_ATTR(reg_offset, S_IRUGO | S_IWUSR,
               show_register_offset, store_register_offset, 0),
       SENSOR_ATTR(reg_value, S_IRUGO | S_IWUSR,
               show_register_value, store_register_value, 1),
};

static struct sensor_device_attribute cpld_fan_present[] = {
	SENSOR_ATTR(fan1_Presence, S_IRUGO,
		show_fan_present, NULL, 6),
	SENSOR_ATTR(fan2_Presence, S_IRUGO,
		show_fan_present, NULL, 5),
	SENSOR_ATTR(fan3_Presence, S_IRUGO,
		show_fan_present, NULL, 4),
	SENSOR_ATTR(fan4_Presence, S_IRUGO,
		show_fan_present, NULL, 3),
	SENSOR_ATTR(fan5_Presence, S_IRUGO,
		show_fan_present, NULL, 2),
        SENSOR_ATTR(mask_Presence, S_IRUGO,
                show_fan_mask_present, NULL, 0),
};

static struct sensor_device_attribute cpld_fan_pwrgd[] = {
        SENSOR_ATTR(fan1_pgd, S_IRUGO,
                show_fan_pwr_gd, NULL, 6),
        SENSOR_ATTR(fan2_pgd, S_IRUGO,
                show_fan_pwr_gd, NULL, 5),
        SENSOR_ATTR(fan3_pgd, S_IRUGO,
                show_fan_pwr_gd, NULL, 4),
        SENSOR_ATTR(fan4_pgd, S_IRUGO,
                show_fan_pwr_gd, NULL, 3),
        SENSOR_ATTR(fan5_pgd, S_IRUGO,
                show_fan_pwr_gd, NULL, 2),
        SENSOR_ATTR(mask_pgd, S_IRUGO,
                show_fan_mask_pgd, NULL, 0),
};

static struct sensor_device_attribute cpld_fan_pwm_reg[] = {
	SENSOR_ATTR(fan1_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN1_PWM_F),
	SENSOR_ATTR(fan2_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN2_PWM_F),
	SENSOR_ATTR(fan3_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN3_PWM_F),
	SENSOR_ATTR(fan4_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN4_PWM_F),
	SENSOR_ATTR(fan5_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN5_PWM_F),
	SENSOR_ATTR(fan6_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN1_PWM_B),
	SENSOR_ATTR(fan7_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN2_PWM_B),
	SENSOR_ATTR(fan8_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN3_PWM_B),
	SENSOR_ATTR(fan9_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN4_PWM_B),
	SENSOR_ATTR(fan10_pwm_reg, S_IRUGO | S_IWUSR,
		show_pwm_reg, store_pwm_reg, FAN5_PWM_B),
};

static struct sensor_device_attribute cpld_fan_dir[] = {
	SENSOR_ATTR(fan1_dir, S_IRUGO,
		show_fan_dir, NULL, 0),
	SENSOR_ATTR(fan2_dir, S_IRUGO,
		show_fan_dir, NULL, 1),
	SENSOR_ATTR(fan3_dir, S_IRUGO,
		show_fan_dir, NULL, 2),
	SENSOR_ATTR(fan4_dir, S_IRUGO,
		show_fan_dir, NULL, 3),
	SENSOR_ATTR(fan5_dir, S_IRUGO,
		show_fan_dir, NULL, 4),
        SENSOR_ATTR(mask_dir, S_IRUGO,
                show_fan_mask_dir, NULL, 0),
};

static struct sensor_device_attribute cpld_fan_temp_input[] = {
        SENSOR_ATTR(temp1_input, S_IRUGO,
                show_thermal_plan_temp, NULL, 0),
        SENSOR_ATTR(temp2_input, S_IRUGO,
                show_thermal_plan_temp, NULL, 1),
        SENSOR_ATTR(temp3_input, S_IRUGO,
                show_fan_present, NULL, 6),
        SENSOR_ATTR(temp4_input, S_IRUGO,
                show_fan_present, NULL, 5),
        SENSOR_ATTR(temp5_input, S_IRUGO,
                show_fan_present, NULL, 4),
        SENSOR_ATTR(temp6_input, S_IRUGO,
                show_fan_present, NULL, 3),
        SENSOR_ATTR(temp7_input, S_IRUGO,
                show_fan_present, NULL, 2),
        SENSOR_ATTR(temp_stamp, S_IRUGO,
                show_temp_info, NULL, 0),
        SENSOR_ATTR(temp_store, S_IWUSR,
                NULL, store_thermal_plan_temp, 0),
};

static struct sensor_device_attribute cpld_fan_temp_label[] = {
        SENSOR_ATTR(temp1_label, S_IRUGO,
                show_temp_label, NULL, 0),
        SENSOR_ATTR(temp2_label, S_IRUGO,
                show_temp_label, NULL, 1),
        SENSOR_ATTR(temp3_label, S_IRUGO,
                show_temp_label, NULL, 2),
        SENSOR_ATTR(temp4_label, S_IRUGO,
                show_temp_label, NULL, 3),
        SENSOR_ATTR(temp5_label, S_IRUGO,
                show_temp_label, NULL, 4),
        SENSOR_ATTR(temp6_label, S_IRUGO,
                show_temp_label, NULL, 5),
        SENSOR_ATTR(temp7_label, S_IRUGO,
                show_temp_label, NULL, 6),
};

static struct attribute *ec_fan_cpld_attributes[] = {
	&cpld_fan_bd_info[0].dev_attr.attr,
	&cpld_fan_cpld_vers[0].dev_attr.attr,
	&cpld_fan_present[0].dev_attr.attr,
	&cpld_fan_present[1].dev_attr.attr,
	&cpld_fan_present[2].dev_attr.attr,
	&cpld_fan_present[3].dev_attr.attr,
	&cpld_fan_present[4].dev_attr.attr,
	&cpld_fan_present[5].dev_attr.attr,
	&cpld_fan_pwrgd[0].dev_attr.attr,
	&cpld_fan_pwrgd[1].dev_attr.attr,
	&cpld_fan_pwrgd[2].dev_attr.attr,
	&cpld_fan_pwrgd[3].dev_attr.attr,
	&cpld_fan_pwrgd[4].dev_attr.attr,
	&cpld_fan_pwrgd[5].dev_attr.attr,
	&cpld_fan_pwm_reg[0].dev_attr.attr,
	&cpld_fan_pwm_reg[1].dev_attr.attr,
	&cpld_fan_pwm_reg[2].dev_attr.attr,
	&cpld_fan_pwm_reg[3].dev_attr.attr,
	&cpld_fan_pwm_reg[4].dev_attr.attr,
	&cpld_fan_pwm_reg[5].dev_attr.attr,
	&cpld_fan_pwm_reg[6].dev_attr.attr,
	&cpld_fan_pwm_reg[7].dev_attr.attr,
	&cpld_fan_pwm_reg[8].dev_attr.attr,
	&cpld_fan_pwm_reg[9].dev_attr.attr,
	&cpld_fan_speed[0].dev_attr.attr,
	&cpld_fan_speed[1].dev_attr.attr,
	&cpld_fan_speed[2].dev_attr.attr,
	&cpld_fan_speed[3].dev_attr.attr,
	&cpld_fan_speed[4].dev_attr.attr,
	&cpld_fan_speed[5].dev_attr.attr,
	&cpld_fan_speed[6].dev_attr.attr,
	&cpld_fan_speed[7].dev_attr.attr,
	&cpld_fan_speed[8].dev_attr.attr,
	&cpld_fan_speed[9].dev_attr.attr,
	&cpld_fan_dir[0].dev_attr.attr,
	&cpld_fan_dir[1].dev_attr.attr,
	&cpld_fan_dir[2].dev_attr.attr,
	&cpld_fan_dir[3].dev_attr.attr,
	&cpld_fan_dir[4].dev_attr.attr,
	&cpld_fan_dir[5].dev_attr.attr,
	&cpld_fan_label[0].dev_attr.attr,
	&cpld_fan_label[1].dev_attr.attr,
	&cpld_fan_label[2].dev_attr.attr,
	&cpld_fan_label[3].dev_attr.attr,
	&cpld_fan_label[4].dev_attr.attr,
	&cpld_fan_label[5].dev_attr.attr,
	&cpld_fan_label[6].dev_attr.attr,
	&cpld_fan_label[7].dev_attr.attr,
	&cpld_fan_label[8].dev_attr.attr,
	&cpld_fan_label[9].dev_attr.attr,
	&cpld_fan_reg_access[0].dev_attr.attr,
	&cpld_fan_reg_access[1].dev_attr.attr,
	&cpld_fan_temp_input[0].dev_attr.attr,
	&cpld_fan_temp_input[1].dev_attr.attr,
	&cpld_fan_temp_input[2].dev_attr.attr,
	&cpld_fan_temp_input[3].dev_attr.attr,
	&cpld_fan_temp_input[4].dev_attr.attr,
	&cpld_fan_temp_input[5].dev_attr.attr,
	&cpld_fan_temp_input[6].dev_attr.attr,
	&cpld_fan_temp_input[7].dev_attr.attr,
	&cpld_fan_temp_input[8].dev_attr.attr,
	&cpld_fan_temp_label[0].dev_attr.attr,
	&cpld_fan_temp_label[1].dev_attr.attr,
	&cpld_fan_temp_label[2].dev_attr.attr,
	&cpld_fan_temp_label[3].dev_attr.attr,
	&cpld_fan_temp_label[4].dev_attr.attr,
	&cpld_fan_temp_label[5].dev_attr.attr,
	&cpld_fan_temp_label[6].dev_attr.attr,
	NULL
};

static const struct attribute_group ec_fan_cpld_group = {
	.attrs = ec_fan_cpld_attributes,
};
__ATTRIBUTE_GROUPS(ec_fan_cpld);

static int ec_fan_cpld_probe(struct i2c_client *client,
	const struct i2c_device_id *id)
{
	struct ec_fan_cpld_data *data;
	struct device *dev = &client->dev;
	struct device *hwmon_dev;
	int i;

	data = devm_kzalloc(&client->dev, sizeof(struct ec_fan_cpld_data),
			GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	i2c_set_clientdata(client, data);
	data->client = client;
	mutex_init(&data->update_lock);

	for( i=0; i<2; i++ ){
		data->sled_temp[i] = CPLD_TEMP_MIN;
	}

	/* Everything is ready, now register the working device */
	hwmon_dev = devm_hwmon_device_register_with_groups(dev, client->name, data, ec_fan_cpld_groups);
	if (IS_ERR(hwmon_dev)) {
		return PTR_ERR(hwmon_dev);
	}

	dev_info(dev, "%s: sensor '%s'\n", dev_name(hwmon_dev), client->name);
	return 0;
}

static const struct i2c_device_id ec_fan_cpld_id[] = {
	{ "ec_fan_cpld", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ec_fan_cpld_id);

static const struct of_device_id ec_fan_cpld_of_match[] = {
	{ .compatible = "edge-core,ec_fan_cpld2" },
	{}
};
MODULE_DEVICE_TABLE(of, ec_fan_cpld_of_match);

static struct i2c_driver ec_fan_cpld_driver = {
	.class          = I2C_CLASS_HWMON,
	.driver = {
		.name = "ec_fan_cpld_drv",
		.of_match_table = ec_fan_cpld_of_match,
	},
	.probe          = ec_fan_cpld_probe,
	.id_table       = ec_fan_cpld_id,
};

module_i2c_driver(ec_fan_cpld_driver);
MODULE_AUTHOR("Simon Fan <simon_fan@edge-core.com>");
MODULE_DESCRIPTION("Edge-Core Network CPLD FAN driver");
MODULE_LICENSE("GPL");
