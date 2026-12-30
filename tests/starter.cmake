# Makes a copy of starter/, builds it and tests it, as an agent does. Script variables:
#   STARTER    the folder starter/
#   BARE_SOURCE  this copy of Bare. It is copied too, to "my Bare" beside WORK, so that its path has a space as well
#   WORK       where the copy goes. It has spaces in it, and is kept: only the first run builds SDL
#   OPTIONS    what the copy is configured with, a list: the parent build's generator, compiler and sources, so nothing is downloaded
#   CONFIG     Debug, Release, ...
#   LOST       only configure, without BARE_DIR and with a wrong one. Both must say what to do
#   FIND       only configure, with a make-believe Bare, whose place is given in every way there is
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

if(FIND)
    # cmake is started in the folder above the app, so a path relative to the app's folder would be wrong.
    cmake_path(GET WORK PARENT_PATH above)
    file(WRITE "${above}/my Bare/include/bare.h" "")
    file(WRITE "${above}/my Bare/CMakeLists.txt" "message(\"Bare is in [\${CMAKE_CURRENT_SOURCE_DIR}]\")\nfunction(bare_add_app)\nendfunction()\n")
    set(places "my Bare" "${above}/my Bare")
    if(CMAKE_HOST_WIN32)
        cmake_path(NATIVE_PATH above native)
        list(APPEND places "${native}\\my Bare")
    endif()
    file(REMOVE_RECURSE "${WORK}/build")
    foreach(how option variable)
        foreach(place IN LISTS places)
            set(option "-DBARE_DIR=${place}")
            if(how STREQUAL "variable")
                set(ENV{BARE_DIR} "${place}")
                set(option -UBARE_DIR)   # what the last one left in build/
            endif()
            foreach(again "${option}" "")   # the second time it is remembered
                execute_process(COMMAND "${CMAKE_COMMAND}" -S app -B app/build ${OPTIONS} ${again} WORKING_DIRECTORY "${above}"
                                OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code)
                unset(ENV{BARE_DIR})
                string(FIND "${said}" "Bare is in [${above}/my Bare]" at)
                if(NOT code EQUAL 0 OR at EQUAL -1)
                    message(SEND_ERROR "${how} ${place}: exit code ${code}\n${said}")
                endif()
            endforeach()
        endforeach()
    endforeach()
    return()
endif()

cmake_path(GET WORK PARENT_PATH bare)
string(APPEND bare "/my Bare")
foreach(part CMakeLists.txt assets cmake include shaders src tools/bare)   # what an app needs of it
    cmake_path(GET part PARENT_PATH folder)
    file(COPY "${BARE_SOURCE}/${part}" DESTINATION "${bare}/${folder}")
endforeach()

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
run("${CMAKE_COMMAND}" -S . -B build ${OPTIONS} "-DBARE_DIR=${bare}")
run("${CMAKE_COMMAND}" --build build --config ${CONFIG} --parallel 4)
run("${WORK}/build/bin/bare" test build/bin/myapp app.test)

# A name that isn't there: the build says which are. Not with Visual Studio's generator (cmake/BareApp.cmake).
if(OPTIONS MATCHES "Visual Studio|Xcode" OR CMAKE_VERSION VERSION_LESS 3.25)
    return()
endif()
# Built once more first, as if the tool alone were new: that is no reason to compile an app again. Make always says "Built target myapp".
file(GLOB tool "${WORK}/build/bin/bare" "${WORK}/build/bin/bare.exe")
file(TOUCH "${tool}")
execute_process(COMMAND "${CMAKE_COMMAND}" --build build WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code)
if(NOT code EQUAL 0 OR said MATCHES "(Building C object|Linking C executable) [^\n]*(myapp|main\\.c)")
    message(SEND_ERROR "a new tool compiles the app again:\n${said}")
endif()
file(READ "${WORK}/main.c" main)
string(REPLACE ".size = 28" ".font_size = 28" wrong "${main}")
file(WRITE "${WORK}/main.c" "${wrong}")
execute_process(COMMAND "${CMAKE_COMMAND}" --build build WORKING_DIRECTORY "${WORK}" OUTPUT_VARIABLE said ERROR_VARIABLE said RESULT_VARIABLE code)
file(WRITE "${WORK}/main.c" "${main}")
message("${said}")
if(code EQUAL 0 OR NOT said MATCHES "\nhint     main\\.c:10: BareTextStyle has no \"font_size\": use \\.size\\. It has: size ")
    message(SEND_ERROR "there is no hint")
endif()
