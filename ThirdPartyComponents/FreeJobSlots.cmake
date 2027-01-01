#
# Prints which of the job slots are free, as a list of their numbers: "-- 1;2;5" (StroikaTakeJobSlots_, in ConanSteps.cmake).
#     cmake -DJOB_SLOTS=<the directory of their lock files> -DJOBS=<how many slots there are> -P FreeJobSlots.cmake
#
# A process of its own, as a build may look once a second for many minutes, and each time CMake's file (LOCK) does not get a
# lock, it leaves the lock file open until the process ends (as of CMake 4.2.3). Looking in the build's own process, it soon had
# as many files open as macOS allows a process, 256, and failed: "creation failed (check permissions)".
#
cmake_minimum_required (VERSION 3.22)
set (free_)
foreach (i_ RANGE 1 ${JOBS})
    file (LOCK "${JOB_SLOTS}/${i_}.lock" GUARD PROCESS TIMEOUT 0 RESULT_VARIABLE result_)
    if (result_ EQUAL 0)
        list (APPEND free_ ${i_})
        # here, not as the process ends: Windows may then take a while to free it
        file (LOCK "${JOB_SLOTS}/${i_}.lock" RELEASE)
    endif ()
endforeach ()
message (STATUS "${free_}")
