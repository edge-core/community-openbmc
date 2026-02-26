SUBDIRS:=
SRCS:=

include $(CFGFILE)

ifeq ($(CONFIG_IO_PORT),y)
SRCS+=io_port.c
endif

ifeq ($(CONFIG_IO_MEM),y)
SRCS+=memory.c
endif

ifeq ($(CONFIG_I2C),y)
SRCS+=i2c.c
endif

include $(TOPDIR)/subdir.mk
include $(TOPDIR)/depend.mk

io_port.o: io_port.c
	$(CC) -O2 $(CFLAGS) -c $< -o $@
