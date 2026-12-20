#
# cmake -DSOURCE_DIR=<QuasarBasedHTMLApp> -DWORK_DIR=<where to build it> -DHTML_DIR=<Samples-HTMLUI/html> -DNPM=<npm> -DNODE=<node>
#       -P BuildWebApp.cmake
#
# HTMLUI's web app: its sources copied to WORK_DIR, built there by npm (npm i, npm run typecheck, then npm run build -
# each one's output in a log there), and what that builds (dist/spa) copied to HTML_DIR.
#
file (REMOVE_RECURSE "${WORK_DIR}")
file (MAKE_DIRECTORY "${WORK_DIR}")
# node's directory first on PATH: npm runs node by name - as its install's postinstall step (quasar prepare) does - and the
# build's PATH need not hold it (an MSYS2 login shell's does not), though configure found node where it is installed
cmake_path (GET NODE PARENT_PATH nodeDir_)
if (CMAKE_HOST_WIN32)
    cmake_path (NATIVE_PATH nodeDir_ nodeDir_)
    set (ENV{PATH} "${nodeDir_};$ENV{PATH}")
else ()
    set (ENV{PATH} "${nodeDir_}:$ENV{PATH}")
endif ()
file (GLOB items_ RELATIVE "${SOURCE_DIR}" "${SOURCE_DIR}/.env*" "${SOURCE_DIR}/*.js" "${SOURCE_DIR}/*.ts" "${SOURCE_DIR}/*.mjs"
    "${SOURCE_DIR}/*.json" "${SOURCE_DIR}/*.html" "${SOURCE_DIR}/.prettierrc")
foreach (item_ IN LISTS items_ ITEMS public src)
    if (EXISTS "${SOURCE_DIR}/${item_}")
        file (COPY "${SOURCE_DIR}/${item_}" DESTINATION "${WORK_DIR}")
    endif ()
endforeach ()

function (Run_ log)
    execute_process (COMMAND ${ARGN} WORKING_DIRECTORY "${WORK_DIR}" OUTPUT_FILE "${WORK_DIR}/${log}" ERROR_FILE "${WORK_DIR}/${log}"
        RESULT_VARIABLE result_)
    if (NOT result_ EQUAL 0)
        file (READ "${WORK_DIR}/${log}" text_)
        string (LENGTH "${text_}" length_)
        if (length_ GREATER 2000)
            math (EXPR start_ "${length_} - 2000")
            string (SUBSTRING "${text_}" ${start_} -1 text_)
        endif ()
        message (FATAL_ERROR "HTMLUI's web app: ${ARGN} failed (${result_}) - ${WORK_DIR}/${log} ends:\n${text_}")
    endif ()
endfunction ()

Run_ (NPM-Install.txt "${NPM}" i)
file (REMOVE "${WORK_DIR}/.env") # its build ignores a .env - development builds' only
Run_ (Typecheck.txt "${NPM}" run typecheck) # a type error fails the build; quasar build only strips the types
Run_ (Build.txt "${NPM}" run build)
file (REMOVE_RECURSE "${HTML_DIR}")
file (COPY "${WORK_DIR}/dist/spa/" DESTINATION "${HTML_DIR}")
