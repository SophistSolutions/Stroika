#
# boost: bootstrapped, then built and installed by its own b2, among its sources - with Visual Studio, in Visual
# Studio's environment
#
set (version_ 1_93_0)
string (REPLACE "_" "." versionWithDots_ "${version_}")

# The compiler and the configuration's flags, written into user-config.jam (no link flags: it defines none) - on UNIX
# with the platform's preprocessor definitions too, as every other C++ component and Stroika's own code get them: with
# assertions, -D_GLIBCXX_DEBUG, which changes the standard library's types. With Visual Studio, without -DUNICODE ...
if (STROIKA_BUILD_PLATFORM MATCHES "^VisualStudio")
    set (toolset_ msvc)
    set (cFlags_ "${STROIKA_PLATFORM_C_FLAGS}")
    set (cxxFlags_ "${STROIKA_PLATFORM_CXX_FLAGS}")
else ()
    if (CMAKE_HOST_APPLE)
        set (toolset_ clang-darwin)
    else ()
        set (toolset_ gcc)
    endif ()
    set (cFlags_ "${CMAKE_C_FLAGS}")
    set (cxxFlags_ "${CMAKE_CXX_FLAGS}")
endif ()
# And the debug information naming its sources where they will be once deployed - its headers as include/boost, where its
# install copies them, so not packaged again (PACKAGE_SOURCES, below). Its assembler sources (context's) too, but for MSVC's
# assembler, which takes no -pathmap. Each \ doubled: user-config.jam's strings take \ as an escape. Not each \ a /, though
# -pathmap matches either: MSVC 19.52 (not 19.44), with link-time code generation (-GL), then fails creating a precompiled
# header (-Yc) in a directory a -pathmap names - math's, in bin.v2 - opening it by the directory as the map spells it:
#   fatal error C1083: Cannot open compiler intermediate file: 'C:/.../bin.v2\libs\math\build\<hash>\pch.pch': No such file or directory
StroikaThirdPartyDebugPathFlags (debugPathFlags_ MAP src/boost include/boost)
list (JOIN debugPathFlags_ " " debugPathFlags_)
string (REPLACE "\\" "\\\\" debugPathFlags_ "${debugPathFlags_}")
string (APPEND cFlags_ " ${debugPathFlags_}")
string (APPEND cxxFlags_ " ${debugPathFlags_}")
set (asmFlags_)
if (NOT toolset_ STREQUAL "msvc")
    set (asmFlags_ "${debugPathFlags_}")
endif ()
# Its jobs, as this build is given them (STROIKA_THIRD_PARTY_JOBS: ConanSteps.cmake; else 8) - each compile taking one of make's
# job slots, where that is how it is given them
if (NOT STROIKA_THIRD_PARTY_JOBS)
    set (STROIKA_THIRD_PARTY_JOBS 8)
endif ()
set (compiler_ "\"${CMAKE_CXX_COMPILER}\"")
if (STROIKA_THIRD_PARTY_MAKE_JOB_SLOTS)
    set (compiler_ "bash \"${CMAKE_CURRENT_SOURCE_DIR}/WithMakeJobSlots.sh\" compile ${compiler_}")
endif ()
file (CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/user-config.jam" @ONLY
    CONTENT "using ${toolset_} : : ${compiler_} : <cflags>\"${cFlags_}\" <cxxflags>\"${cxxFlags_}\" <asmflags>\"${asmFlags_}\" <linkflags>\"\" ;\n")

# --hash: b2 names its build directories by a hash, not by their properties - else too long for Windows
set (b2Args_ toolset=${toolset_} link=static runtime-link=static threading=multi --layout=system
    --without-atomic --without-python --without-regex --without-wave)
if (NOT toolset_ STREQUAL "msvc")
    execute_process (COMMAND "${CMAKE_CXX_COMPILER}" -dumpversion OUTPUT_VARIABLE compilerVersion_ OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if (STROIKA_ARCH STREQUAL "armhf" AND NOT CMAKE_CXX_COMPILER MATCHES "clang" AND compilerVersion_ VERSION_LESS 12)
        list (APPEND b2Args_ --without-context context-impl=ucontext --without-cobalt --without-coroutine --without-fiber
            --without-graph_parallel --without-mpi)
    endif ()
    if (CMAKE_CXX_COMPILER MATCHES "clang" AND CMAKE_CXX_FLAGS MATCHES "-stdlib=libc\\+\\+")
        list (APPEND b2Args_ --without-cobalt)
    endif ()
endif ()
if (STROIKA_ASSERTIONS_ENABLED)
    list (APPEND b2Args_ variant=debug)
else ()
    list (APPEND b2Args_ variant=release)
endif ()
list (APPEND b2Args_ --hash -d2 -j${STROIKA_THIRD_PARTY_JOBS} "--prefix=${STROIKA_BUILDS_DIR}" "-sBOOST_BUILD_USER_CONFIG=${CMAKE_CURRENT_BINARY_DIR}/user-config.jam")

if (toolset_ STREQUAL "msvc")
    # Bootstrapped in tools/build, whose b2 also goes beside its sources - and, installed, in the configuration's Builds
    # directory. Then its build, for the configuration's architecture.
    if (STROIKA_ARCH STREQUAL "x86")
        list (APPEND b2Args_ address-model=32)
    else ()
        list (APPEND b2Args_ address-model=64)
    endif ()
    list (JOIN b2Args_ " " b2Args_)
    StroikaVisualStudioCommand (configure_ configure "cd tools\\build
call bootstrap.bat
if not exist ..\\..\\b2.exe copy src\\engine\\b2.exe ..\\..\\b2.exe
.\\b2 install --prefix=${STROIKA_BUILDS_DIR}")
    StroikaVisualStudioCommand (build_ build "if exist bin.v2 rmdir /s /q bin.v2\n.\\b2 ${b2Args_} install")
    set (pc_ boost-msvc.pc)
else ()
    set (configure_ ./bootstrap.sh "--prefix=${STROIKA_BUILDS_DIR}")
    set (build_ "${CMAKE_COMMAND}" -E rm -rf bin.v2 COMMAND ./b2 ${b2Args_} install)
    if (STROIKA_THIRD_PARTY_MAKE_JOB_SLOTS)
        # $(MAKE): make hands its job slots down only to a command that names it so (before make 4.4)
        list (INSERT build_ 6 "${CMAKE_COMMAND}" -E env "MAKE=$(MAKE)" bash "${CMAKE_CURRENT_SOURCE_DIR}/WithMakeJobSlots.sh" run)
    endif ()
    set (pc_ boost.pc)
endif ()
# Stroika's boost.pc, and BOOST_AUTO_LINK_SYSTEM in boost/config/user.hpp: it is built with --layout=system
set (afterInstall_ "${CMAKE_COMMAND}" "-DBUILDS_DIR=${STROIKA_BUILDS_DIR}" "-DPC=${CMAKE_CURRENT_SOURCE_DIR}/${pc_}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/AfterInstall.cmake")

StroikaThirdPartyComponent (boost
    ARCHIVE boost_${version_}.tar.gz
    URLS https://archives.boost.io/release/${versionWithDots_}/source/boost_${version_}.tar.gz
         https://sourceforge.net/projects/boost/files/boost/${versionWithDots_}/boost_${version_}.tar.gz/download
    BUILD_IN_SOURCE
    CONFIGURE_COMMAND ${configure_}
    BUILD_COMMAND ${build_}
    INSTALL_COMMAND ${afterInstall_}
    DEPENDS zlib zstd
    # its libraries' sources - not its headers, nor its tests, examples and documentation - and their build directories (small:
    # build files), which some name their sources through (libs/math/build/../src/tr1/acosh.cpp)
    PACKAGE_SOURCES "src/libs/*/src/*" "src/libs/*/build/*"
)
# Built again when its flags change - in user-config.jam, not its build's command line, which ExternalProject compares - and
# from the start (its build first removes b2's, bin.v2): b2 takes no object as out of date for flags changed there.
ExternalProject_Add_StepDependencies (boost build "${CMAKE_CURRENT_BINARY_DIR}/user-config.jam")
