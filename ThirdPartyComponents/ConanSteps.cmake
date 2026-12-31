#
# One third-party component's Conan steps: cmake -P <its conan.cmake> (ThirdPartyComponents/CMakeLists.txt's
# StroikaComponentFromConan writes it), which sets what is below, then includes this. The component from Conan's cache,
# copied into the configuration's Builds directory (StroikaDeploy.py) - built there first, by its recipe, when the
# configuration has no package of it yet.
#
# Each Conan command is a Python program to start, and nothing else uses the cache meanwhile (LOCK), so this runs as few as it
# can: one (conan install) where the cache has the recipes and the packages already.
#
# Its output goes to a log in the configuration's IntermediateFiles, ThirdPartyComponents/<component>/: BuildRecipeLog.txt
# where Conan builds a package (this one, or a tool it builds with), else FetchLog.txt. Each is written afresh, its first
# line saying when; the other is left as it was, so a build's log outlives the fetches after it (make clean removes them).
# The build shows where the log is as the step starts (its COMMENT) and one line as it ends - with Conan's warnings, and on
# a failure the end of the log.
#
#   CONAN               conan
#   PACKAGE             the package, as a reference (stroika-zlib/1.3.2)
#   RECIPES             the recipes it needs, as references: its own, its tools', and those of the components it is built on
#   FILES_<reference>   the files of each of those recipes
#   RECIPES_DIRECTORY   ThirdPartyComponents, where the recipes are
#   ARGUMENTS           conan install's arguments: the package, the configuration, and copying it into the Builds directory
#   LOCK                the lock taken first, in Conan's home: Conan's cache is not safe for two Conan commands at once
#   CONAN_HOME          Conan's home, where its cache is - and records of the recipes exported to it (stroika-recipes/, below)
#   LOG_DIRECTORY       where its logs go
#   STAMP               touched when done
#

# MAKEFLAGS unset: Conan does not pass on make's job slots, so the component's own build takes CMAKE_BUILD_PARALLEL_LEVEL's
# jobs. Conan's output, to a log: without color, and unbuffered (Conan is a Python program), so the log grows as it runs.
unset (ENV{MAKEFLAGS})
unset (ENV{MFLAGS})
set (ENV{NO_COLOR} 1)
set (ENV{PYTHONUNBUFFERED} 1)
# The home this build was configured with, whatever CONAN_HOME says now: the lock and the records are for the cache in it
set (ENV{CONAN_HOME} "${CONAN_HOME}")

get_filename_component (scriptDirectory_ "${CMAKE_SCRIPT_MODE_FILE}" DIRECTORY)
set (lockfile_ "${scriptDirectory_}/conan.lock")

# Run again (below), as the log's writer: its first lines (STROIKA_CONAN_LOG_START_), then conan install. All that is for the
# log goes to the standard error, as Conan writes what it says, and a build's output, there; its standard output is just the
# graph it installed, as JSON.
if (DEFINED STROIKA_CONAN_LOG_START_)
    file (READ "${STROIKA_CONAN_LOG_START_}" logStart_)
    message (NOTICE "${logStart_}")
    execute_process (COMMAND "${CONAN}" install ${ARGUMENTS} --lockfile "${lockfile_}" --format json COMMAND_ERROR_IS_FATAL ANY)
    return ()
endif ()

#
# StroikaRecipeDigest_ (<variable> <reference>)
#
# A digest of the recipe: its name, its version and its files.
#
function (StroikaRecipeDigest_ variable reference)
    set (text_ "${reference}\n")
    foreach (file_ IN LISTS FILES_${reference})
        file (RELATIVE_PATH name_ "${RECIPES_DIRECTORY}" "${file_}")
        file (SHA256 "${file_}" digest_)
        string (APPEND text_ "${name_} ${digest_}\n")
    endforeach ()
    string (SHA256 digest_ "${text_}")
    set (${variable} ${digest_} PARENT_SCOPE)
endfunction ()

string (TIMESTAMP start_ "%s")
file (LOCK "${LOCK}" GUARD PROCESS TIMEOUT 0 RESULT_VARIABLE locked_)
if (NOT locked_ EQUAL 0)
    message (STATUS "${PACKAGE}: waiting for another build's Conan steps (${LOCK})")
    file (LOCK "${LOCK}" GUARD PROCESS)
endif ()

# The recipes, each exported to Conan's cache, and a lockfile naming the revision of each, for conan install to use. A revision
# is of the recipe's files, so the cache may hold several of one version: those of other trees sharing it. Without a lockfile
# Conan takes the one exported last, whichever tree's that is.
#
# A recipe already exported is not exported again. A record in Conan's home, named for a digest of the recipe, says which
# folder of the cache it was exported to, and its revision. The record counts only while that folder exists: conan remove
# deletes it, with the recipe. None is written if the files changed during the export, as the revision may then be of either.
set (exported_)
set (revisions_)
set (records_)
foreach (reference_ IN LISTS RECIPES)
    StroikaRecipeDigest_ (digest_ ${reference_})
    set (record_ "${CONAN_HOME}/stroika-recipes/${digest_}.txt")
    set (revision_)
    if (EXISTS "${record_}")
        file (STRINGS "${record_}" recorded_)
        list (POP_FRONT recorded_ folder_ revision_)
        if (NOT EXISTS "${folder_}")
            set (revision_)
        endif ()
    endif ()
    if (NOT revision_)
        string (REPLACE "/" ";" nameAndVersion_ "${reference_}")
        list (GET nameAndVersion_ 0 name_)
        list (GET nameAndVersion_ 1 version_)
        execute_process (COMMAND "${CONAN}" export "${RECIPES_DIRECTORY}" --name ${name_} --version ${version_} --format json
            OUTPUT_VARIABLE json_ ERROR_VARIABLE output_ RESULT_VARIABLE result_)
        if (NOT result_ EQUAL 0)
            message (NOTICE "${output_}")
            message (FATAL_ERROR "${PACKAGE}: conan export ${reference_} failed")
        endif ()
        string (APPEND exported_ "${output_}")
        string (JSON revision_ GET "${json_}" reference)
        execute_process (COMMAND "${CONAN}" cache path "${revision_}"
            OUTPUT_VARIABLE folder_ OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        file (TO_CMAKE_PATH "${folder_}" folder_)
        StroikaRecipeDigest_ (digestAfter_ ${reference_})
        if (digestAfter_ STREQUAL digest_)
            file (WRITE "${record_}" "${folder_}\n${revision_}\n")
        endif ()
    endif ()
    list (APPEND revisions_ "${revision_}")
    list (APPEND records_ "${record_}")
endforeach ()
# Conan looks up a tool among the build_requires, and a component among the requires: each is in both
list (JOIN revisions_ "\", \"" revisions_)
file (WRITE "${lockfile_}" "{\"version\": \"0.5\", \"requires\": [\"${revisions_}\"], \"build_requires\": [\"${revisions_}\"]}\n")

# Conan says whether it built anything only once done, so the log is written as a build's, BuildRecipeLog.txt - where the
# COMMENT says it is - with the last build's set aside, to be put back (below) if this turns out to build nothing. If one is
# set aside already, by a run that failed or was stopped, that is the last build's.
set (log_ "${LOG_DIRECTORY}/BuildRecipeLog.txt")
set (lastBuildLog_ "${LOG_DIRECTORY}/BuildRecipeLog-last.txt")
if (EXISTS "${log_}" AND NOT EXISTS "${lastBuildLog_}")
    file (RENAME "${log_}" "${lastBuildLog_}")
endif ()
file (MAKE_DIRECTORY "${LOG_DIRECTORY}")
string (TIMESTAMP now_ "%Y-%m-%d %H:%M:%S")
set (logStart_ "${scriptDirectory_}/conan-log-start.txt")
file (WRITE "${logStart_}" "${PACKAGE}: Conan's steps, ${now_}\n\n${exported_}")
execute_process (COMMAND "${CMAKE_COMMAND}" "-DSTROIKA_CONAN_LOG_START_=${logStart_}" -P "${CMAKE_SCRIPT_MODE_FILE}"
    OUTPUT_VARIABLE graph_ ERROR_FILE "${log_}" RESULT_VARIABLE result_)
file (REMOVE "${logStart_}")
if (NOT result_ EQUAL 0)
    # In case it failed for want of a recipe (its folder is there, but Conan's database does not have it, e.g. deleted), the
    # next run exports them again
    file (REMOVE ${records_})
    file (READ "${log_}" end_)
    string (LENGTH "${end_}" length_)
    if (length_ GREATER 6000)
        math (EXPR from_ "${length_} - 6000")
        string (SUBSTRING "${end_}" ${from_} -1 end_)
        string (FIND "${end_}" "\n" from_)
        math (EXPR from_ "${from_} + 1")
        string (SUBSTRING "${end_}" ${from_} -1 end_)
    endif ()
    # as it is - a FATAL_ERROR's text is wrapped and indented - and then the error, naming the log
    message (NOTICE "${PACKAGE}: the end of its log:\n${end_}")
    message (FATAL_ERROR "${PACKAGE}: Conan's steps failed - its log: ${log_}")
endif ()

if (graph_ MATCHES "\"binary\": *\"Build\"")
    set (built_ ON)
    file (REMOVE "${lastBuildLog_}")
else ()
    set (built_ OFF)
    file (RENAME "${log_}" "${LOG_DIRECTORY}/FetchLog.txt")
    set (log_ "${LOG_DIRECTORY}/FetchLog.txt")
    if (EXISTS "${lastBuildLog_}")
        file (RENAME "${lastBuildLog_}" "${LOG_DIRECTORY}/BuildRecipeLog.txt")
    endif ()
endif ()

# Conan's warnings - StroikaDeploy.py's among them - on the console too: WARN: after the scope, if any (a package's)
file (STRINGS "${log_}" warnings_ REGEX "^([^ ]+: )?WARN: ")
foreach (warning_ IN LISTS warnings_)
    message (NOTICE "${warning_}")
endforeach ()

# Conan's cache keeps the components' packages, not their builds (as make clean removes a component's own): their build
# folders, many GB for boost, removed once packaged - each package's b, beside its p, in a folder Conan names for the first
# five letters of its name. By CMake, not conan cache clean, whose python cannot remove a path longer than Windows' MAX_PATH
# (boost's documentation's, as of 1.92.0).
file (GLOB buildFolders_ LIST_DIRECTORIES true "${CONAN_HOME}/p/b/stroi*/b")
# none when nothing was built: file (REMOVE_RECURSE) with no paths is an error in CMake 3.28.3 (not 3.31.6)
if (buildFolders_)
    file (REMOVE_RECURSE ${buildFolders_})
endif ()
file (TOUCH "${STAMP}")

string (TIMESTAMP end_ "%s")
math (EXPR seconds_ "${end_} - ${start_}")
math (EXPR minutes_ "${seconds_} / 60")
math (EXPR seconds_ "${seconds_} % 60")
# the log as shown: its path relative to the source root - short, as the build's other output - unless it is outside it
cmake_path (GET RECIPES_DIRECTORY PARENT_PATH sourceRoot_)
file (RELATIVE_PATH logShown_ "${sourceRoot_}" "${log_}")
if (logShown_ MATCHES "^[.][.]")
    set (logShown_ "${log_}")
endif ()
if (built_)
    message (STATUS "${PACKAGE}: built, ${minutes_}m${seconds_}s - ${logShown_}")
else ()
    message (STATUS "${PACKAGE}: from Conan's cache - ${logShown_}")
endif ()
