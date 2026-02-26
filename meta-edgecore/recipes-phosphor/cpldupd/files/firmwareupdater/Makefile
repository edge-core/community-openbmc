TOPDIR=$(shell pwd)
BUILDDIR?=$(TOPDIR)/build
TARGET?=cpldupd
MAKE?=make
CFGFILE?=$(TOPDIR)/config.mk
QUIET=@

#default of CC is cc
ifeq ($(CC),cc)
    ifeq ($(CROSS_COMPILE),)
        $(error Please export CC or CROSS_COMPILE)
    endif 
    CC=$(CROSS_COMPILE)gcc
endif

CC?=$(CROSS_COMPILE)gcc

CFLAGS:= -I$(TOPDIR)/include
CFLAGS+= -Wall -w

$(info ************************)
$(info $$TOPDIR is [${TOPDIR}])
$(info $$BUILDDIR is [${BUILDDIR}])
$(info $$TARGET is [${TARGET}])
$(info $$CC is [${CC}])
$(info $$CROSS_COMPILE is [${CROSS_COMPILE}])
$(info $$CFLAGS is [${CFLAGS}])
$(info $$CFGFILE is [${CFGFILE}])
$(info $$KERNDIR is [${KERNDIR}])
$(info ************************)

DATE=$(shell date +-%Y-%m-%d)

export TOPDIR
export CC
export CFLAGS
export CFGFILE
export BUILDDIR
export QUIET

SUBDIRS=chips src jtags

#.SUFFIXES: disable build-in rule
.SUFFIXES:
.PHONY: test release

test: $(BUILDDIR)/$(TARGET)
	$(QUIET)cp $< $<$(DATE)-test

release: $(BUILDDIR)/$(TARGET)
	$(QUIET)$(TOPDIR)/release.sh
	$(QUIET)cp $< $<$(DATE)-release

$(BUILDDIR)/$(TARGET): $(TOPDIR)/chips/Makefile $(TOPDIR)/jtags/Makefile $(TOPDIR)/jtags/gen_device.c $(SUBDIRS)
	$(QUIET)$(eval OBJECTS=$(shell find $(BUILDDIR) -name "*.o"))
	$(QUIET)$(CC) -static -o $@ $(OBJECTS)

include $(TOPDIR)/subdir.mk

clean::
	@printf '$(call CLEAN_STRING,Removing $$BUILDDIR/$$TARGET\n)'
	-rm $(BUILDDIR)/$(TARGET)
	
distclean::
	@printf '$(call CLEAN_STRING,Removing chips/Makefile jtags/Makefile jtags/gen_device.c\n)'
	-rm $(TOPDIR)/chips/Makefile
	-rm $(TOPDIR)/jtags/Makefile
	-rm $(TOPDIR)/jtags/gen_device.c
	@printf '$(call CLEAN_STRING,Removing .config.board\n)'
	-rm .config.board
	@printf '$(call CLEAN_STRING,Removing $$BUILDDIR\n)'
	-rm -rf $(BUILDDIR)

$(TOPDIR)/chips/Makefile: .config.board
	@printf '$(call INFO_STRING,Generate chip Makefile\n)'
	$(TOPDIR)/scripts/gen_makefile_chip.sh
$(TOPDIR)/jtags/Makefile: .config.board
	@printf '$(call INFO_STRING,Generate jtag Makefile\n)'
	$(TOPDIR)/scripts/gen_makefile_jtag.sh
$(TOPDIR)/jtags/gen_device.c: .config.board
	@printf '$(call INFO_STRING,Generate gen_drvice.c\n)'
	$(TOPDIR)/scripts/gen_device.sh $(TOPDIR)/.config.board $(TOPDIR)/config.mk
	
#make xxx.board before run make
.config.board: 
	@printf '$(call ERROR_STRING,please run make xxx.board first\n)'
	@echo "Available boards:"
	@ls $(TOPDIR)/boards
	@exit 1
%.board: distclean
	@[ -e $(TOPDIR)/boards/$*.board ] || ( printf "boards/$*.board not exist\n" && return 1 )
	@cat $(TOPDIR)/boards/$*.board > .config.board
	@printf '$(call INFO_STRING,Generate .config.board\n)'
	@printf '$(call INFO_STRING,Please run 'make' to build $*\n)'
