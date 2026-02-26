#***************************************
#* system type=linux|uboot
#***************************************
CONFIG_SYSTEM=linux

#***************************************
#* Some build system might not be able to build these interface,
#* Disable it if you have problem building that.
#***************************************
# CONFIG_I2C=y|n
CONFIG_I2C=y
# CONFIG_IO_MEM=32|64|n
CONFIG_IO_MEM=64
# CONFIG_IO_PORT=y|n
CONFIG_IO_PORT=n
CONFIG_SYSGPIO=n
CONFIG_SPI=y
CONFIG_BUSYWAIT_DELAY=n
