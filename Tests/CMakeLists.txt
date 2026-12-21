#
# Stroika's regression tests: Tests/NN, each its Test.cpp built as TestNN, linked with the Frameworks library (and
# googletest's main) - part of Stroika's build (the top CMakeLists.txt; make's target tests), or a project by itself,
# built on Stroika's package as a program using Stroika is, once the configuration's libraries are built:
#     cmake -S Tests -B <build directory> -DCMAKE_TOOLCHAIN_FILE=<build root>/<configuration>/Toolchain.cmake
#           -DCMAKE_PREFIX_PATH=<the configuration's Builds directory>
# ctest runs each through Tests/Scripts/RunTest, as make run-tests does (given --gtest_brief too) - so RunTest's REMOTE=,
# VALGRIND= and so on work the same way:
#     ctest --test-dir <build directory> -j8 --output-on-failure
# (with a Visual Studio generator, -C and the configuration's build type too: -C Debug, or -C Release).
#
if (CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    cmake_minimum_required (VERSION 3.22)
    project (StroikaTests LANGUAGES C CXX)
    find_package (Stroika REQUIRED)
endif ()
if (NOT STROIKA_FEATURE_GoogleTest STREQUAL "no")
    find_package (GTest CONFIG REQUIRED) # googletest's main, for each test
endif ()

# with a Visual Studio generator, a project's files compiled at once (Library/CMakeLists.txt says why)
if (CMAKE_GENERATOR MATCHES "^Visual Studio")
    set (CMAKE_VS_GLOBALS "UseMultiToolTask=true" "EnforceProcessCountAcrossBuilds=true")
endif ()

enable_testing ()

# each test where make puts it, Tests/ in the configuration's Builds directory - a generator expression, though empty,
# keeps a Visual Studio generator from adding a directory for the build type
set (CMAKE_RUNTIME_OUTPUT_DIRECTORY "${STROIKA_BUILDS_DIR}Tests$<0:>")

# RunTest's environment, as make run-tests gives it: the configuration's command prefix, where Stroika's sources are, and
# where a PerformanceDump.txt that a test writes goes (the configuration's Builds directory)
cmake_path (GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH sourceRoot_)
set (environment_ "RunPrefix=${STROIKA_RUN_PREFIX}" "StroikaSourceRoot=${sourceRoot_}/" "StroikaPlatformTargetBuildDir=${STROIKA_BUILDS_DIR}")
if (CMAKE_CROSSCOMPILING)
    # built for another system: each test runs on REMOTE=, or is skipped (RunTest)
    list (APPEND environment_ "CrossCompiling=true")
endif ()
if (WIN32)
    # and the tools RunTest uses (sed, tr ...), beside its bash: on PATH in an MSYS2 or Cygwin shell, not in PowerShell's
    cmake_path (GET STROIKA_BASH PARENT_PATH bashDirectory_)
endif ()

file (GLOB tests_ RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/[0-9][0-9]")
foreach (n_ IN LISTS tests_)
    add_executable (Test${n_} ${n_}/Test.cpp)
    target_link_libraries (Test${n_} PRIVATE Stroika::Frameworks)
    if (NOT STROIKA_FEATURE_GoogleTest STREQUAL "no")
        target_link_libraries (Test${n_} PRIVATE GTest::gtest_main)
    endif ()
    # __FILE__ - what googletest prints for a failure or a skip - relative to the source root (Tests/50/Test.cpp:860), as the
    # regression runs' logs keep every path: short, and the same wherever the tree is. Only the macro: the debug information keeps
    # its absolute paths, which a debugger finds the sources by. g++ (11 and up) and clang (15 and up) take the option; MSVC has
    # no documented equivalent (as of 19.51), and its regression runs' trees are at short paths already.
    target_compile_options (Test${n_} PRIVATE "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fmacro-prefix-map=${sourceRoot_}/=>")
    StroikaCopyFilesToExeDir (Test${n_})
    add_test (NAME Test${n_} COMMAND "${STROIKA_BASH}" "${CMAKE_CURRENT_SOURCE_DIR}/Scripts/RunTest" ${n_} $<TARGET_FILE:Test${n_}> --gtest_brief)
    # and one at a time, even under ctest -j, as make run-tests runs them: run together, some upset each other
    set_tests_properties (Test${n_} PROPERTIES ENVIRONMENT "${environment_}" RUN_SERIAL ON SKIP_RETURN_CODE 77)
    if (WIN32)
        set_tests_properties (Test${n_} PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${bashDirectory_}")
    endif ()
    # and the test's own CMakeLists.txt, where it has one (the XML test's embeds its test files)
    if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${n_}/CMakeLists.txt")
        add_subdirectory (${n_})
    endif ()
endforeach ()

# make's target tests: all of them
list (TRANSFORM tests_ PREPEND Test OUTPUT_VARIABLE testTargets_)
add_custom_target (tests)
add_dependencies (tests ${testTargets_})
