# Runs the bare tool once and checks its exit code and what it printed. Script variables:
#   BARE       the tool
#   APP        the app of `bare test APP -c DO`; without it only ARGS are passed
#   DO         commands, "" if it isn't given
#   SCRIPT     a script file to use in place of DO
#   SAW        what the app must have written into its log file (tests/apps/log.h), line by line, a list. It is given to the app
#              as the last argument
#   LAUNCH     a command that starts the tool, a list (tests/apps/launch.c)
#   ARGS       more arguments, a list
#   EXIT       the exit code to expect
#   MATCH      regular expressions that the output must have, a list; NOT_MATCH: must not have
#   WORK       an empty folder for this test alone. The tool's temporary files go into it, and none may be left
#   COPY       a folder name in WORK: the app is copied there first, and started without its .exe
#   TRICKY     pass arguments that are hard to quote, which the app prints in []
#   STILL      a file in WORK (also given to the app, as the last argument) that must not grow after the tool ended
cmake_minimum_required(VERSION 3.24)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/tmp ü")
foreach(name TMP TEMP TMPDIR)
    set(ENV{${name}} "${WORK}/tmp ü")
endforeach()

if(COPY)
    file(COPY "${APP}" DESTINATION "${WORK}/${COPY}")
    cmake_path(GET APP STEM LAST_ONLY name)
    set(APP "${WORK}/${COPY}/${name}")
endif()
if(STILL)
    set(STILL "${WORK}/${STILL}")
    list(APPEND ARGS "${STILL}")
endif()

if(DEFINED SAW)
    if(NOT "--" IN_LIST ARGS)
        list(APPEND ARGS --)
    endif()
    list(APPEND ARGS "${WORK}/log.txt")
endif()
set(out OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code TIMEOUT 50)   # one variable: both, in order
if(TRICKY)
    execute_process(COMMAND "${BARE}" test "${APP}" -- "two words" "" "a \"quote\"" "back\\" "both \\\\\" \\" ${out})
    foreach(want "[two words]" "[]" "[a \"quote\"]" "[back\\]" "[both \\\\\" \\]")
        string(FIND "${said}" "${want}" at)
        if(at EQUAL -1)
            message(SEND_ERROR "the app didn't get ${want}")
        endif()
    endforeach()
elseif(SCRIPT)
    execute_process(COMMAND ${LAUNCH} "${BARE}" test "${APP}" "${SCRIPT}" ${ARGS} ${out})
elseif(APP)
    execute_process(COMMAND ${LAUNCH} "${BARE}" test "${APP}" -c "${DO}" ${ARGS} ${out})
else()
    execute_process(COMMAND "${BARE}" ${ARGS} ${out})
endif()

message("exit code ${code}\n${said}")
if(NOT code STREQUAL EXIT)
    message(SEND_ERROR "expected exit code ${EXIT}, got ${code}")
endif()
foreach(want IN LISTS MATCH)
    if(NOT said MATCHES "${want}")
        message(SEND_ERROR "the output doesn't have: ${want}")
    endif()
endforeach()
foreach(bad IN LISTS NOT_MATCH)
    if(said MATCHES "${bad}")
        message(SEND_ERROR "the output has: ${bad}")
    endif()
endforeach()
if(DEFINED SAW)
    set(lines)
    if(EXISTS "${WORK}/log.txt")
        file(STRINGS "${WORK}/log.txt" lines ENCODING UTF-8)
    endif()
    if(NOT "${lines}" STREQUAL "${SAW}")
        message(SEND_ERROR "the app was told: ${lines}\nand not:          ${SAW}")
    endif()
endif()
file(GLOB left "${WORK}/tmp ü/*")
if(left)
    message(SEND_ERROR "left behind: ${left}")
endif()
if(STILL AND EXISTS "${STILL}")   # on a slow machine the child may never have started
    file(SIZE "${STILL}" before)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
    file(SIZE "${STILL}" after)
    message("the child wrote ${before} bytes")
    if(NOT before EQUAL after)
        message(SEND_ERROR "a child process of the app is still running")
    endif()
endif()
