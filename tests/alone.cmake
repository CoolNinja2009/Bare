# An app that is started with BARE_TEST set, but not by the bare tool: it must say so in one line and end, not run where nobody sees it.
# Script variables: APP. The dummy driver of its test keeps it off the desktop if it ever got past BARE_TEST.
set(ENV{BARE_TEST} "anything")
unset(ENV{BARE_TEST_REPORT})
execute_process(COMMAND "${APP}" OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code TIMEOUT 10)
message("exit code ${code}\n${said}")
if(NOT code STREQUAL 2)
    message(SEND_ERROR "expected exit code 2")
endif()
if(NOT said MATCHES "^bare: [^\n]*BARE_TEST_REPORT[^\n]*bare test[^\n]*\n$")
    message(SEND_ERROR "it doesn't say in one line what is missing")
endif()
