include $(CFGFILE)
include $(TOPDIR)/version.mk

ifeq ($(CONFIG_SYSTEM),linux)
SRCS=main_linux.c
SUBDIRS+=io_intf_linux
else ifeq ($(CONFIG_SYSTEM),uboot)
SRCS=main_uboot.c
SUBDIRS+=io_intf_uboot
endif

ifeq ($(CONFIG_BUSYWAIT_DELAY),y)
CFLAGS+=-DDELAY_BY_BUSYWAIT=1
endif

CFLAGS+=-DCONFIG_VERSION=\"$(CONFIG_VERSION)\"

include $(TOPDIR)/subdir.mk
include $(TOPDIR)/depend.mk
