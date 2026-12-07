export TOP_ROOT?=$(shell realpath ../../)/
export StroikaSourceRoot?=$(shell realpath StroikaRoot)/

include $(StroikaSourceRoot)Build/Lib/Make/SharedMakeVariables-Default.mk

all:	apply-patches
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import Build {$(CONFIGURATION)}:"
	@$(StroikaSourceRoot)Build/Scripts/CheckValidConfiguration $(CONFIGURATION)
	@$(MAKE) --directory=StroikaRoot --no-print-directory libraries CONFIGURATION=$(CONFIGURATION) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import Build Stroika CONFIGURATION=$(CONFIGURATION)...done"


### Patches/<V>/*.patch: fixes this application needs in Stroika V (StroikaRoot's STROIKA_VERSION) until a Stroika release
### has them, each applied to StroikaRoot's sources once. A directory for another version is not applied: the Stroika
### upgrade that passed it deletes it. A header edit rebuilds nothing, so a configuration whose Stroika libraries were
### built before a patch was applied needs make CONFIGURATION=<C> clobber.
### (safe.directory: in a build container, the mounted checkout's owner is another user, whose repository git would
### otherwise refuse)
PATCHES_DIR_	:=	Patches/$(shell cat $(StroikaSourceRoot)STROIKA_VERSION)
GIT_STROIKA_	:=	git -c safe.directory='*' -C $(StroikaSourceRoot)

.PHONY:	apply-patches unapply-patches
apply-patches:
	@for d in $(filter-out $(PATCHES_DIR_)/,$(wildcard Patches/*/)) ; do \
		$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WARNING: ThirdPartyComponents/Stroika/$$d is for another Stroika version: not applied";\
	done
	@for p in $(wildcard $(PATCHES_DIR_)/*.patch) ; do \
		if $(GIT_STROIKA_) apply --cached --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "WARNING: ThirdPartyComponents/Stroika/$$p is in Stroika's own sources now: delete it";\
		elif $(GIT_STROIKA_) apply --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			: ;\
		elif $(GIT_STROIKA_) apply $(CURDIR)/$$p ; then \
			$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Applied Stroika patch ThirdPartyComponents/Stroika/$$p (a configuration built before it needs make clobber)";\
		else \
			$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ERROR: ThirdPartyComponents/Stroika/$$p does not apply to StroikaRoot";\
			exit 1;\
		fi;\
	done

### Removes the patches applied (none of Stroika's own sources): for make distclean, and so the submodule can move
unapply-patches:
	@for p in $(wildcard $(PATCHES_DIR_)/*.patch) ; do \
		if ! $(GIT_STROIKA_) apply --cached --reverse --check $(CURDIR)/$$p 2> /dev/null && $(GIT_STROIKA_) apply --reverse --check $(CURDIR)/$$p 2> /dev/null ; then \
			$(GIT_STROIKA_) apply --reverse $(CURDIR)/$$p && $(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "Removed Stroika patch ThirdPartyComponents/Stroika/$$p";\
		fi;\
	done


clean clobber:
	@$(StroikaSourceRoot)Build/Scripts/PrintLevelLeader $(MAKE_INDENT_LEVEL) && $(ECHO) "ThirdPartyComponents/Stroika-Import $(call FUNCTION_CAPITALIZE_WORD,$@) {$(CONFIGURATION)}:"
	@$(MAKE) --directory=StroikaRoot --no-print-directory --silent $@ CONFIGURATION=$(CONFIGURATION) MAKE_INDENT_LEVEL=$$(($(MAKE_INDENT_LEVEL)+1))
