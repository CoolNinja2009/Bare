cmake_minimum_required(VERSION 3.24)

# Where Bare is: -DBARE_DIR=... or the environment variable BARE_DIR. It is remembered in build/.
if(NOT BARE_DIR)
    set(BARE_DIR "$ENV{BARE_DIR}" CACHE UNINITIALIZED "")
endif()
set(BARE_DIR "" CACHE PATH "Your copy of Bare")   # makes a relative path absolute, from where cmake was started
if(NOT EXISTS "${BARE_DIR}/include/bare.h")
    unset(BARE_DIR CACHE)
    message(FATAL_ERROR " Set BARE_DIR to your copy of Bare: cmake -S . -B build -DBARE_DIR=/path/to/Bare")
endif()

project(MyApp C)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "$<1:${CMAKE_BINARY_DIR}/bin>")   # $<1:...>: no Debug folder in it with Visual Studio
set(BARE_BUILD_CLI ON)                                               # build/bin/bare, which tests the app
add_subdirectory("${BARE_DIR}" bare)

bare_add_app(myapp main.c)
