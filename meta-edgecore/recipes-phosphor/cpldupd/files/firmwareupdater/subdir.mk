#$(SUBDIRS) $(SRCS)

include $(TOPDIR)/color.mk

.PHONY: all clean $(SUBDIRS) $(subdirs_clean)

subdirs_clean=$(addsuffix _clean,$(SUBDIRS))
objs=$(SRCS:%.c=%.o)
target_objs=$(addprefix $(BUILDDIR)/,$(objs))

#double colon rule can have differet action(recipes) with different prequest on the same target.
#singe colon rule can have only one action(recipes) with different prequest on the same target. 
all:: $(SUBDIRS) $(target_objs)

$(SUBDIRS):
	$(QUIET)$(MAKE) -C $@ all


$(BUILDDIR)/%.o: %.c | $(BUILDDIR)
	$(QUIET)printf '$(call INFO_STRING,Building $(CURDIR)/$<\n)'
	$(QUIET)$(CC) $(CFLAGS) -c $< -o $@
	
$(BUILDDIR):
	mkdir -p $(BUILDDIR)


clean:: $(subdirs_clean)
ifneq ($(objs),)
	@printf '$(call CLEAN_STRING,Removing object files\n)'
	-rm -r $(target_objs)
endif

%_clean:
	$(QUIET)$(MAKE) -C $* clean
