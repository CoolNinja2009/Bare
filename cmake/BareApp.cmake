# bare_add_app(): an app that links Bare, and doesn't build with a mistake that would only look wrong on the screen.
#
#   bare_add_app(myapp main.c other.c)
#
# It is add_executable and target_link_libraries(myapp PRIVATE bare), which work as well, in C11, plus this: warnings that mean a
# bug are errors, such as .color = 0xFF0000 (it is BARE_HEX(0xFF0000)), .padding = {8, 16} (.pad has four sides) and "%d" for a
# float. No -Wall: an unused variable doesn't stop a build. Only this app is held to it, never the rest of a project.
#
# starter/ is a whole app made with it, to copy.

function(bare_add_app name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE bare)
    set_target_properties(${name} PROPERTIES C_STANDARD 11)
    target_compile_definitions(${name} PRIVATE BARE__GNU_FORMATS)   # bare.h: %zu is right in bare_textf with MinGW too
    if(MSVC)
        # {8, 16} is an error there anyway. A wrong colour stays a warning: /we4305 would stop .opacity = 0.5 too
        set(options /W3 /we4133 /we4477 /we4013 /we4715)
    else()
        # GCC's warning about {8, 16} has no name, so it can't be picked out: all that are on without -Wall count
        set(options -Werror -Wformat -Wreturn-type -Wno-error=deprecated-declarations
            -Wno-error=unused-result)            # Linux has it for fgets, system and others in a Release build
        if(CMAKE_C_COMPILER_ID STREQUAL "GNU")   # snprintf that cuts a long text off is no bug
            list(APPEND options -Wno-error=format-truncation)
        endif()
        if(BARE_KNOWS_C2Y)
            list(APPEND options -Wno-c2y-extensions)
        endif()
    endif()
    target_compile_options(${name} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${options}>")   # not for an icon's .rc
endfunction()
