#
# The configuration's third-party components. Each <name>/CMakeLists.txt builds one: its source archive from Origs-Cache
# (downloaded there when missing), configured with the configuration's toolchain file, built, and installed into the
# configuration's Builds directory (STROIKA_BUILDS_DIR) - where Stroika's own CMake build finds it (the top
# CMakeLists.txt, which builds this as it is configured). For one configuration:
#     cmake -S ThirdPartyComponents -B <build directory> -DCMAKE_TOOLCHAIN_FILE=<build root>/<configuration>/Toolchain.cmake
#     CMAKE_BUILD_PARALLEL_LEVEL=8 cmake --build <build directory>
# The jobs: the components build side by side, as far as they do not depend on each other, and share
# CMAKE_BUILD_PARALLEL_LEVEL's (make's -jN sets it) - make's job slots, or StroikaTakeJobSlots_'s (ConanSteps.cmake). curl
# builds here on UNIX only, as Stroika uses it only there.
#
cmake_minimum_required (VERSION 3.22)
project (StroikaThirdPartyComponents LANGUAGES NONE)

# the configuration's settings for each component's build, and StroikaThirdPartyComponent, which each <name>/CMakeLists.txt
# calls
include ("${CMAKE_CURRENT_SOURCE_DIR}/StroikaThirdPartyComponent.cmake")

#
# The components Conan keeps (StroikaComponentFromConan): built by their recipes here the first time a configuration needs
# one, and found in Conan's cache after that - by any build tree on the machine. One left out of this list is built here, in
# this build tree.
#
set (STROIKA_THIRD_PARTY_FROM_CONAN zlib zstd c-ares StrawberryPerl openssl curl boost mongo-cxx-driver libxml2 Xerces sqlite lzma fmtlib HinnantDate GoogleTest WIX)
# Those of them that take longest to build: where the components do not share make's job slots, these are given most of the jobs
# (StroikaTakeJobSlots_, in ConanSteps.cmake). Not OpenSSL with Visual Studio: nmake builds it, one job at a time.
set (STROIKA_THIRD_PARTY_LARGE boost mongo-cxx-driver)
if (NOT STROIKA_BUILD_PLATFORM MATCHES "^VisualStudio")
    list (APPEND STROIKA_THIRD_PARTY_LARGE openssl)
endif ()
# Conan, where the configuration builds a component (configure's --<component> use): one that builds none - each no, or
# use-system - needs no Conan installed. make checks for it by the same rule (check-prerequisite-tools-current-configuration).
get_cmake_property (variables_ VARIABLES)
list (FILTER variables_ INCLUDE REGEX "^STROIKA_FEATURE_")
set (buildsComponents_ OFF)
foreach (variable_ IN LISTS variables_)
    if ("${${variable_}}" STREQUAL "use")
        set (buildsComponents_ ON)
    endif ()
endforeach ()
if (buildsComponents_ AND STROIKA_THIRD_PARTY_FROM_CONAN)
    find_program (STROIKA_CONAN conan REQUIRED)
    # What of the configuration every component's package is kept for (StroikaConanConfiguration_ adds what each one's build uses):
    #   - its toolchain file: the compilers and flags - less its comments, which name the configuration;
    #   - its generator, which can change what a component installs: mongo-cxx-driver's library names carry the Visual Studio
    #     toolset only under a Visual Studio generator;
    #   - its compilers' versions, as a compiler upgraded in place keeps its path (/usr/bin/g++-15) - but not MSVC's, whose path
    #     holds it (.../MSVC/14.52.37025/...).
    file (READ "${CMAKE_TOOLCHAIN_FILE}" STROIKA_CONAN_CONFIGURATION)
    string (REGEX REPLACE "#[^\n]*\n" "" STROIKA_CONAN_CONFIGURATION "${STROIKA_CONAN_CONFIGURATION}")
    string (APPEND STROIKA_CONAN_CONFIGURATION "generator: ${CMAKE_GENERATOR}|${CMAKE_GENERATOR_PLATFORM}|${CMAKE_GENERATOR_TOOLSET}\n")
    if (NOT STROIKA_BUILD_PLATFORM MATCHES "^VisualStudio")
        foreach (compiler_ IN ITEMS "${CMAKE_C_COMPILER}" "${CMAKE_CXX_COMPILER}")
            execute_process (COMMAND "${compiler_}" --version OUTPUT_VARIABLE compilerVersion_ COMMAND_ERROR_IS_FATAL ANY)
            string (REGEX REPLACE "\n.*" "" compilerVersion_ "${compilerVersion_}")
            string (APPEND STROIKA_CONAN_CONFIGURATION "compiler: ${compilerVersion_}\n")
        endforeach ()
    endif ()
    # its profile: just the OS building - which Conan needs, to write its scripts for its shell - as the components declare no
    # settings (so it is no part of a package's identity)
    set (os_ "${CMAKE_HOST_SYSTEM_NAME}")
    if (os_ STREQUAL "Darwin")
        set (os_ Macos)
    endif ()
    set (STROIKA_CONAN_PROFILE "${CMAKE_CURRENT_BINARY_DIR}/conan-profile")
    file (WRITE "${STROIKA_CONAN_PROFILE}" "# Stroika's third-party components declare no settings: the configuration is an option (conanfile.py)\n[settings]\nos=${os_}\n")
    # What a component's own build uses as this one does: its generator - with Visual Studio's platform, toolset and instance,
    # or the make program (Ninja's) - the toolchain file, the archives, and, with a multi-configuration generator (Visual
    # Studio's), the build type
    set (STROIKA_CONFIGURE_ARGUMENTS ${STROIKA_THIRD_PARTY_GENERATOR_ARGS} "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
        "-DSTROIKA_ORIGS_CACHE=${STROIKA_ORIGS_CACHE}")
    foreach (setting_ IN ITEMS CMAKE_GENERATOR_INSTANCE CMAKE_MAKE_PROGRAM)
        if (${setting_} AND NOT (setting_ STREQUAL "CMAKE_MAKE_PROGRAM" AND CMAKE_GENERATOR MATCHES "^Visual Studio"))
            list (APPEND STROIKA_CONFIGURE_ARGUMENTS "-D${setting_}=${${setting_}}")
        endif ()
    endforeach ()
    set (STROIKA_BUILD_TYPE)
    get_property (multiConfig_ GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if (multiConfig_)
        set (STROIKA_BUILD_TYPE ${STROIKA_THIRD_PARTY_BUILD_TYPE})
    endif ()
    # How many jobs this build runs at once where CMAKE_BUILD_PARALLEL_LEVEL does not say: as CMake's Makefiles do, one - and
    # as Ninja and Visual Studio's msbuild, one per processor
    set (STROIKA_JOBS 1)
    if (NOT CMAKE_GENERATOR MATCHES "Makefiles")
        cmake_host_system_information (RESULT STROIKA_JOBS QUERY NUMBER_OF_LOGICAL_CORES)
    endif ()
    file (MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/job-slots")
    # the lock each Conan command is run with, in Conan's home: so builds sharing its cache - which is not safe for two at
    # once - take turns
    execute_process (COMMAND "${STROIKA_CONAN}" config home OUTPUT_VARIABLE STROIKA_CONAN_HOME OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    file (TO_CMAKE_PATH "${STROIKA_CONAN_HOME}" STROIKA_CONAN_HOME)
    set (STROIKA_CONAN_LOCK "${STROIKA_CONAN_HOME}/stroika-third-party.lock")
endif ()

#
# StroikaConanPackage_ (<variable> <directory>)
#
# The component in <directory> as Conan names its package (conanfile.py): stroika-<directory> in lower case, as Conan requires
# of a name, and its recipe's version (set (version_ ...)) - <variable>_PACKAGE, <variable>_VERSION, and <variable>, the two
# as a reference. The recipe is read as this build is configured, so it is one of the files that configures this build
# again when changed (CMAKE_CONFIGURE_DEPENDS): else the Conan steps written with the version before (conan.cmake) run on.
#
function (StroikaConanPackage_ variable directory)
    set (recipe_ "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/CMakeLists.txt")
    set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${recipe_}")
    file (STRINGS "${recipe_}" version_ REGEX "^set \\(version_ ")
    string (REGEX REPLACE "^set \\(version_ ([^) ]+)\\).*" "\\1" version_ "${version_}")
    string (TOLOWER "stroika-${directory}" package_)
    set (${variable}_PACKAGE ${package_} PARENT_SCOPE)
    set (${variable}_VERSION ${version_} PARENT_SCOPE)
    set (${variable} ${package_}/${version_} PARENT_SCOPE)
endfunction ()

#
# StroikaRecipeFiles_ (<variable> <directory>)
#
# The files of the recipe in <directory>, as conanfile.py exports them (exports, export_sources): its own, and those every
# recipe has.
#
function (StroikaRecipeFiles_ variable directory)
    file (GLOB_RECURSE files_ LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/*")
    list (FILTER files_ EXCLUDE REGEX "/${directory}/(CURRENT|ORIGS|ORIGs)")
    foreach (file_ IN ITEMS conanfile.py StroikaDeploy.py StroikaThirdPartyComponent.cmake RemoveFiles.cmake)
        list (APPEND files_ "${CMAKE_CURRENT_SOURCE_DIR}/${file_}")
    endforeach ()
    set (${variable} "${files_}" PARENT_SCOPE)
endfunction ()

#
# StroikaConanConfiguration_ (<variable> <directory>)
#
# The configuration, as Conan knows it for the component in <directory>: conanfile.py's option "configuration", a digest of
# just what that component's build uses. So configurations that differ only in something else (e.g. whether they build Xerces,
# or Stroika's own preprocessor definitions) share its package, as do build trees anywhere on the machine:
#   - STROIKA_CONAN_CONFIGURATION, above;
#   - the platform's include directories: a compiler finds its headers there, and Windows' SDK, whether or not a recipe names them;
#   - each of the configuration's Stroika settings (Stroika-Configuration.cmake) that the files building it name - found by
#     looking in those files, so that a recipe can start using a setting with nothing to change here. A name with a computed
#     part (STROIKA_PLATFORM_${language_}_FLAGS) stands for every setting it could be.
# Less what only names this build tree (its paths become <tree>) or this configuration - and STROIKA_BASH, the shell make runs in,
# which the components' builds use only to find patch: so on Windows, builds under MSYS2 and Cygwin share their packages. Each
# shell's build of the components is therefore tested only where the shells do not share a cache: CI's jobs, and the Windows
# docker regression runs. AGENTS.md ("Which platforms and compilers get tested") says to keep both there.
# One that compiles nothing (NO_SOURCES: StrawberryPerl, WIX) uses none of the configuration: one package for them all.
#
# What was digested is in conan-configuration.txt, in the component's binary directory: comparing two configurations' says why
# they do not share a package.
#
function (StroikaConanConfiguration_ variable directory)
    set (notUsed_ STROIKA_CONFIGURATION STROIKA_CONFIGURATION_FILE STROIKA_BUILDS_DIR STROIKA_BASH)
    # the settings its files name, each as a regular expression - and this build configured again when one of those files changes
    StroikaRecipeFiles_ (files_ ${directory})
    set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${files_})
    set (named_ STROIKA_PLATFORM_INCLUDE_DIRECTORIES)
    set (compiles_ ON)
    foreach (file_ IN LISTS files_)
        file (READ "${file_}" text_)
        string (REGEX MATCHALL "STROIKA_([A-Za-z0-9_]|\\$\\{[A-Za-z0-9_]+\\})+" names_ "${text_}")
        list (APPEND named_ ${names_})
        if (text_ MATCHES "\n *NO_SOURCES\n" AND NOT file_ MATCHES "/StroikaThirdPartyComponent.cmake$")
            set (compiles_ OFF)
        endif ()
    endforeach ()
    list (REMOVE_DUPLICATES named_)
    list (TRANSFORM named_ REPLACE "\\$\\{[A-Za-z0-9_]+\\}" "[A-Za-z0-9_]+")
    list (JOIN named_ "|" named_)
    # of those the configuration sets, their values
    file (READ "${configurationDir_}/Stroika-Configuration.cmake" text_)
    string (REGEX MATCHALL "set\\(STROIKA_[A-Za-z0-9_]+" settings_ "${text_}")
    list (TRANSFORM settings_ REPLACE "^set\\(" "")
    list (REMOVE_ITEM settings_ ${notUsed_})
    list (FILTER settings_ INCLUDE REGEX "^(${named_})$")
    set (configuration_ "${STROIKA_CONAN_CONFIGURATION}")
    foreach (setting_ IN LISTS settings_)
        string (APPEND configuration_ "${setting_}: ${${setting_}}\n")
    endforeach ()
    cmake_path (GET configurationDir_ PARENT_PATH buildRoot_)
    cmake_path (GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH sourceRoot_)
    foreach (path_ IN ITEMS "${STROIKA_BUILDS_DIR}" "${buildRoot_}" "${sourceRoot_}")
        string (REPLACE "${path_}" "<tree>" configuration_ "${configuration_}")
    endforeach ()
    if (NOT compiles_)
        set (configuration_ "any: it compiles nothing\n")
    endif ()
    file (WRITE "${CMAKE_CURRENT_BINARY_DIR}/${directory}/conan-configuration.txt" "${configuration_}")
    string (SHA256 digest_ "${configuration_}")
    set (${variable} ${digest_} PARENT_SCOPE)
endfunction ()

#
# StroikaConanStepsOf_ (<directory> [DEPENDS <component>...] [TOOLS <component>...])
#
# What the steps of the component in <directory>, and of each built on it, are given of it, kept as global properties:
# STROIKA_CONAN_OPTIONS_<directory>, Conan's arguments for its package's options (conanfile.py), and STROIKA_CONAN_SET_<directory>,
# the lines that set its variables in their scripts (ConanSteps.cmake).
#
function (StroikaConanStepsOf_ directory)
    cmake_parse_arguments (PARSE_ARGV 1 arg "" "" "DEPENDS;TOOLS")
    StroikaConanPackage_ (this ${directory})
    StroikaRecipeFiles_ (files_ ${directory})
    StroikaConanConfiguration_ (configuration_ ${directory})
    foreach (list_ IN ITEMS DEPENDS TOOLS)
        set (${list_}_)
        foreach (component_ IN LISTS arg_${list_})
            StroikaConanPackage_ (package ${component_})
            list (APPEND ${list_}_ ${package})
        endforeach ()
    endforeach ()
    set (settings_ "set (DIRECTORY_${this} [==[${directory}]==])\nset (CONFIGURATION_${this} ${configuration_})\n")
    set (large_ OFF)
    if (directory IN_LIST STROIKA_THIRD_PARTY_LARGE)
        set (large_ ON)
    endif ()
    string (APPEND settings_ "set (LARGE_${this} ${large_})\nset (DEPENDS_${this} ${DEPENDS_})\nset (TOOLS_${this} ${TOOLS_})\n")
    list (JOIN files_ "]==] [==[" files_)
    string (APPEND settings_ "set (FILES_${this} [==[${files_}]==])\n")
    set_property (GLOBAL PROPERTY STROIKA_CONAN_SET_${directory} "${settings_}")
    list (JOIN DEPENDS_ "," DEPENDS_)
    list (JOIN TOOLS_ "," TOOLS_)
    set_property (GLOBAL PROPERTY STROIKA_CONAN_OPTIONS_${directory} -o:a "${this_PACKAGE}/*:configuration=${configuration_}"
        -o:a "${this_PACKAGE}/*:depends=${DEPENDS_}" -o:a "${this_PACKAGE}/*:tools=${TOOLS_}")
endfunction ()

#
# StroikaComponentFromConan (<directory> [DEPENDS <component>...] [TOOLS <component>...])
#
# The component in <directory>, from Conan's cache, copied into the configuration's Builds directory (StroikaDeploy.py) -
# built first, by its recipe here, and put into the cache (conanfile.py), when the configuration has no package of it there yet:
# on the components it DEPENDS on, with the TOOLS its build runs (each one Conan keeps). A target of its name, as
# StroikaThirdPartyComponent makes, for the components built after it; its steps run again only once what builds the component,
# or one it depends on, changes. They are in a script (conan.cmake, in the component's binary directory; ConanSteps.cmake),
# which logs them in the configuration's IntermediateFiles.
#
function (StroikaComponentFromConan directory)
    cmake_parse_arguments (PARSE_ARGV 1 arg "" "" "DEPENDS;TOOLS")
    StroikaConanPackage_ (this ${directory})
    StroikaRecipeFiles_ (recipe_ ${directory})
    set (binaryDir_ "${CMAKE_CURRENT_BINARY_DIR}/${directory}")
    set (dependsStamps_)
    foreach (component_ IN LISTS arg_DEPENDS)
        list (APPEND dependsStamps_ "${CMAKE_CURRENT_BINARY_DIR}/${component_}/conan-stamp")
    endforeach ()
    foreach (component_ IN LISTS arg_TOOLS)
        StroikaConanStepsOf_ (${component_})
    endforeach ()
    StroikaConanStepsOf_ (${directory} DEPENDS ${arg_DEPENDS} TOOLS ${arg_TOOLS})
    # its graph: itself, its tools, and the graph of each component it depends on (added before it) - each after those it is
    # built on
    set (graph_)
    foreach (component_ IN LISTS arg_DEPENDS)
        get_property (dependencyGraph_ GLOBAL PROPERTY STROIKA_CONAN_GRAPH_${component_})
        list (APPEND graph_ ${dependencyGraph_})
    endforeach ()
    list (APPEND graph_ ${arg_TOOLS} ${directory})
    list (REMOVE_DUPLICATES graph_)
    set_property (GLOBAL PROPERTY STROIKA_CONAN_GRAPH_${directory} ${graph_})
    set (packages_)
    set (options_)
    set (setPackages_)
    foreach (component_ IN LISTS graph_)
        StroikaConanPackage_ (package ${component_})
        list (APPEND packages_ ${package})
        get_property (componentOptions_ GLOBAL PROPERTY STROIKA_CONAN_OPTIONS_${component_})
        list (APPEND options_ ${componentOptions_})
        get_property (setPackage_ GLOBAL PROPERTY STROIKA_CONAN_SET_${component_})
        string (APPEND setPackages_ "${setPackage_}")
    endforeach ()
    list (APPEND options_ -pr:a "${STROIKA_CONAN_PROFILE}")
    set (configureArguments_ ${STROIKA_CONFIGURE_ARGUMENTS})
    # each argument a bracket argument in the script, so none needs quoting
    foreach (list_ IN ITEMS packages_ options_ configureArguments_)
        list (JOIN ${list_} "]==] [==[" ${list_})
    endforeach ()
    set (logDirectory_ "${configurationDir_}/ThirdPartyComponents/${directory}")
    # written only when changed (file (CONFIGURE)), so the script's time says when it last did
    file (CONFIGURE OUTPUT "${binaryDir_}/conan.cmake" @ONLY CONTENT "\
# ${this_PACKAGE}'s steps (ConanSteps.cmake says what they do): cmake -P, by ThirdPartyComponents/CMakeLists.txt's\n\
# StroikaComponentFromConan, which wrote it\n\
set (CONAN [==[${STROIKA_CONAN}]==])\n\
set (PACKAGE [==[${this}]==])\n\
set (GRAPH [==[${packages_}]==])\n\
${setPackages_}\
set (RECIPES_DIRECTORY [==[${CMAKE_CURRENT_SOURCE_DIR}]==])\n\
set (OPTIONS [==[${options_}]==])\n\
set (BUILDS_DIRECTORY [==[${STROIKA_BUILDS_DIR}]==])\n\
set (CONFIGURE_ARGUMENTS [==[${configureArguments_}]==])\n\
set (BUILD_TYPE [==[${STROIKA_BUILD_TYPE}]==])\n\
set (JOBS ${STROIKA_JOBS})\n\
set (JOB_SLOTS [==[${CMAKE_CURRENT_BINARY_DIR}/job-slots]==])\n\
set (CONAN_HOME [==[${STROIKA_CONAN_HOME}]==])\n\
set (CACHE_LOCK [==[${STROIKA_CONAN_LOCK}]==])\n\
set (LOG_DIRECTORY [==[${logDirectory_}]==])\n\
set (STAMP [==[${binaryDir_}/conan-stamp]==])\n\
include ([==[${CMAKE_CURRENT_SOURCE_DIR}/ConanSteps.cmake]==])\n\
")
    # the log as the COMMENT shows it: its path relative to the source root unless it is outside it
    file (RELATIVE_PATH logShown_ "${CMAKE_CURRENT_SOURCE_DIR}/.." "${logDirectory_}/BuildRecipeLog.txt")
    if (logShown_ MATCHES "^[.][.]")
        set (logShown_ "${logDirectory_}/BuildRecipeLog.txt")
    endif ()
    # $(MAKE), under CMake's Makefiles: make hands its job slots down only to a command that names it so (before make 4.4)
    set (make_)
    if (CMAKE_GENERATOR MATCHES "Makefiles")
        set (make_ "-DMAKE=$(MAKE)")
    endif ()
    # run again when one it depends on was: its package is then another. Not in the terminal (USES_TERMINAL), which would
    # run one at a time with everything else in it: its output is in a log, and the build shows where as it starts
    add_custom_command (OUTPUT "${binaryDir_}/conan-stamp"
        COMMAND "${CMAKE_COMMAND}" ${make_} -P "${binaryDir_}/conan.cmake"
        DEPENDS "${binaryDir_}/conan.cmake" ${recipe_} ${dependsStamps_} "${CMAKE_CURRENT_SOURCE_DIR}/ConanSteps.cmake"
                "${CMAKE_CURRENT_SOURCE_DIR}/StroikaRemoveOldVersions.py"
                "${CMAKE_TOOLCHAIN_FILE}" "${configurationDir_}/Stroika-Configuration.cmake"
        COMMENT "${this_PACKAGE} ${this_VERSION}: from Conan's cache, or built (log: ${logShown_})"
        VERBATIM
    )
    add_custom_target (${directory} ALL DEPENDS "${binaryDir_}/conan-stamp")
    if (arg_DEPENDS)
        add_dependencies (${directory} ${arg_DEPENDS})
    endif ()
endfunction ()

#
# StroikaComponent (<directory> <feature> [TOOL] [DEPENDS <directory>...] [TOOLS <directory>...])
#
# The component in <directory>, where the configuration uses it (configure's --<feature> use): from Conan's cache, if it is
# one Conan keeps (STROIKA_THIRD_PARTY_FROM_CONAN), else built here. What it DEPENDS on - as its recipe's own DEPENDS
# (StroikaThirdPartyComponent), the components its build finds installed - and the TOOLS its build runs are those the
# configuration uses; a TOOL - a program another's build runs, not built into Stroika - is built only as that one's tool, and
# not copied into the configuration's Builds directory.
#
function (StroikaComponent directory feature)
    cmake_parse_arguments (PARSE_ARGV 2 arg "TOOL" "" "DEPENDS;TOOLS")
    if (NOT STROIKA_FEATURE_${feature} STREQUAL "use")
        return ()
    endif ()
    if (NOT directory IN_LIST STROIKA_THIRD_PARTY_FROM_CONAN)
        add_subdirectory (${directory})
        return ()
    endif ()
    set_property (GLOBAL APPEND PROPERTY STROIKA_CONAN_COMPONENTS_ ${directory})
    if (arg_TOOL)
        return ()
    endif ()
    get_property (used_ GLOBAL PROPERTY STROIKA_CONAN_COMPONENTS_)
    set (depends_)
    foreach (component_ IN LISTS arg_DEPENDS)
        if (component_ IN_LIST used_)
            list (APPEND depends_ ${component_})
        endif ()
    endforeach ()
    set (tools_)
    foreach (component_ IN LISTS arg_TOOLS)
        if (component_ IN_LIST used_)
            list (APPEND tools_ ${component_})
        endif ()
    endforeach ()
    StroikaComponentFromConan (${directory} DEPENDS ${depends_} TOOLS ${tools_})
endfunction ()

# the components the configuration uses - each after those it depends on
StroikaComponent (zlib ZLib)
StroikaComponent (zstd zstd)
StroikaComponent (c-ares cares)
StroikaComponent (StrawberryPerl StrawberryPerl TOOL)
StroikaComponent (openssl OpenSSL DEPENDS zlib TOOLS StrawberryPerl)
# curl built on c-ares, as its resolver, where configured so (configure's --libcurl-resolver)
set (curlDepends_ openssl zlib zstd)
if (STROIKA_LIBCURL_RESOLVER STREQUAL "c-ares")
    list (APPEND curlDepends_ c-ares)
endif ()
StroikaComponent (curl LibCurl DEPENDS ${curlDepends_})
StroikaComponent (boost boost DEPENDS zlib zstd)
StroikaComponent (mongo-cxx-driver mongocxxdriver DEPENDS openssl zlib zstd)
StroikaComponent (libxml2 libxml2 DEPENDS zlib)
StroikaComponent (Xerces Xerces)
StroikaComponent (sqlite sqlite)
StroikaComponent (lzma LZMA)
StroikaComponent (fmtlib fmtlib)
StroikaComponent (HinnantDate HinnantDate)
StroikaComponent (GoogleTest GoogleTest)
StroikaComponent (WIX WIX)
