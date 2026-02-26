#define  SYS_HWMON_PATH_FMT       "/sys/class/hwmon/hwmon%d/"
#define  SYS_I2C_DEV_PATH_FMT     "/sys/bus/i2c/devices/%d-00%x/hwmon/"
#define  CPU_POWER_GOOD           "power_state"
#define  POWER_GOOD           0

static const int cpu_fpga_i2c_bus = 0;
static const int cpu_fpga_i2c_addr = 0x0;
