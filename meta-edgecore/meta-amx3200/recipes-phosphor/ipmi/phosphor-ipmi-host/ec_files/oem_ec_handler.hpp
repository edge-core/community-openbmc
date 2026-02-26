#pragma once

#include <stdint.h>

#define CPLD_DEVS_NUM_MAX 2
#define CPLD_FPGA_IDX 0
#define CPLD_FAN_CPLD_IDX 1

#define CPLD_FPGA_ADDR 0x60
#define CPLD_FAN_CPLD_ADDR 0x33

#define FAN_NUMBER_MAX   5
#define EC_FAN_PWM_FULL     15
#define EC_FAN_TARGET_TORANCE   10

#define TEMP_NUMBER_MAX 6

#define PSU_DATA_MAX  (PSU_FN_IDX + 1)
#define PSU_TEMP_NUM  3
#define PSU_VI_IDX    0
#define PSU_VO_IDX    1
#define PSU_II_IDX    2
#define PSU_IO_IDX    3
#define PSU_PI_IDX    4
#define PSU_PO_IDX    5
#define PSU_TP_IDX    6
#define PSU_FN_IDX    (PSU_TP_IDX + PSU_TEMP_NUM)

#define PSU_NUMBER_MAX   2
#define PSU_DC_TYPE  0
#define PSU_AC_TYPE_LOW  1
#define PSU_AC_TYPE_HIGH  2
#define PSU_AC_TYPE_DC  3
//#define PSU_EEPROM_MODEL_SERIES_OFFSET  0x29
//#define PSU_EEPROM_MODEL_SERIES_LEN  4
#define FRU_DATA_LEN   32
#define SERVICE_ALL_INACTIVE   0x0F

//LED Color Define
#define SYSTEM_LED_OFF          0x00
#define SYSTEM_LED_BLINK    	0x01
#define SYSTEM_LED_RED          0x02
#define SYSTEM_LED_RED_BLINK    0x03
#define SYSTEM_LED_GREEN        0x04
#define SYSTEM_LED_GREEN_BLINK  0x05
#define SYSTEM_LED_YELLOW       0x06
#define SYSTEM_LED_YELLOW_BLINK 0x07
#define SYSTEM_LED_BLUE         0x08
#define SYSTEM_LED_BLUE_BLINK   0x09
#define SYSTEM_LED_AMBER        0x10
#define SYSTEM_LED_AMBER_BLINK  0x11
#define SYSTEM_LED_ORANGE       0x20
#define SYSTEM_LED_ORANGE_BLINK 0x21

#define FPGA_COLOR_GREEN_BIT    0x01
#define FPGA_COLOR_AMBER_BIT    0x02

#define FPGA_COLOR_BLUE_BIT     0x00
#define FPGA_COLOR_RED_BIT      0x00
#define FPGA_COLOR_ORANGE_BIT   0x00

#define LED_COLOR_TYPE_NUM      5

#define PERSISTENT_DATA_START_I2C_SCAN  1
#define PERSISTENT_DATA_STOP_I2C_SCAN   2
#define PERSISTENT_DATA_START_FAN_CTRL  3
#define PERSISTENT_DATA_STOP_FAN_CTRL   4

/*BMC updater define*/
#define BMC_UPDATER_IMG_ID_LEN    8  /*71b5a4cc*/
#define BMC_UPDATER_IMG_ID_BYTE   4  /*71 b5 a4 cc*/

#define IPMI_FAN_PARAM_TARGET   0x020

// IPMI commands for App net functions.
enum ipmi_netfn_oem_ec_cmds
{
    // Get capability bits
    IPMI_CMD_GET_QSFP_DATA = 0x10,
    IPMI_CMD_SET_QSFP_DATA = 0x11,
    IPMI_CMD_GET_THERMAL_DATA = 0x12,
    IPMI_CMD_SET_THERMAL_DATA = 0x13,
    IPMI_CMD_GET_FAN_DATA = 0x14,
    IPMI_CMD_SET_FAN_PWM = 0x15,
    IPMI_CMD_GET_PSU_DATA = 0x16,
    IPMI_CMD_GET_EEPROM_DATA = 0x18,
    IPMI_CMD_SET_EEPROM_DATA = 0x19,
    IPMI_CMD_GET_STATUS_LED = 0x1A,
    IPMI_CMD_SET_STATUS_LED = 0x1B,
    IPMI_CMD_GET_SFP_DATA = 0x1C,
    IPMI_CMD_SET_SFP_DATA = 0x1D,
    IPMI_CMD_GET_CPLD_VERSION = 0x20,
    IPMI_CMD_GET_CPLD_DATA = 0x22,
    IPMI_CMD_SET_CPLD_DATA = 0x23,
    IPMI_CMD_POST_CODE = 0x36,
    IPMI_CMD_STOP_I2C_SCAN = 0x60,
    IPMI_CMD_START_I2C_SCAN = 0x61,
    IPMI_CMD_I2C_SWITCH = 0x63,
    IPMI_CMD_BMC_HALT = 0x64,
    IPMI_CMD_RESET_CMD = 0x65,
    IPMI_CMD_SET_FACTORY_TEST = 0x91,
    IPMI_CMD_GET_I2c_TEST_RESULT = 0x92,
    IPMI_CMD_GET_I2c_TEST_LOG = 0x93,
    IPMI_CMD_POWER_CMD = 0x94,
    IPMI_CMD_GET_SCAN_STATUS = 0x95,
    IPMI_CMD_GET_FLASH_ID = 0x96,
    IPMI_CMD_SWITCH_FLASH = 0x98,
    IPMI_CMD_GET_EEPROM_MAC = 0x9A,
    IPMI_CMD_SET_EEPROM_MAC = 0x9B,
    IPMI_CMD_GET_DBUS_UPDATER_STATUS = 0x9C,
    IPMI_CMD_SET_DBUS_UPDATER_STATUS = 0x9D,
    IPMI_CMD_PECI_CHECK = 0x9E,
    IPMI_CMD_SPI_TEST = 0xA0,
    IPMI_CMD_GET_BOARD_INFO = 0xA1,
    IPMI_CMD_I2C_TEST = 0xA2,
    IPMI_CMD_JTAG_TEST = 0xA3,
    IPMI_CMD_PSU_TEST = 0xA4,
    IPMI_CMD_TMP_TEST = 0xA5,
    IPMI_CMD_SET_FAN_TEST = 0xA6,
    IPMI_CMD_GET_FAN_TEST = 0xA7,
    IPMI_CMD_FAN_TEST = 0xAF,
    IPMI_CMD_POWER_TEST = 0xA8,
    IPMI_CMD_GET_BMC_INFO = 0xA9,
    IPMI_CMD_DDR_TEST = 0xAA,
    IPMI_CMD_I2c_READ_BYTE = 0xAB,
    IPMI_CMD_I2c_READ_WORD = 0xAC,
    IPMI_CMD_I2c_WRITE_BYTE = 0xAD,
    IPMI_CMD_I2c_WRITE_WORD = 0xAE,
    IPMI_CMD_PHYTOOL_READ = 0xB0,
    IPMI_CMD_PHYTOOL_WRITE = 0xB1,
    IPMI_CMD_BUTTON_TEST = 0xB2,
    IPMI_CMD_TRAFFIC_TEST = 0xB3,
    IPMI_CMD_PCIE_TEST = 0xB4,
};

typedef struct oem_ec_fan_get_per_fan_s
{
    uint8_t present;
    uint8_t pwm;
    uint8_t speed[2];
} oem_ec_fan_get_per_fan_t;

typedef struct oem_ec_fan_get_s
{
    oem_ec_fan_get_per_fan_t fan_data[2*FAN_NUMBER_MAX];
    uint8_t fan_dir[2];
} oem_ec_fan_get_t;

typedef struct oem_ec_fan_target_per_fan_s
{
    uint8_t target[2];
    uint8_t tolerance;
} oem_ec_fan_target_per_fan_t;

typedef struct oem_ec_fan_target_s
{
    oem_ec_fan_target_per_fan_t data_target[2*FAN_NUMBER_MAX];
} oem_ec_fan_target_t;

typedef struct oem_ec_psu_get_s
{
    uint8_t present;
    uint8_t temp_fault;
    uint8_t pg_from_fpga;
    uint8_t pg_from_pmbus;
    uint8_t volt_over;
    uint8_t current_over;
    uint8_t poweron;
    uint8_t vin[3];
    uint8_t vout[3];
    uint8_t iin[3];
    uint8_t iout[3];
    uint8_t pin[4];
    uint8_t pout[4];
    uint8_t temperature[PSU_TEMP_NUM][2];
    uint8_t fan_speed[2];
    uint8_t vout_mode;
} oem_ec_psu_get_t;

typedef struct oem_ec_psu_temp_threshold_s
{
    uint8_t crit[2];
    uint8_t lcrit[2];
} oem_ec_psu_temp_threshold_t;

typedef struct oem_ec_psu_data_s
{
    uint8_t fandir;
    uint8_t type;
    oem_ec_psu_temp_threshold_t temp_thresold[PSU_TEMP_NUM];
    uint8_t in1_crit[3];
    uint8_t in1_max[3];
    uint8_t in1_min[3];
    uint8_t in1_lcrit[3];
    uint8_t in2_crit[3];
    uint8_t in2_lcrit[3];
    uint8_t curr1_crit[3];
    uint8_t curr2_crit[3];
    uint8_t power1_crit[4];
    uint8_t power2_crit[4];
} oem_ec_psu_data_t;

enum ipmi_oem_ec_psu_get_params
{
    IPMI_PSU_GET_MODEL = 0x10,
    IPMI_PSU_GET_SERIAL = 0x011,
    IPMI_PSU_GET_MFRID = 0x012,
    IPMI_PSU_GET_FANDIR = 0x013,
    IPMI_PSU_GET_VER = 0x014,
    IPMI_PSU_GET_DATA = 0x020,
};

//enum ipmi_oem_ec_qsfp_sfp_get_params
//{
//    IPMI_QSFP_PRESENT_STATUS   = 0x10,
//    IPMI_QSFP_RESET_STATUS     = 0x11,
//    IPMI_SFP_TXDISABLE_STATUS  = 0x01,
//    IPMI_SFP_PRESENT_STATUS    = 0x10,
//    IPMI_SFP_TXFAULT_STATUS    = 0x12,
//    IPMI_SFP_RXLOSS_STATUS     = 0x13,
//};
//
typedef struct oem_ec_temp_get_per_temp_s
{
    uint8_t i2c_addr;
    uint8_t status;
    uint8_t degree;
} oem_ec_temp_get_per_temp_t;

typedef struct oem_ec_temp_get_s
{
    oem_ec_temp_get_per_temp_t temp_data[TEMP_NUMBER_MAX];
} oem_ec_temp_get_t;

enum ec_cmd_system_led
{
    ec_oem_led_loc = 0,
    ec_oem_led_fan,
    ec_oem_led_diag,
    ec_oem_led_power,
    ec_oem_led_max
};

enum ec_system_led_color
{
    ec_oem_led_blue = 0,
    ec_oem_led_green,
    ec_oem_led_red,
    ec_oem_led_colors_max
};

typedef struct oem_ec_system_led_s
{
    uint8_t led_value[ec_oem_led_max];
} oem_ec_system_led_t;

//typedef struct oem_ec_system_qsfp_s
//{
//    uint8_t qsfp_info[24];
//} oem_ec_system_qsfp_t;
//
//typedef struct oem_ec_system_sfp_s
//{
//    uint8_t sfp_info[2];
//} oem_ec_system_sfp_t;
//

#define COLD_START_SYSTEM 0
#define COLD_START_CPU    1
#define WARM_RESTART_CPU  2
int run_power_reset(int type);

