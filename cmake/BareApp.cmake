# bare_add_app(): an app that links Bare, and doesn't build with a mistake that would only look wrong on the screen.
#
#   bare_add_app(myapp main.c other.c)
#
# It is add_executable and target_link_libraries(myapp PRIVATE bare), which work as well, in C11, plus this: warnings that mean a
# bug are errors, such as .color = 0xFF0000 (it is BARE_HEX(0xFF0000)), .padding = {8, 16} (.pad has four sides), "%d" for a float
# in bare_fmt, and a function that forgets its return. An unused variable doesn't stop a build. Only this app is held to it, never the
# rest of a project. Visual Studio's compiler sees less: it only warns about the colour, and checks no format of bare_fmt and
# bare_textf (it does check printf's).
#
# An app with bare_rt (ray tracing) is made with add_executable and target_link_libraries(myapp PRIVATE bare_rt).
#
# starter/ is a whole app made with it, to copy.
#
# When it doesn't build, `bare cc` (tools/bare/cc.c) adds up to three hints to the compiler's messages: which names bare.h has instead.
# -DBARE_HINTS=OFF: without them. Visual Studio's and Xcode's generators ignore compiler launchers, so there are no hints with those, and
# none when cross compiling, as the tool is built for the other computer.
option(BARE_HINTS "Hints from bare.h after a failed build of a bare_add_app" ON)

# Clang warns about much that is only untidy, such as if ((x == 1)), so there the errors are named. Not every version knows all of them.
set(BARE_APP_ERRORS "")   # not without a value: that would bring back the list of the last configure
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
    include(CheckCCompilerFlag)
    foreach(name constant-conversion excess-initializers format return-type incompatible-pointer-types int-conversion
                 implicit-function-declaration)
        string(MAKE_C_IDENTIFIER "BARE_KNOWS_${name}" knows)
        check_c_compiler_flag(-Werror=${name} ${knows})
        if(${knows})
            list(APPEND BARE_APP_ERRORS -Werror=${name})
        endif()
    endforeach()
    check_c_compiler_flag(-Wformat-security BARE_KNOWS_format_security)   # a part of format: bare_textf(name), which mostly works
    if(BARE_KNOWS_format_security)
        list(APPEND BARE_APP_ERRORS -Wno-error=format-security)
    endif()
    check_c_compiler_flag(-Wformat-zero-length BARE_KNOWS_format_zero_length)   # another: bare_fmt(""), which is right
    if(BARE_KNOWS_format_zero_length)
        list(APPEND BARE_APP_ERRORS -Wno-error=format-zero-length)
    endif()
    # A part of incompatible-pointer-types: char *s = names[i] with const names, which is no bug for certain.
    check_c_compiler_flag(-Wincompatible-pointer-types-discards-qualifiers BARE_KNOWS_discards_qualifiers)
    if(BARE_KNOWS_discards_qualifiers)
        list(APPEND BARE_APP_ERRORS -Wno-error=incompatible-pointer-types-discards-qualifiers)
    endif()
endif()
set(BARE_APP_ERRORS "${BARE_APP_ERRORS}" CACHE INTERNAL "")   # for a bare_add_app outside of the folder that added Bare

# Puts `bare cc` before the compiler of an app, and before the user's own launcher (ccache), which goes on seeing the plain command.
function(bare_app_hints name)
    # Before 3.25 a launcher can't be a generator expression, and the tool's path is known in no other way with Ninja Multi-Config.
    if(NOT BARE_HINTS OR NOT TARGET bare_cli OR NOT CMAKE_GENERATOR MATCHES "Ninja|Makefiles" OR CMAKE_CROSSCOMPILING OR CMAKE_VERSION VERSION_LESS 3.25)
        return()
    endif()
    cmake_path(SET header NORMALIZE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../include/bare.h")
    set(launcher $<TARGET_FILE:bare_cli> cc --header ${header} -- ${CMAKE_C_COMPILER_LAUNCHER})
    set_target_properties(${name} PROPERTIES C_COMPILER_LAUNCHER "${launcher}")
    add_dependencies(${name} bare_cli)   # it must be there first. The app isn't compiled again when only the tool is new
endfunction()

# The compiler's options for an app, into the variable `out`.
function(bare_app_options out)
    if(MSVC)
        # /utf-8: without it a source with "é" is read in the computer's own code page, and on a Japanese one it may not compile.
        # {8, 16} is an error there anyway. A wrong colour stays a warning: /we4305 would stop .opacity = 0.5 too
        set(options /utf-8 /W3 /we4133 /we4477 /we4013 /we4715)
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
        set(options ${BARE_APP_ERRORS})
        if(BARE_KNOWS_C2Y)
            list(APPEND options -Wno-c2y-extensions)
        endif()
    else()
        # GCC's warning about {8, 16} has no name, so it can't be picked out: all that are on without -Wall count. The exceptions:
        # Linux has unused-result for fgets, system and others in a Release build, snprintf that cuts a long text off is no bug,
        # Ubuntu turns format-security on, for bare_textf(name), and bare_fmt("") is an empty text
        set(options -Werror -Wformat -Wreturn-type -Wno-error=deprecated-declarations -Wno-error=unused-result
                    -Wno-error=format-truncation -Wno-error=format-security
                    -Wno-error=format-zero-length -Wno-error=discarded-qualifiers)
    endif()
    set(${out} "${options}" PARENT_SCOPE)
endfunction()

function(bare_add_app name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE bare)
    set_target_properties(${name} PROPERTIES C_STANDARD 11)
    target_compile_definitions(${name} PRIVATE BARE__GNU_FORMATS)   # bare.h: %zu is right in bare_textf with MinGW too
    bare_app_options(options)
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${options}>")   # not for an icon's .rc
    bare_app_hints(${name})
endfunction()
