#
# One third-party component's steps: cmake -P <its conan.cmake> (ThirdPartyComponents/CMakeLists.txt's
# StroikaComponentFromConan writes it), which sets what is below, then includes this. The component from Conan's cache,
# copied into the configuration's Builds directory (StroikaDeploy.py) - built first, by its recipe, and put into the cache,
# when the configuration has no package of it there yet.
#
# Conan's cache is not safe for two Conan commands at once, so each is run holding a lock (CACHE_LOCK) - only while it runs.
# Conan does not build the component: this does, without that lock, in a folder of its own in Conan's home, then gives Conan
# what it built (conan export-pkg). So components are built side by side: one configuration's, as far as they do not depend
# on each other, and those of all the build trees that share the cache.
#
# Each package has a lock too, held from before this looks for the package until the cache has it: of two builds that need
# the same one, one builds it, and the other waits, then finds it in the cache. No two builds can each wait for the other, as
# every one takes its locks in the same order: a package's, then those of the packages it is built on, then the cache's.
# The system frees a lock when its process ends, however it ends.
#
# Each Conan command is a Python program to start, so this runs as few as it can: one (conan install) where the cache has the
# recipes and the packages already.
#
# The output goes to a log in the configuration's IntermediateFiles, ThirdPartyComponents/<component>/: BuildRecipeLog.txt,
# as it comes, where this builds a package (the component's, or that of a tool it builds with), and FetchLog.txt for taking
# the package from the cache. Each is written afresh, its first line saying when; so a build's log outlives the fetches after
# it (make clean removes them). The console gets one line as the step ends, with Conan's warnings - and on a failure the end
# of the log.
#
#   CONAN                       conan
#   PACKAGE                     the package, as a reference (stroika-zlib/1.3.2)
#   GRAPH                       the packages it needs, as references, each after those it is built on: the last is PACKAGE
#     DIRECTORY_<reference>     each one's directory in ThirdPartyComponents
#     FILES_<reference>         the files of its recipe
#     CONFIGURATION_<reference> what identifies the configuration it is kept for (conanfile.py's option "configuration")
#     DEPENDS_<reference>       the packages it is built on, and
#     TOOLS_<reference>         those of the tools its build runs
#     LARGE_<reference>         whether it is one of those that take longest to build
#   RECIPES_DIRECTORY           ThirdPartyComponents, where the recipes are
#   OPTIONS                     Conan's arguments for which packages those are: each one's options, and a profile
#   BUILDS_DIRECTORY            the configuration's Builds directory
#   CONFIGURE_ARGUMENTS         cmake's arguments for a component's own build: its generator, the toolchain file, the archives
#   BUILD_TYPE                  the build type, with a multi-configuration generator (Visual Studio's)
#   JOBS                        how many jobs the whole build may run at once, where CMAKE_BUILD_PARALLEL_LEVEL does not say
#   JOB_SLOTS                   the directory of the build's job slots (StroikaTakeJobSlots_)
#   CONAN_HOME                  Conan's home, where its cache is. Beside it there, this keeps CACHE_LOCK, a record of each
#                               recipe exported to the cache (stroika-recipes/), and the packages' locks and builds
#                               (stroika-build/)
#   CACHE_LOCK                  the lock on Conan's cache
#   LOG_DIRECTORY               where its logs go
#   STAMP                       touched when done
#
cmake_minimum_required (VERSION 3.22)

# Conan's output, to a log: without color, and unbuffered (Conan is a Python program), so the log grows as it runs
set (ENV{NO_COLOR} 1)
set (ENV{PYTHONUNBUFFERED} 1)
# The home this build was configured with, whatever CONAN_HOME says now: the locks and the records are for the cache in it
set (ENV{CONAN_HOME} "${CONAN_HOME}")

get_filename_component (scriptDirectory_ "${CMAKE_SCRIPT_MODE_FILE}" DIRECTORY)
set (lockfile_ "${scriptDirectory_}/conan.lock")
set (buildsFolder_ "${CONAN_HOME}/stroika-build")
if ("$ENV{CMAKE_BUILD_PARALLEL_LEVEL}" GREATER 0)
    set (JOBS $ENV{CMAKE_BUILD_PARALLEL_LEVEL})
endif ()

#
# StroikaLock_ (<file> <holder>)
#
# Takes the lock <file>. If another process has it, says it is waiting for <holder>, and waits - with no TIMEOUT, with which
# CMake looks only once a second whether the lock is free, and so takes it up to a second late.
#
function (StroikaLock_ file holder)
    file (LOCK "${file}" GUARD PROCESS TIMEOUT 0 RESULT_VARIABLE result_)
    if (NOT result_ EQUAL 0)
        message (STATUS "${PACKAGE}: waiting for ${holder} (${file})")
        file (LOCK "${file}" GUARD PROCESS)
    endif ()
endfunction ()

function (StroikaLockCache_)
    StroikaLock_ ("${CACHE_LOCK}" "another component's Conan command")
endfunction ()

function (StroikaUnlockCache_)
    file (LOCK "${CACHE_LOCK}" RELEASE)
endfunction ()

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

#
# StroikaPackageLock_ (<variable> <reference>)
#
# The file that is the lock of <reference>'s package, one for each recipe and configuration. It is never removed: a build
# waiting for the lock would have the removed file's, and the next build that of a new one.
#
function (StroikaPackageLock_ variable reference)
    StroikaRecipeDigest_ (digest_ ${reference})
    string (SHA256 digest_ "${digest_} ${CONFIGURATION_${reference}}")
    string (SUBSTRING "${digest_}" 0 16 digest_)
    string (REGEX REPLACE "/.*" "" name_ "${reference}")
    set (${variable} "${buildsFolder_}/${name_}-${digest_}.lock" PARENT_SCOPE)
endfunction ()

#
# StroikaExportRecipes_ (<variable>)
#
# The recipes, each exported to Conan's cache, and a lockfile naming the revision of each, for Conan's commands to use. A
# revision is of the recipe's files, so the cache may hold several of one version: those of other trees sharing it. Without a
# lockfile Conan takes the one exported last, whichever tree's that is. <variable> is what Conan said.
#
# A recipe already exported is not exported again. A record in Conan's home, named for a digest of the recipe, says which
# folder of the cache it was exported to, and its revision. The record counts only while that folder exists: conan remove
# deletes it, with the recipe. None is written if the files changed during the export, as the revision may then be of either.
#
function (StroikaExportRecipes_ variable)
    set (exported_)
    set (revisions_)
    foreach (reference_ IN LISTS GRAPH)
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
    endforeach ()
    # Conan looks up a tool among the build_requires, and a component among the requires: each is in both
    list (JOIN revisions_ "\", \"" revisions_)
    file (WRITE "${lockfile_}" "{\"version\": \"0.5\", \"requires\": [\"${revisions_}\"], \"build_requires\": [\"${revisions_}\"]}\n")
    set (${variable} "${exported_}" PARENT_SCOPE)
endfunction ()

#
# StroikaMissingPackages_ (<variable>)
#
# Which packages PACKAGE needs built, as the cache does not have them - itself, those it is built on, the tools of each - in
# GRAPH's order: none, if Conan cannot say. The caller has the cache's lock.
#
function (StroikaMissingPackages_ variable)
    set (missing_)
    execute_process (COMMAND "${CONAN}" graph info --requires ${PACKAGE} --build missing ${OPTIONS} --lockfile "${lockfile_}" --no-remote --format json
        OUTPUT_VARIABLE json_ ERROR_VARIABLE output_ RESULT_VARIABLE result_)
    if (result_ EQUAL 0)
        string (JSON nodes_ GET "${json_}" graph nodes)
        string (JSON n_ LENGTH "${nodes_}")
        math (EXPR last_ "${n_} - 1")
        foreach (i_ RANGE ${last_})
            string (JSON id_ MEMBER "${nodes_}" ${i_})
            string (JSON reference_ GET "${nodes_}" ${id_} ref)
            string (JSON binary_ GET "${nodes_}" ${id_} binary)
            if (binary_ STREQUAL "Build")
                string (REGEX REPLACE "#.*" "" reference_ "${reference_}")
                list (APPEND missing_ ${reference_})
            endif ()
        endforeach ()
    endif ()
    set (inOrder_)
    foreach (reference_ IN LISTS GRAPH)
        if (reference_ IN_LIST missing_)
            list (APPEND inOrder_ ${reference_})
        endif ()
    endforeach ()
    set (${variable} "${inOrder_}" PARENT_SCOPE)
endfunction ()

#
# StroikaRemoveOldBuilds_ (<lock>)
#
# Removes what builds that failed, or were killed, left in Conan's home: the build folders (StroikaBuildPackage_) of the
# packages nothing builds now, as their locks are free - or <lock>, which this build has - and the packages Conan was still
# copying into its cache, which it marks .dirty, and does not count as its own. The caller has the cache's lock, so that no
# build is just making its folder, nor Conan a package.
#
function (StroikaRemoveOldBuilds_ lock)
    file (GLOB folders_ LIST_DIRECTORIES true "${buildsFolder_}/*")
    foreach (folder_ IN LISTS folders_)
        if (NOT IS_DIRECTORY "${folder_}")
            continue ()
        endif ()
        set (locked_ 0) # a folder that names no lock was being removed
        set (itsLock_)
        if (EXISTS "${folder_}/lock.txt")
            file (READ "${folder_}/lock.txt" itsLock_)
            if (NOT itsLock_ STREQUAL lock)
                file (LOCK "${itsLock_}" GUARD PROCESS TIMEOUT 0 RESULT_VARIABLE locked_)
            endif ()
        endif ()
        if (locked_ EQUAL 0)
            file (REMOVE_RECURSE "${folder_}")
            if (itsLock_ AND NOT itsLock_ STREQUAL lock)
                file (LOCK "${itsLock_}" RELEASE)
            endif ()
        endif ()
    endforeach ()
    file (GLOB dirty_ "${CONAN_HOME}/p/b/stroi*/*.dirty")
    foreach (mark_ IN LISTS dirty_)
        get_filename_component (folder_ "${mark_}" DIRECTORY)
        file (REMOVE_RECURSE "${folder_}")
    endforeach ()
endfunction ()

#
# StroikaTakeJobSlots_ (<variable> <reference>)
#
# The job slots <reference>'s build has: one for each job it may run at once. There are as many as jobs the whole build was
# given (JOBS), each a lock file in JOB_SLOTS, so that all the components building at once run no more than those. <variable> is
# the slots' lock files, for the caller to release.
#
# A component's jobs cannot be changed once its build runs. So a LARGE one, whose build is most of the work, waits until two
# thirds of the slots are free, and takes all that are: given fewer, it would run on with those few while the rest, their
# builds done, went unused. Any other component has one: its build is short, or mostly configuring, which is one job.
#
function (StroikaTakeJobSlots_ variable reference)
    set (needed_ 1)
    set (most_ 1)
    if (LARGE_${reference})
        math (EXPR needed_ "(2 * ${JOBS} + 2) / 3")
        set (most_ ${JOBS})
    endif ()
    while (TRUE)
        # One build at a time looks for free slots and takes them: so those found free still are when it locks them, and a build
        # that waits holds none - else two could each have some of the slots, and wait for the other's. FreeJobSlots.cmake says
        # why another process looks.
        file (LOCK "${JOB_SLOTS}/taking.lock" GUARD PROCESS)
        execute_process (COMMAND "${CMAKE_COMMAND}" "-DJOB_SLOTS=${JOB_SLOTS}" -DJOBS=${JOBS} -P "${RECIPES_DIRECTORY}/FreeJobSlots.cmake"
            OUTPUT_VARIABLE free_ OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        string (REGEX REPLACE "^-- *" "" free_ "${free_}")
        list (LENGTH free_ n_)
        set (taken_)
        if (NOT n_ LESS needed_)
            list (SUBLIST free_ 0 ${most_} taken_) # all of them, if they are fewer
            list (TRANSFORM taken_ PREPEND "${JOB_SLOTS}/")
            list (TRANSFORM taken_ APPEND ".lock")
            foreach (slot_ IN LISTS taken_)
                file (LOCK "${slot_}" GUARD PROCESS)
            endforeach ()
        endif ()
        file (LOCK "${JOB_SLOTS}/taking.lock" RELEASE)
        if (taken_)
            set (${variable} "${taken_}" PARENT_SCOPE)
            return ()
        endif ()
        execute_process (COMMAND "${CMAKE_COMMAND}" -E sleep 1)
    endwhile ()
endfunction ()

#
# StroikaBuildPackage_ (<reference> <lock>)
#
# Builds <reference>'s package, which the cache lacks, and puts it there. The caller has <lock>, the package's.
#
# It is built in a folder of its own, in Conan's home: a path no longer than those Conan's own builds have, as some
# components' come near Windows' MAX_PATH, and a build tree's may be long. In it:
#     lock.txt   names the package's lock, which says whether it is still being built (StroikaRemoveOldBuilds_)
#     recipe/    a copy of the recipe's files, which it is built by - and Conan is given, so that the package is kept as that
#                recipe's, though the files are edited meanwhile
#     install/   where the component is installed: holding first the packages it is built on, and the tools its build runs
#     build/     the build
# It is removed once the package is in the cache; that of a build that fails is left to look at, until the next build.
#
function (StroikaBuildPackage_ reference lock)
    string (REPLACE "/" ";" nameAndVersion_ "${reference}")
    list (GET nameAndVersion_ 0 name_)
    list (GET nameAndVersion_ 1 version_)
    set (directory_ "${DIRECTORY_${reference}}")

    StroikaLockCache_ ()
    StroikaRemoveOldBuilds_ ("${lock}")
    string (RANDOM LENGTH 8 ALPHABET 0123456789abcdef folder_)
    set (folder_ "${buildsFolder_}/${folder_}")
    file (WRITE "${folder_}/lock.txt" "${lock}")
    message (STATUS "${reference}: building in ${folder_}")
    set (requires_)
    foreach (required_ IN LISTS DEPENDS_${reference})
        list (APPEND requires_ --requires ${required_})
    endforeach ()
    foreach (required_ IN LISTS TOOLS_${reference})
        list (APPEND requires_ --tool-requires ${required_})
    endforeach ()
    if (requires_)
        set (ENV{STROIKA_STAGED_FILE} "${folder_}/stroika-staged.json")
        execute_process (COMMAND "${CONAN}" install ${requires_} ${OPTIONS} --lockfile "${lockfile_}"
            --deployer "${RECIPES_DIRECTORY}/StroikaDeploy.py" --deployer-folder "${folder_}/install" --output-folder "${folder_}/conan"
            COMMAND_ERROR_IS_FATAL ANY)
        unset (ENV{STROIKA_STAGED_FILE})
    endif ()
    StroikaUnlockCache_ ()

    foreach (file_ IN LISTS FILES_${reference})
        file (RELATIVE_PATH relative_ "${RECIPES_DIRECTORY}" "${file_}")
        get_filename_component (to_ "${folder_}/recipe/${relative_}" DIRECTORY)
        file (COPY "${file_}" DESTINATION "${to_}")
    endforeach ()
    # a project of just this component, as ThirdPartyComponents/CMakeLists.txt adds each
    file (WRITE "${folder_}/recipe/CMakeLists.txt" "\
cmake_minimum_required (VERSION 3.22)
project (${name_} LANGUAGES NONE)
include (\"\${CMAKE_CURRENT_SOURCE_DIR}/StroikaThirdPartyComponent.cmake\")
add_subdirectory (${directory_})
")
    # Its jobs. On Linux, under CMake's Makefiles: those of make's job slots that are free, which every component's build takes
    # them from. make hands them down in MAKEFLAGS - of which just that is passed on, not make's other options, nor variables,
    # which are for Stroika's makefiles. Elsewhere, StroikaTakeJobSlots_'s: Ninja and Visual Studio's msbuild hand down none,
    # macOS's make (3.81) as open files, which cmake's execute_process closes there, and b2, nmake take none on Windows.
    set (slots_)
    if (MAKE AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND "$ENV{MAKEFLAGS}" MATCHES "-j([0-9]+).* (--jobserver-auth=[^ ]+)")
        set (ENV{MAKEFLAGS} "-j${CMAKE_MATCH_1} ${CMAKE_MATCH_2}")
        unset (ENV{CMAKE_BUILD_PARALLEL_LEVEL})
        set (jobs_ -DSTROIKA_THIRD_PARTY_JOBS=${CMAKE_MATCH_1} -DSTROIKA_THIRD_PARTY_MAKE_JOB_SLOTS=ON)
    else ()
        StroikaTakeJobSlots_ (slots_ ${reference})
        list (LENGTH slots_ n_)
        unset (ENV{MAKEFLAGS})
        set (ENV{CMAKE_BUILD_PARALLEL_LEVEL} ${n_})
        set (jobs_ -DSTROIKA_THIRD_PARTY_JOBS=${n_})
    endif ()
    unset (ENV{MFLAGS})

    # The stand-in for the Builds directory in the component's debug information (StroikaDeploy.py)
    file (STRINGS "${folder_}/recipe/StroikaDeploy.py" placeholder_ REGEX "^DEPLOY_DIR_PLACEHOLDER = ")
    string (REGEX REPLACE "^[^\"]*\"([^\"]*)\".*" "\\1" placeholder_ "${placeholder_}")
    # --no-warn-unused-cli: every component is given these, and not every one uses them all (StrawberryPerl and WIX map no
    # paths; MSVC's builds take no placeholder - StroikaThirdPartyComponent.cmake)
    execute_process (COMMAND "${CMAKE_COMMAND}" ${CONFIGURE_ARGUMENTS} -S "${folder_}/recipe" -B "${folder_}/build" --no-warn-unused-cli
            "-DSTROIKA_THIRD_PARTY_PREFIX=${folder_}/install/" "-DSTROIKA_THIRD_PARTY_DEPLOY_PLACEHOLDER=${placeholder_}" ${jobs_}
        COMMAND_ERROR_IS_FATAL ANY)
    set (buildType_)
    if (BUILD_TYPE)
        set (buildType_ --config ${BUILD_TYPE})
    endif ()
    execute_process (COMMAND "${CMAKE_COMMAND}" --build "${folder_}/build" ${buildType_} COMMAND_ERROR_IS_FATAL ANY)
    foreach (slot_ IN LISTS slots_)
        file (LOCK "${slot_}" RELEASE)
    endforeach ()

    StroikaLockCache_ ()
    execute_process (COMMAND "${CONAN}" export-pkg "${folder_}/recipe/conanfile.py" --name ${name_} --version ${version_} ${OPTIONS}
            --lockfile "${lockfile_}" --output-folder "${folder_}" --test-folder=
        COMMAND_ERROR_IS_FATAL ANY)
    StroikaUnlockCache_ ()
    file (REMOVE_RECURSE "${folder_}")
endfunction ()

# Run again (below), as the build log's writer: STROIKA_BUILD_ is the packages to build, in GRAPH's order. PACKAGE is the last of
# them, unless the cache has it: its lock, STROIKA_LOCK_, is held by the run that runs this. Any others are packages it needs: a
# tool, which has no step of its own, or a component removed from the cache since its step.
if (DEFINED STROIKA_BUILD_)
    string (TIMESTAMP now_ "%Y-%m-%d %H:%M:%S")
    message (STATUS "${PACKAGE}: its build, ${now_}\n")
    foreach (reference_ IN LISTS STROIKA_BUILD_)
        if (reference_ STREQUAL PACKAGE)
            StroikaBuildPackage_ (${reference_} "${STROIKA_LOCK_}")
        else ()
            StroikaPackageLock_ (lock_ ${reference_})
            StroikaLock_ ("${lock_}" "another build of ${reference_}")
            StroikaLockCache_ ()
            StroikaMissingPackages_ (missing_)
            StroikaUnlockCache_ ()
            if (reference_ IN_LIST missing_) # not built by another meanwhile
                StroikaBuildPackage_ (${reference_} "${lock_}")
            endif ()
            file (LOCK "${lock_}" RELEASE)
        endif ()
    endforeach ()
    return ()
endif ()

#
# StroikaFailed_ (<log>)
#
# Stops, showing the end of the log
#
function (StroikaFailed_ log)
    file (READ "${log}" end_)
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
    message (FATAL_ERROR "${PACKAGE}: failed - its log: ${log}")
endfunction ()

#
# StroikaFetch_ (<variable> <log> <start>)
#
# The package from the cache, copied into the Builds directory: <variable> is what the cache lacks for that, if anything. If
# nothing, what Conan says is written to <log>, after <start> - or added to it, if <start> is empty.
#
function (StroikaFetch_ variable log start)
    StroikaLockCache_ ()
    StroikaExportRecipes_ (exported_)
    execute_process (COMMAND "${CONAN}" install --requires ${PACKAGE} ${OPTIONS} --lockfile "${lockfile_}"
            --deployer "${RECIPES_DIRECTORY}/StroikaDeploy.py" --deployer "${RECIPES_DIRECTORY}/StroikaRemoveOldVersions.py"
            --deployer-folder "${BUILDS_DIRECTORY}" --output-folder "${scriptDirectory_}"
        OUTPUT_VARIABLE output_ ERROR_VARIABLE output_ RESULT_VARIABLE result_)
    set (missing_)
    if (NOT result_ EQUAL 0)
        StroikaMissingPackages_ (missing_)
    endif ()
    if (NOT missing_)
        if (start)
            file (REMOVE "${log}")
        endif ()
        file (APPEND "${log}" "${start}${exported_}${output_}")
        if (NOT result_ EQUAL 0)
            # In case it failed for want of a recipe (its folder is there, but Conan's database does not have it, e.g.
            # deleted), the next run exports them again
            foreach (reference_ IN LISTS GRAPH)
                StroikaRecipeDigest_ (digest_ ${reference_})
                file (REMOVE "${CONAN_HOME}/stroika-recipes/${digest_}.txt")
            endforeach ()
            StroikaFailed_ ("${log}")
        endif ()
    endif ()
    StroikaUnlockCache_ ()
    set (${variable} "${missing_}" PARENT_SCOPE)
endfunction ()

string (TIMESTAMP start_ "%s")
file (MAKE_DIRECTORY "${LOG_DIRECTORY}")
StroikaPackageLock_ (lock_ ${PACKAGE})
StroikaLock_ ("${lock_}" "another build of it")
set (log_ "${LOG_DIRECTORY}/FetchLog.txt")
string (TIMESTAMP now_ "%Y-%m-%d %H:%M:%S")
StroikaFetch_ (missing_ "${log_}" "${PACKAGE}: from Conan's cache, ${now_}\n\n")
set (built_ OFF)
if (missing_)
    set (built_ ON)
    set (log_ "${LOG_DIRECTORY}/BuildRecipeLog.txt")
    execute_process (COMMAND "${CMAKE_COMMAND}" "-DSTROIKA_BUILD_=${missing_}" "-DSTROIKA_LOCK_=${lock_}" "-DMAKE=${MAKE}" -P "${CMAKE_SCRIPT_MODE_FILE}"
        OUTPUT_FILE "${log_}" ERROR_FILE "${log_}" RESULT_VARIABLE result_)
    if (NOT result_ EQUAL 0)
        StroikaFailed_ ("${log_}")
    endif ()
    StroikaFetch_ (missing_ "${log_}" "")
    if (missing_)
        message (FATAL_ERROR "${PACKAGE}: built, but Conan's cache lacks ${missing_}: changed, or removed, meanwhile - build again (its log: ${log_})")
    endif ()
endif ()

# Conan's warnings - StroikaDeploy.py's among them - on the console too: WARN: after the scope, if any (a package's)
file (STRINGS "${log_}" warnings_ REGEX "^([^ ]+: )?WARN: ")
foreach (warning_ IN LISTS warnings_)
    message (NOTICE "${warning_}")
endforeach ()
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
