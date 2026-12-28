# Runs the script of a program that a page shows (guide.cmake), in an empty folder, so that nothing is there that an earlier run saved.
# Script variables: BARE, the tool; APP; SCRIPT, which has the name and the lines of the page; WORK, the folder.
cmake_minimum_required(VERSION 3.24)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
cmake_path(GET SCRIPT FILENAME page)
cmake_path(RELATIVE_PATH SCRIPT BASE_DIRECTORY "${WORK}" OUTPUT_VARIABLE script)
execute_process(COMMAND "${BARE}" test "${APP}" "${script}" WORKING_DIRECTORY "${WORK}" TIMEOUT 50
                OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code)
string(REPLACE "${script}" "${page}" said "${said}")
message("exit code ${code}\n${said}")
if(NOT code EQUAL 0)
    message(FATAL_ERROR " ${page}: its script fails")
elseif(said MATCHES "\n  note ")
    message(FATAL_ERROR " ${page}: it passes with a note, which says what the script doesn't prove, or what the app does wrong")
endif()
