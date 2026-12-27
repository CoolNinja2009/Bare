# Runs a script COUNT times and compares everything the tool says. Script variables: BARE, APP, SCRIPT, COUNT, WORK (an empty folder).
cmake_minimum_required(VERSION 3.24)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
foreach(n RANGE 1 ${COUNT})
    execute_process(COMMAND "${BARE}" test "${APP}" "${SCRIPT}" OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code WORKING_DIRECTORY "${WORK}")
    string(REGEX REPLACE "(^|\n)mark [^\n]*" "" said "${said}")   # real times
    if(n EQUAL 1)
        set(first "${said}")
        if(NOT code EQUAL 0 OR NOT said MATCHES "\nTREE ")   # the tree has the place of everything
            message(FATAL_ERROR "exit code ${code}\n${said}")
        endif()
    elseif(NOT said STREQUAL first OR NOT code EQUAL 0)
        message(FATAL_ERROR "run ${n} of ${COUNT} ended with ${code} and isn't the same as the first.\n${first}\n---- ${n}\n${said}")
    endif()
endforeach()
string(LENGTH "${first}" length)
message("${COUNT} runs, the same ${length} characters")
