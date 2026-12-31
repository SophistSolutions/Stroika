#
# What Stroika's makefiles, and those of an application built on Stroika (as Skel makes them), share: the build's directories,
# what runs a configuration's CMake build from a recipe (StroikaFindCMake, StroikaFindJobs, ...), and what gets a
# configuration's settings (StroikaConfigurationSettings). Then, DEPRECATED, what make's own build (before Stroika v3.0d26)
# compiled and linked with: @see DEPRECATED BELOW.
# This has no dependencies (besides gnu make)
#
# NB: we export variables like ECHO since they dont change from makefile to makefile and pass the values to submakes and avoid being recomputed/re-fetched(performance tweek on make)
#

#
## REMINDER ABOUT GNU MAKEFILES
#
#	In GNU Make, the assignment operators := and = define how and when variables are expanded. Specifically: 
#		:= (immediate expansion): The right-hand side of the assignment is expanded immediately when the makefile is parsed. 
#			This means any variables or functions on the right side are evaluated at that moment.
#		= (deferred expansion): The right-hand side of the assignment is not expanded until the variable is 
#			actually used in a rule or another context where it's needed. This allows variables to 
#			refer to other variables that might be defined later in the makefile. 
#


#
## THE DIRECTORIES A STROIKA BUILD USES
#
#	Each is an absolute path ending in /. On Windows the build root's DirectoryLayout.mk writes them C:/... (which make,
#	Cygwin, MSYS and native Windows tools all read); what a makefile computes itself (StroikaSourceRoot, $(abspath ...))
#	is spelled as the make in use spells it (/c/... for MSYS, /cygdrive/c/... for Cygwin) - so compare two directories
#	only through $(realpath ...).
#
#	The source trees:
#
#		StroikaSourceRoot
#			The top of the Stroika source tree. Each makefile sets it itself, from its own position
#			(StroikaSourceRoot := $(abspath ../../)/), as it needs it to include this file. (Before Stroika v3.0d26,
#			StroikaRoot.)
#
#		TOP_ROOT
#			The top of the project being built. An application built on Stroika (as Skel sets one up) sets it to its own
#			top directory, its StroikaSourceRoot being $(TOP_ROOT)ThirdPartyComponents/Stroika/StroikaRoot/; building
#			Stroika itself, it defaults to StroikaSourceRoot (below). Messages show paths relative to it
#			(Build/Scripts/SubstituteBackVariables).
#
#	The build root, and what it says:
#
#		StroikaIntermediateFilesRoot	(default $(TOP_ROOT)IntermediateFiles/)
#			The build root - as CMake's -B names a build directory: the directory that says where everything else is.
#			It holds the objects, generated files, third-party component builds, each configuration's Toolchain.cmake
#			(the configuration as a CMake toolchain file, which ApplyConfiguration writes from its .xml) - and what makes it a
#			build root:
#				DirectoryLayout.mk		the directories below, each absolute (and the TOP_ROOT it builds, checked)
#				ConfigurationFiles/		the named configurations
#				Makefile				make run there builds the project (TOP_ROOT) into it
#			Build/Scripts/MakeBuildRoot makes one, and nothing else does - where the build goes is a choice, never made
#			for you: make (but make help) and configure stop without one, printing the MakeBuildRoot command line that
#			would make it. make clobber keeps those three; make distclean deletes the lot. Each source tree needs its
#			own: two sharing one would share configurations and objects.
#
#		StroikaConfigurationFilesDir	($(StroikaIntermediateFilesRoot)ConfigurationFiles/)
#			The named configurations, <name>.xml, which configure writes.
#
#		StroikaBuildsRoot				(MakeBuildRoot --builds-root; by default $(TOP_ROOT)Builds/)
#			The products: a directory per configuration, StroikaPlatformTargetBuildDir. Stroika has no install step -
#			the tests, the samples and applications built on Stroika all use the libraries from here.
#
#		StroikaPlatformTargetBuildDir	($(StroikaBuildsRoot)$(CONFIGURATION)/ - defined below)
#			One configuration's products: lib/, include/, bin/, Tests/, the samples. Also the --prefix the
#			third-party components install into.
#
#	A make finds the build root through StroikaIntermediateFilesRoot - from the environment (a parent make exports it),
#	make's command line, a makefile before this is included, or the default - TOP_ROOT's, so an application made by Skel
#	(which sets TOP_ROOT in each makefile) has its own, shared with the Stroika inside it - or by being run in the build
#	root itself. The rest is the build root's to say:
#	StroikaBuildsRoot, given any other way, must match it. They are exported, so scripts run from make (configure,
#	ApplyConfiguration, GetConfigurations, ...) see them; run by hand, the scripts find them the same way
#	(Build/Lib/Python/DirectoryLayout.py).
#
ifndef StroikaSourceRoot
ifdef StroikaRoot
$(error StroikaRoot is named StroikaSourceRoot since Stroika v3.0d26: rename it in this makefile (@see the Stroika v3.0d26 upgrade notes, Release-Notes.md))
endif
$(error StroikaSourceRoot must be defined before including SharedMakeVariables-Default.mk)
endif
export StroikaSourceRoot

ifndef TOP_ROOT
export TOP_ROOT	:=	$(StroikaSourceRoot)
endif

StroikaIntermediateFilesRoot	?=	$(TOP_ROOT)IntermediateFiles/
ifneq ($(abspath $(StroikaIntermediateFilesRoot))/,$(StroikaIntermediateFilesRoot))
$(error StroikaIntermediateFilesRoot must be an absolute path ending in / (got "$(StroikaIntermediateFilesRoot)"))
endif

# all, unless the including makefile names its own before including this one (the top Makefile's is help)
.DEFAULT_GOAL	:=	$(or $(.DEFAULT_GOAL),all)

StroikaDirectoryLayout_	:=	$(StroikaIntermediateFilesRoot)DirectoryLayout.mk
ifeq ($(wildcard $(StroikaDirectoryLayout_)),)
# The MakeBuildRoot command line, run in TOP_ROOT, that makes the build root this make looks for (as DirectoryLayout.py's)
# - where the products go is the caller's choice, which nothing here knows
StroikaMakeBuildRootCommand_	:=	$(patsubst $(TOP_ROOT)%,%,$(StroikaSourceRoot))Build/Scripts/MakeBuildRoot$(if $(filter-out $(TOP_ROOT)IntermediateFiles/,$(StroikaIntermediateFilesRoot)), --top-root . --intermediate-files-root $(StroikaIntermediateFilesRoot) --builds-root <products-directory>)
$(info No build root at $(StroikaIntermediateFilesRoot) (no DirectoryLayout.mk). To make it, run in $(TOP_ROOT):)
$(info $(subst x, ,xxxx)$(StroikaMakeBuildRootCommand_))
# make help needs none
ifneq ($(filter-out help,$(or $(MAKECMDGOALS),$(.DEFAULT_GOAL))),)
$(error No build root (Build/Scripts/MakeBuildRoot --help))
endif
else
StroikaIntermediateFilesRootFound_	:=	$(StroikaIntermediateFilesRoot)
StroikaBuildsRootGiven_				:=	$(StroikaBuildsRoot)
include $(StroikaDirectoryLayout_)
ifneq ($(realpath $(StroikaIntermediateFilesRoot)),$(realpath $(StroikaIntermediateFilesRootFound_)))
$(error $(StroikaDirectoryLayout_) was written for the build root $(StroikaIntermediateFilesRoot) - was it moved or copied? (Build/Scripts/MakeBuildRoot makes a new one))
endif
ifneq ($(realpath $(StroikaDirectoryLayoutTopRoot)),$(realpath $(TOP_ROOT)))
$(error The build root $(StroikaIntermediateFilesRoot) builds $(StroikaDirectoryLayoutTopRoot), not this TOP_ROOT ($(TOP_ROOT)): each source tree needs its own (Build/Scripts/MakeBuildRoot))
endif
ifneq ($(origin StroikaBuildsRoot),file)
$(error StroikaBuildsRoot was given on the $(origin StroikaBuildsRoot), but the build root says where it is: $(StroikaDirectoryLayout_))
endif
ifneq ($(StroikaBuildsRootGiven_),)
ifneq ($(StroikaBuildsRootGiven_),$(StroikaBuildsRoot))
$(error StroikaBuildsRoot is $(StroikaBuildsRootGiven_) here, but $(StroikaDirectoryLayout_) says $(StroikaBuildsRoot))
endif
endif
export StroikaIntermediateFilesRoot StroikaConfigurationFilesDir StroikaBuildsRoot
endif

# A recipe command deleting what the build put in the build root, but not what makes it one: DirectoryLayout.mk, its
# Makefile and its configurations (make clobber; make distclean deletes those too)
StroikaClobberIntermediateFiles	=	for f_ in $(StroikaIntermediateFilesRoot)* $(StroikaIntermediateFilesRoot).[!.]* ; do\
	case "$$f_" in */ConfigurationFiles|*/DirectoryLayout.mk|*/Makefile) ;; *) rm -rf "$$f_";; esac;\
	done

# A recipe's start, setting cmake_ to the configuration's cmake, and ctest_ to the ctest beside it: with Visual Studio,
# Visual Studio's own; else those on PATH -
#     @$(StroikaFindCMake) && "$$cmake_" --preset $(CONFIGURATION)
StroikaFindCMake = cmake_="$$($(StroikaSourceRoot)Build/Scripts/GetConfigurationParameter $(CONFIGURATION) CMAKE)" &&\
	case "$$cmake_" in [A-Za-z]:/*) cmake_="$$(cygpath --unix "$$cmake_")";; esac &&\
	case "$$cmake_" in */*) ctest_="$$(dirname "$$cmake_")/ctest";; *) ctest_=ctest;; esac

# A recipe's start, before running cmake: cd to the current directory with any symbolic link in its path resolved. MSYS2 and
# Cygwin hand a native Windows program the current directory as the shell spelled it - through ~/Sandbox -> C:\Sandbox, say -
# and CMake records that in its build files, which then work only for a process allowed to follow that link (Windows'
# Redirection Guard stops some from following one a non-administrator made). Linux and macOS give the resolved path anyway -
#     @$(StroikaCDResolvingSymbolicLinks) && $(StroikaFindCMake) && "$$cmake_" --preset $(CONFIGURATION)
StroikaCDResolvingSymbolicLinks = cd "$$(pwd -P)"

# The environment cmake runs in (as `$(StroikaCMakeEnv) cmake ...`): MFLAGS removed, and MAKEFLAGS - this make's, see
# StroikaFindJobs below - replaced by --no-print-directory. With the Unix Makefiles generator cmake's build runs make, which
# runs make again, each printing "Entering directory" and "Leaving directory" with the build's absolute path: thousands of
# lines in a regression run's log, which otherwise keeps its paths relative to the source root. Only make reads MAKEFLAGS (a
# recursive make passes it on, and cmake's own runs of make, in the third-party components' build too, get it from the
# environment), so the Ninja and Visual Studio generators are unaffected, as an argument after cmake --build's -- would not be.
StroikaCMakeEnv = env -u MFLAGS MAKEFLAGS=--no-print-directory

# And jobs_ to the jobs make was given (-jN), for cmake's build - a build of its own, given them as
# CMAKE_BUILD_PARALLEL_LEVEL, which the third-party components' build takes too (Stroika's CMakeLists.txt) - so not
# given this make's MAKEFLAGS: its jobserver, its -s and -k. A -j with no count - as macOS's GNU make 3.81 passes on any
# -jN - is CMAKE_BUILD_PARALLEL_LEVEL's jobs, if that is set, else one per processor -
#     @$(StroikaFindCMake) && $(StroikaFindJobs) && $(StroikaCMakeEnv) $${jobs_:+CMAKE_BUILD_PARALLEL_LEVEL=$$jobs_} "$$cmake_" --build --preset $(CONFIGURATION)
StroikaFindJobs = jobs_="$$(echo " $$MAKEFLAGS" | sed -n 's/.* -j\([0-9][0-9]*\).*/\1/p')" &&\
	if [ -z "$$jobs_" ] && echo " $$MAKEFLAGS " | grep -q -e ' -j '; then jobs_="$${CMAKE_BUILD_PARALLEL_LEVEL:-$$(getconf _NPROCESSORS_ONLN)}"; fi

# And prefix_ to PREFIX= (an installation of Stroika: make install's, skel-test's) as the configuration's cmake takes it -
# absolute (as given, relative to where make runs), and a Windows path for a Windows cmake, as Path_ gives any other path -
#     @$(StroikaFindCMake) && $(StroikaFindPrefix) && "$$cmake_" --install "$$(Path_ <its build directory>)" --prefix "$$prefix_"
StroikaFindPrefix = case "$$(command -v "$$cmake_")" in /usr/bin/*) Path_ () { echo "$$1"; };; *) Path_ () { cygpath --mixed "$$1" 2>/dev/null || echo "$$1"; };; esac &&\
	case "$(PREFIX)" in /*|[A-Za-z]:*) prefix_="$(PREFIX)";; *) prefix_="$$PWD/$(PREFIX)";; esac &&\
	prefix_="$$(Path_ "$$prefix_")"

# Put before the command of every $(shell ...) that runs a script, or a make, reading these directories:
#     $(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurations --quiet)
# GNU make passes its exported variables to a $(shell ...) only from version 4.4; before that, a $(shell ...) gets just
# the environment make itself was started with - so a build root set on make's command line, or in a makefile (as
# Skel's templates do), would not reach it. Recipes need nothing: every version passes them exported variables. The rest
# follows from the build root.
# Delete this, and its uses, once the oldest GNU make Stroika supports is 4.4 (as of 2026-11: macOS ships 3.81 - and
# never anything newer, as later versions are GPLv3 - and Ubuntu 22.04 and 24.04 ship 4.3).
StroikaDirectoryLayoutEnv	:=	StroikaIntermediateFilesRoot="$(StroikaIntermediateFilesRoot)" TOP_ROOT="$(TOP_ROOT)"

# Settings of the configuration (CONFIGURATION), as make variables - this sets those three:
#	$(call StroikaConfigurationSettings,ARCH TargetPlatforms STRIP)
# The variables are set at the call, so put it before any ifeq or $(shell ...) that uses them. Call it once, with all that the
# makefile needs: a call's time is nearly all Python starting (GetConfigurationParameter), however many settings it gets. Where
# CONFIGURATION is empty, or names no configuration, it sets nothing and prints nothing.
StroikaConfigurationSettings = $(if $(wildcard $(StroikaConfigurationFilesDir)$(CONFIGURATION).xml),$(eval $(subst @NEWLINE@,$(StroikaNewline_),$(shell $(StroikaDirectoryLayoutEnv) $(StroikaSourceRoot)Build/Scripts/GetConfigurationParameter --make $(CONFIGURATION) $1))))
define StroikaNewline_


endef
# A #, for the assignments GetConfigurationParameter --make writes
StroikaHash_	:=	\#



#
# Based on https://stackoverflow.com/questions/714100/os-detecting-makefile/52062069#52062069
#	Enumeration of common DETECTED_HOST_OS to check for if #if code
#			Cygwin
#			MSYS
#			Linux
#			Darwin
#
#	exported so scripts invoked from recipes can just use it, instead of each re-running
#	Build/Scripts/DetectedHostOS for itself (and so it can be overridden on a make command line)
export DETECTED_HOST_OS	:=	$(shell $(StroikaSourceRoot)Build/Scripts/DetectedHostOS)
#
#	The names the host matches (Build/Lib/Python/HostOS.py says what each means): its DETECTED_HOST_OS, then its group -
#	Windows (MSYS or Cygwin) or Unix. So either Windows shell is
#		ifneq ($(filter Windows,$(StroikaHostOSNames)),)
#	Asked once, by the first make, which exports it to the rest: a python start in every sub-make adds up on Windows.
ifeq ($(origin StroikaHostOSNames),undefined)
export StroikaHostOSNames	:=	$(shell DETECTED_HOST_OS=$(DETECTED_HOST_OS) $(StroikaSourceRoot)Build/Scripts/HostOSMatches --list)
endif



# intentionally export just as a performance hack (a sub-make inherits it, so does not call GetDefaultShellVariable again).
# And simple (:=): that runs the script once even in a make that never uses ECHO, where a recursive (=) one would not run it
# at all - but would run it every time it is expanded, and make expands each exported variable for every shell it starts
# (each recipe line, and since make 4.4 each $(shell ...)): many times a compile, slow on Windows. Every build uses ECHO.
# nb we need to define ECHO at all (instead of using echo) because of some braindead default echo implementations, like AIX
ifndef ECHO
export ECHO:=	$(shell $(StroikaSourceRoot)Build/Scripts/GetDefaultShellVariable ECHO)
endif

FUNCTION_CAPITALIZE_WORD=$(shell $(ECHO) $1 | tr '[:lower:]' '[:upper:]' | cut -c 1-1)$(shell $(ECHO) $1 | cut -c 2-99)

# intentionally export cuz sometimes MAKE_INDENT_LEVEL doesnt go up as fast as MAKELEVEL, and so submakes work out
# looking better with less explicit setting
export MAKE_INDENT_LEVEL?=$(MAKELEVEL)

# intentionally DONT set export for this cuz it could vary from makefile to makefile
SHELL?=/bin/bash


#
#	StroikaPlatformTargetBuildDir: @see THE DIRECTORIES A STROIKA BUILD USES, at the top of this file
#
ifndef StroikaPlatformTargetBuildDir
	StroikaPlatformTargetBuildDir		:=	$(StroikaBuildsRoot)$(CONFIGURATION)/
endif


#
# Workaround MSYS compatabilty issues with microsoft visual C++ tools.
#		Note: MSYS2_ENV_CONV_EXCL doesn't appear necessary (as of 2022-01-25)
#	    NOTE: As of 2025-06-10, this does still appear to be needed (didnt dig into why) but build of sqlite fails without it
#             on Windows with MSYS2
#
ifeq ($(DETECTED_HOST_OS),MSYS)
# See https://www.msys2.org/docs/filesystem-paths/
export MSYS2_ARG_CONV_EXCL=*
endif



#
## DEPRECATED BELOW - since Stroika v3.0d27, to the end of this file
#
#	What make's own build, gone since Stroika v3.0d26, compiled and linked with - and Configuration.mk, all of a configuration's
#	settings as make variables. Nothing of Stroika's uses them: they are here for an application's makefiles. Those that build its
#	own sources should build them with CMake instead, as Skel's templates do; one that only needs a setting or two (e.g. to make
#	an installer) gets them with StroikaConfigurationSettings, above.
#
#	When deleting it, put here: unexport CPPFLAGS CFLAGS CXXFLAGS. Setting them, below, keeps those of the environment make was
#	started in from the builds it runs: some third-party components', and CMake's with Visual Studio, would add them to the
#	configuration's.
#

ifneq ($(CONFIGURATION),)
	#no error if missing cuz could be doing make clobber
	-include $(StroikaIntermediateFilesRoot)$(CONFIGURATION)/Configuration.mk
endif

#
# If ECHO_BUILD_LINES is set to 1, the makefile default rules will echo the build line details
#
ECHO_BUILD_LINES?=0

#
#	WRITE_PREPROCESSOR_OUTPUT if set in make commandline, then .i files written next to each .o file
#
WRITE_PREPROCESSOR_OUTPUT?=0


#
#
#
ifndef ObjDir
	ObjDir		:=	./
endif
#
#	ObjDir_ToolsSafe: ObjDir in a form safe to pass to the build TOOLS (the compiler) - for ObjDir on a compile line, such
#	as -I${ObjDir_ToolsSafe} for headers generated beside the objects (.embed files). With Visual Studio, make runs under
#	MSYS2 or Cygwin, so ObjDir is a POSIX path (/c/... or /cygdrive/c/...) that cl.exe, a native Windows program, does not
#	understand; cygpath --mixed gives C:/... (drive letter, forward slashes), which cl.exe and the shell both accept.
#	Elsewhere it is just ObjDir.
#
ifeq (VisualStudio.Net,$(findstring VisualStudio.Net,$(BuildPlatform)))
ObjDir_ToolsSafe	=	$(shell cygpath --mixed ${ObjDir})
else
ObjDir_ToolsSafe	=	${ObjDir}
endif

#
#	StroikaLibDir
#
#		Directory where the library (.lib, or .a) Stroika libraries are found (Builds/$(CONFIGURATION)/)
#
#		Note - StroikaLibDir was StroikaPlatformTargetBuildDir (aka $(StroikaSourceRoot)Builds/$(CONFIGURATION)/)	before Stroika 3.0d21
#		but was switched to this format to be more consistent with how pkgconfig works.
#
ifndef StroikaLibDir
	StroikaLibDir		:=	$(StroikaPlatformTargetBuildDir)lib/
endif


#
# StroikaFoundationLib and StroikaFrameworksLib are both defined for sake of dependency management, but probably
# should not be used directly in makefiles - instead depend on .pc files (as of 2025-07-03)
#
ifndef StroikaFoundationLib
ifeq (${BuildPlatform}, Unix)
	StroikaFoundationLib		:=	$(StroikaLibDir)libstroika-foundation$(LIB_SUFFIX)
else
	StroikaFoundationLib		:=	$(StroikaLibDir)stroika-foundation$(LIB_SUFFIX)
endif
endif
ifndef StroikaFrameworksLib
ifeq (${BuildPlatform}, Unix)
	StroikaFrameworksLib		:=	$(StroikaLibDir)libstroika-frameworks$(LIB_SUFFIX)
else
	StroikaFrameworksLib		:=	$(StroikaLibDir)stroika-frameworks$(LIB_SUFFIX)
endif
endif

#
#	StroikaLibs
#
# 		StroikaLibs defined for sake of dependency management, but probably
# 		should not be used directly in makefiles - instead depend on .pc files (as of 2025-07-03)
#
ifndef StroikaLibs
	# Intentionally use '=' instead of ':=' so argument variables can get re-evaluated
	# NOTE - for UNIX linker - we must put libraries that depend on other libraries first
	# in the list, since the linker doesn't make multiple passes (crazy)
	StroikaLibs			:=	$(StroikaFrameworksLib) $(StroikaFoundationLib)
endif




ifndef HTMLViewCompiler
	HTMLViewCompiler	:=	"${StroikaPlatformTargetBuildDir}bin/HTMLViewCompiler"
endif


#
# Big picture point of this - is to add tools stored in non-standard locations (like some SDK subdirectory)
# into the path, so they can be invoked. We use an absolute paths for the commands we invoke (like CC)
# but these in turn sometimes invoke other things (like C-Pre-Processor) and so we must make sure they have
# their path variable setup properly to find those things (cmake maybe a better modern example).
#
# Note - before Stroika 2.1r1, we would annotate each needed cmake or cc etc line with 
# something lile:
#		PATH=${TOOLS_PATH_ADDITIONS}:${PATH})
# which also works, but this is slightly simpler, and less reliant to careful scripting
# at the point of call (bash is a shitty language).
#
# @todo if needed, could make this somehow conditional, or embed a conditional in impl of
# PATH_FOR_TOOLPATH_ADDITION_IF_NEED
#
ifneq ($(TOOLS_PATH_ADDITIONS),)
# Guarded so this happens exactly ONCE. Without the guard every nested make re-prepends
# TOOLS_PATH_ADDITIONS to the PATH it inherited, so six levels down (where the installers live)
# PATH carries six copies of it - ~9K of duplicated environment handed to every child process,
# and build logs nobody can read. STROIKA_TOOLS_PATH_ADDED_ is exported, so sub-makes see it and
# skip; $(if ...) evaluates at CALL time, which also covers being called twice within one make.
PATCH_PATH_FOR_TOOLPATH_ADDITION_IF_NEEDED=\
$(if $(STROIKA_TOOLS_PATH_ADDED_),,$(eval export STROIKA_TOOLS_PATH_ADDED_=1)$(eval export PATH=$(shell cygpath --unix --path "${TOOLS_PATH_ADDITIONS}"):${shell echo $$PATH}))
endif



#
#
#
ifeq ($(DETECTED_HOST_OS),Darwin)
SED=gsed
else
SED=sed
endif


# Common values include
#		o	stroika-platform
#		o	stroika-foundation
#		o	stroika-frameworks
#	But - define in your makefile
ifndef PackageDependencies
# will soon be no default?
PackageDependencies	:=	stroika-frameworks
endif

#
# Makefiles have 3 varaibles (by convention - not well documented anywhere)
#	CPPFLAGS	(for running c-pre-processor)
#	CFLAGS		(specific to C compiler, not including CPPFLAGS)
#	CXXFLAGS	(specific to c++ compiler, not including CPPFLAGS)
#
#	NOTE - not sure about any of these defintitions - cuz not well defined, and not well documented.
#	
#	pkgconfig - in contrast - has a single cflags element whch it uses for all of these
#
#	Use script SplitCFLAGS to split back into these three categories
#
#	\note delayed evaluation
# 		  often users will APPEND to CPPFLAGS which itself will force the evaluation
#
ifeq ($(wildcard $(StroikaLibDir)pkgconfig/stroika-frameworks.pc),)
CPPFLAGS       :=
CFLAGS         :=
CXXFLAGS       :=
else
ifeq (VisualStudio,$(findstring VisualStudio,$(BuildPlatform)))
# use $(shell instead of $$() for windows else fails - probably due to my not knowing how to fully enuf disable path covnersions
CPPFLAGS       =       $$(${StroikaSourceRoot}Build/Scripts/SplitCFLAGS --type=CPPFLAGS -- $$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --cflags-only-other ${PackageDependencies})) $(shell PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --msvc --cflags-only-I ${PackageDependencies})
else
CPPFLAGS       =       $$(${StroikaSourceRoot}Build/Scripts/SplitCFLAGS --type=CPPFLAGS -- $$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --cflags-only-other ${PackageDependencies})) $$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --cflags-only-I ${PackageDependencies})
endif
CFLAGS         =       $$(${StroikaSourceRoot}Build/Scripts/SplitCFLAGS --type=CFLAGS -- $$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --cflags-only-other ${PackageDependencies}))
CXXFLAGS       =       $$(${StroikaSourceRoot}Build/Scripts/SplitCFLAGS --type=CXXFLAGS -- $$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --cflags-only-other ${PackageDependencies}))
endif


#
# This macro takes two arguments:
#	$1 input src name
#	$2 OUTFILE OBJ name
#
# Intentionally use '=' instead of ':=' so argument variables can get re-evaluated
#
ifeq (Unix,$(BuildPlatform))
DEFAULT_CC_LINE=\
	"$(CC)" \
		$(CPPFLAGS) \
		$(CFLAGS) \
		-c $1 \
		-o $2
else ifeq (VisualStudio.Net,$(findstring VisualStudio.Net,$(BuildPlatform)))
# See the note on DEFAULT_CXX_LINE below: filtering cl.exe's filename echo must NOT be done by piping
# the compiler into sed, or the compiler's exit status is lost and compile errors return 0.
DEFAULT_CC_LINE=\
	ccOut_=$$("$(CC)" \
		$(CPPFLAGS) \
		$(CFLAGS) \
		-c $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		-Fo$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2)); \
	ccRC_=$$?; \
	printf '%s\n' "$$ccOut_" | sed -n '1!p'; \
	exit $$ccRC_
endif


#
# This macro takes two arguments:
#	$1 input src name
#	$2 OUTFILE OBJ name
#
# note slightly confusingly, CPP is 'c pre processor' not c++ (which is CXX)
#
# Intentionally use '=' instead of ':=' so argument variables can get re-evaluated
#
ifeq (Unix,$(BuildPlatform))
DEFAULT_CPP_LINE=\
	"$(CXX)" \
		$(CPPFLAGS) \
		$(CXXFLAGS) \
		-E $1 \
		> $(shell dirname $2)/$(shell basename $2 .o).i
DEFAULT_CXX_LINE=\
	"$(CXX)" \
		$(CPPFLAGS) \
		$(CXXFLAGS) \
		-c $1 \
		-o $2
else ifeq (VisualStudio.Net,$(findstring VisualStudio.Net,$(BuildPlatform)))
# NB: cl.exe echoes the source file name as its first line of output, which these filter out with
# 'sed -n 1!p'. Do NOT do that by piping the compiler into sed: a pipeline's exit status is its LAST
# element's, so sed's success masks the compiler's failure and EVERY compile error silently returns 0
# (the build then limps on and dies later at link time with a confusing 'LNK1181: cannot open input
# file ...obj', the missing .obj being the consequence rather than the cause).
# So capture stdout first, keep the compiler's own status, and filter afterwards. stderr is left
# alone so diagnostics written there still stream straight through.
DEFAULT_CPP_LINE=\
	"$(CXX)" \
		$(CPPFLAGS) \
		$(CXXFLAGS) \
		-E $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		> $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(shell dirname $2)/$(shell basename $2 .obj)).i \
		2>&1
DEFAULT_CXX_LINE=\
	cxxOut_=$$("$(CXX)" \
		$(CPPFLAGS) \
		$(CXXFLAGS) \
		-c $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		-Fo$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2)); \
	cxxRC_=$$?; \
	printf '%s\n' "$$cxxOut_" | sed -n '1!p'; \
	exit $$cxxRC_
endif






#
# This macro (DEFAULT_LIBRARY_GEN_LINE) takes two arguments:
#	$1 OUTFILE library name
#	$2 list of OBJS
#
#	\note immediate evaluation (though would be nice todo delayed - just hard to construct that way)
#	@todo rewrite as delayed evaluation - maybe parameterize like I did for linkLine with args passed in
#
DEFAULT_LIBRARY_GEN_LINE=
ifneq ($(AR),)
DEFAULT_LIBRARY_GEN_LINE	+=	"$(AR)" cr $1 $2;
endif
ifneq ($(RANLIB),)
DEFAULT_LIBRARY_GEN_LINE	+=	"$(RANLIB)" $1
endif
ifneq ($(LIBTOOL),)
LIBTOOLFLAGS += -nologo
LIBTOOLFLAGS += -MACHINE:${WIN_LIBCOMPATIBLE_ARCH}
ifeq (-GL,$(findstring -GL,$(CXXFLAGS)))
LIBTOOLFLAGS += -LTCG
endif
ifneq ($(findstring Windows,$(TargetPlatforms)),)
# Windows now tends to run out of command-line space (depending on root dir name) - and this helps (see https://www.gnu.org/software/make/manual/html_node/File-Function.html)
DEFAULT_LIBRARY_GEN_LINE+=\
	$(shell mkdir -p `dirname $1`)\
	$(file > $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1).in,$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2))\
	"$(LIBTOOL)" \
		-OUT:$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		${LIBTOOLFLAGS} \
		@$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1).in; \
	rm -f $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1).in
else
DEFAULT_LIBRARY_GEN_LINE+=\
	"$(LIBTOOL)" \
		-OUT:$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		${LIBTOOLFLAGS} \
		$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2)
endif
endif


ifneq ($(LinkTime_CopyFilesToEXEDir),)
# private - dont ref DEFAULT_LINK_LINE_EXTRA_TEXT_ directly
DEFAULT_LINK_LINE_EXTRA_TEXT_ = && (cp $(LinkTime_CopyFilesToEXEDir) $(shell dirname $1) || echo "...ignored")
endif


#
# The DEFAULT_LINK_LINE macro produces a 'LINK' line from the given arguments
#	$1 is the output file name (EXE)
#	$2 [optional argument - defaults to stroika-frameworks] pkg-config dependencies for pkg-config --libs call (e.g. stroika-frameworks, stroika-foundation, or stroika-platform)
#   $3 [optional argument - defaults to empty] EXTRA LDFLAGS BEFORE OBJS
#	$4 [optional argument - defaults to empty] EXTRA LDFLAGS AFTER OBJS - and after $2's libraries: so not a library that uses
#	   Stroika. GNU ld reads each archive once, in order, so the Stroika symbols only that library uses stay undefined (MSVC's
#	   linker does not care about the order, which hides the mistake there). Such a library goes in $2, as a .pc with
#	   'Requires: stroika-frameworks' - pkg-config then lists it before Stroika's libraries.
#
#	\note delayed evaluation
#	\note does NOT use Platform_LDFLAGS or LDFLAGS (takes as argumements basically)
#	\note it is a recipe LINE, not just a command: it must begin its recipe line (after any @ or -), as in
#		  @$(call DEFAULT_LINK_LINE, $@, stroika-frameworks)
#		  because it may start with make's '+' prefix (see DEFAULT_LINK_LINE_JOBSERVER_PREFIX_)
#
ifeq (VisualStudio,$(findstring VisualStudio,$(BuildPlatform)))
# WEIRD - need to use $(shell instead of $$() for MSYS else fails - probably due to my not knowing how to fully enuf disable path covnersions
# for MSYS and CYGWIN --LGP 2025-07-02
DEFAULT_LINK_LINE=\
	"$(LINKER)" \
		$3 \
		${OUT_ARG_PREFIX_NATIVE}$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(Objs)) \
		$(shell PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" ${StroikaSourceRoot}Build/Scripts/pkg-config-msvc --static --libs $(if $2,$2,stroika-frameworks))\
		$4 \
		$(call DEFAULT_LINK_LINE_EXTRA_TEXT_, $1)
else
#
# gcc's LTO link (-flto=N, configure) runs its LTRANS jobs under make's jobserver when it can reach it - whatever N, which
# applies only where it cannot (configure says more). GNU make before 4.4 hands its jobserver (inherited file descriptors)
# only to recipe lines marked '+', so such links get that prefix there (which also makes 'make -n' run them). make 4.4's
# jobserver is a named fifo any child can open, so it needs none.
#
DEFAULT_LINK_LINE_JOBSERVER_PREFIX_=$(if $(and $(findstring -flto=,$(Platform_LinkerArgs_ExtraPrefix)),$(filter 3.% 4.0% 4.1% 4.2% 4.3%,$(MAKE_VERSION))),+)
DEFAULT_LINK_LINE=\
	$(DEFAULT_LINK_LINE_JOBSERVER_PREFIX_)"$(LINKER)" \
		$3 \
		${OUT_ARG_PREFIX_NATIVE}$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1) \
		$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(Objs)) \
		$$(PKG_CONFIG_PATH="${PKG_CONFIG_PATH}" pkg-config --static --libs $(if $2,$2,stroika-frameworks)) \
		$4 \
		$(call DEFAULT_LINK_LINE_EXTRA_TEXT_,$1)
endif

#
#	Combination of all the LDFLAGS for the platform/basics
#	This OFTEN cannot be used directly as the flags may need to be spread out differently (see DEFAULT_LINK_LINE)
#
#	\note delayed evaluation
#
Platform_LDFLAGS	=	${Platform_LinkerArgs_ExtraPrefix} ${Platform_LinkerArgs_LibPath} ${Platform_LinkerArgs_LibDependencies} ${Platform_LinkerArgs_ExtraSuffix}


#
# Intentionally use '=' instead of ':=' so argument variables can get re-evaluated (e.g. things added to CPPFLAGS get added to MIDL_FLAGS)
#
ifeq (VisualStudio.Net,$(findstring VisualStudio.Net,$(BuildPlatform)))
MIDL_FLAGS=		${CPPFLAGS} -nologo -W1 -char signed

DEFAULT_MIDL_LINE=\
	"$(MIDL)" \
			-iid $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$4)\
			$(MIDL_FLAGS)\
			-h $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$3) \
			-tlb $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2) \
			-target "NT60" \
			$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1)
endif



#
# Intentionally use '=' instead of ':=' so argument variables can get re-evaluated (e.g. things added to CPPFLAGS get added to RC_FLAGS)
#
ifeq (VisualStudio.Net,$(findstring VisualStudio.Net,$(BuildPlatform)))
RC_FLAGS	=      ${CPPFLAGS} \
						-nologo \
						-I"$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$(StroikaIntermediateFilesRoot)$(CONFIGURATION))"

DEFAULT_RC_LINE=\
	"$(RC)" \
			$(RC_FLAGS)\
			-Fo $(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$2) \
			$(call FUNCTION_CONVERT_FILEPATH_TO_COMPILER_NATIVE,$1)
endif


FUNCTION_QUOTE_QUOTE_CHARACTERS_FOR_SHELL=$(subst ",\",$1)
