include $(TOPDIR)/color.mk

DEPFLAGS=-MT $@ -MMD -MP -MF $@.depend
CFLAGS+=$(DEPFLAGS)

deps:=$(SRCS:%.c=%.o.depend)
target_deps:=$(addprefix $(BUILDDIR)/,$(deps))

clean::
	@printf '$(call CLEAN_STRING,Removing $(deps)\n)'
	-$(QUIET)rm $(target_deps)

-include $(target_deps)

