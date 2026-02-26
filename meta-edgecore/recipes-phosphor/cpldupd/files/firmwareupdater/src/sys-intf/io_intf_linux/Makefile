SUBDIRS:=
SRCS:=

include $(CFGFILE)

ifeq ($(CONFIG_IO_PORT),y)
SRCS+=io_port.c
endif

ifneq ($(CONFIG_IO_MEM),n)
    ifeq ($(CONFIG_IO_MEM),64)
        #MEM_FLAGS = -DMEM64 -D_LARGEFILE64_SOURCE=1
        #Working with address greater than 4GB on 32bit Linux
        MEM_FLAGS = -D_FILE_OFFSET_BITS=64
    endif
    
SRCS+=memory.c
endif

ifeq ($(CONFIG_I2C),y)
SRCS+=i2c.c
endif

ifeq ($(CONFIG_SYSGPIO),y)
SRCS+=sys_gpio.c
endif

ifeq ($(CONFIG_SPI),y)
SRCS+=spi.c
endif

$(BUILDDIR)/io_port.o: io_port.c
	$(CC) -O2 $(CFLAGS) -c $< -o $@

$(BUILDDIR)/i2c.o: i2c.c
	$(CC) $(CFLAGS) $(I2C_FLAGS) -c $< -o $@

$(BUILDDIR)/memory.o: memory.c
	$(CC) -O2 $(CFLAGS) $(MEM_FLAGS) -c $< -o $@

include $(TOPDIR)/subdir.mk
include $(TOPDIR)/depend.mk

