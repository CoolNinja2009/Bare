# Makes a copy of starter/, builds it and tests it, as an agent does. Script variables:
#   STARTER    the folder starter/
#   BARE_DIR   this copy of Bare
#   WORK       where the copy goes. It has spaces in it, and is kept: only the first run builds SDL
#   OPTIONS    what the copy is configured with, a list: the parent build's generator, compiler and sources, so nothing is downloaded
#   CONFIG     Debug, Release, ...
#   LOST       only configure, without BARE_DIR and with a wrong one. Both must say what to do
cmake_minimum_required(VERSION 3.24)
unset(ENV{BARE_DIR})
file(COPY "${STARTER}/" DESTINATION "${WORK}" PATTERN build EXCLUDE)

if(LOST)
    foreach(where "" "-DBARE_DIR=${WORK}")
        file(REMOVE_RECURSE "${WORK}/build")
        execute_process(COMMAND "${CMAKE_COMMAND}" -S . -B build ${OPTIONS} ${where} WORKING_DIRECTORY "${WORK}"
                        OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code)
        message("exit code ${code}\n${said}")
        if(code EQUAL 0)
            message(SEND_ERROR "it was configured without Bare")
        endif()
        if(NOT said MATCHES "Set BARE_DIR to your copy of Bare: cmake -S . -B build -DBARE_DIR=/path/to/Bare\n")
            message(SEND_ERROR "it doesn't say what to do")
        endif()
    endforeach()
    return()
endif()

function(run)
    string(TIMESTAMP before "%s")
    execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${WORK}" RESULT_VARIABLE code COMMAND_ECHO STDOUT)
    string(TIMESTAMP after "%s")
    math(EXPR took "${after} - ${before}")
    message("exit code ${code} after ${took} s")
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "starter/ doesn't work")
    endif()
endfunction()
run("${CMAKE_COMMAND}" -S . -B build ${OPTIONS} "-DBARE_DIR=${BARE_DIR}")
run("${CMAKE_COMMAND}" --build build --config ${CONFIG} --parallel 4)
run("${WORK}/build/bin/bare" test build/bin/myapp app.test)
