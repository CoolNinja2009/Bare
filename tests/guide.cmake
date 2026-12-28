# The pages for agents: every program that they show is built and tested, straight from the page. A page is added with one line in
# CMakeLists.txt, bare_check_page(FILE LINES BYTES). What a page can have:
#
#   ```c                       a complete program, if the first line is its name, of the letters a to z and _. It is built with bare_add_app
#   /* clock.c */              and with Bare's own warnings as errors
#
#   ```                        the next fence is its script. It is the test guide_clock, run by bare test
#   # clock.test
#
#   ```c                       any other C is a piece. It is compiled inside a frame, with the variables of guide/piece.h
#   /* outside */              in the first line: it is compiled at file level. The pieces after it on that page can use it
#   /* wrong */                in the first line: it isn't compiled
#
#   <!-- a comment -->         isn't looked at
#
# guide_text.cmake has the rest: the limits, the names and the links. An error of the compiler, of bare test and of these files has the
# page and the line in it.
#
# GCC's -Wpedantic is one of the warnings. It refuses bare_text("a"), bare_input(buf, cap) and bare_box() without any option.
#
# Nothing here puts text of a page into a list: a ; would split it, and a [ would keep it together.

# A mistake in the page. The space keeps CMake from breaking the line.
function(guide_error line message)
    if(NOT guide_quiet)
        message(SEND_ERROR " ${guide_page}:${line}: ${message}")
    endif()
endfunction()

# The text, byte for byte. file(WRITE) would give it the line ends of Windows there. A file that has this text already isn't touched.
function(guide_write file text)
    string(LENGTH "${text}" length)
    math(EXPR length "${length} - 1")
    string(SUBSTRING "${text}" 0 ${length} text)   # its last line end is added again
    file(CONFIGURE OUTPUT "${file}" CONTENT "@text@" @ONLY NEWLINE_STYLE UNIX)
endfunction()

# Sets out to the line without its comments. comment is the line where a comment began that is still open, or 0.
function(guide_uncomment line text out)
    set(kept "")
    while(TRUE)
        if(comment)
            string(FIND "${text}" "-->" at)
            if(at EQUAL -1)
                break()
            endif()
            math(EXPR at "${at} + 3")
            string(SUBSTRING "${text}" ${at} -1 text)
            set(comment 0)
        endif()
        string(FIND "${text}" "<!--" at)
        if(at EQUAL -1)
            string(APPEND kept "${text}")
            break()
        endif()
        if(text MATCHES "^([^`]*`[^`]*`)(.*)$")   # in `code` it isn't one
            string(LENGTH "${CMAKE_MATCH_1}" code)
            string(FIND "${text}" "`" tick)
            if(tick LESS at)
                string(APPEND kept "${CMAKE_MATCH_1}")
                string(SUBSTRING "${text}" ${code} -1 text)
                continue()
            endif()
        endif()
        string(SUBSTRING "${text}" 0 ${at} before)
        string(APPEND kept "${before}")
        math(EXPR at "${at} + 4")
        string(SUBSTRING "${text}" ${at} -1 text)
        set(comment ${line})
    endwhile()
    set(comment ${comment} PARENT_SCOPE)
    set(${out} "${kept}" PARENT_SCOPE)
endfunction()

# Reads a page, and calls it `name` in errors. It sets, with N from 1:
#   page_text, page_lines            all of it, with \n as line ends; how many lines
#   seen_N, prose_N                  line N without comments; empty in prose if it belongs to a fence
#   fences                           how many
#   fence_N_line _word _first _text  the line of its ```; what follows that; its first line; all of it
macro(guide_walk file name)
    set(guide_page "${name}")
    file(READ "${file}" page_text)
    string(REPLACE "\r\n" "\n" page_text "${page_text}")
    set(rest "${page_text}")
    set(page_lines 0)
    set(fences 0)
    set(open 0)
    set(comment 0)
    set(crooked OFF)
    while(NOT rest STREQUAL "")
        math(EXPR page_lines "${page_lines} + 1")
        string(FIND "${rest}" "\n" at)
        string(SUBSTRING "${rest}" 0 ${at} line)
        if(at EQUAL -1)
            set(rest "")
        else()
            math(EXPR at "${at} + 1")
            string(SUBSTRING "${rest}" ${at} -1 rest)
        endif()
        set(seen_${page_lines} "")
        set(prose_${page_lines} "")
        if(open AND line MATCHES "^``` *$")
            set(open 0)
        elseif(open)
            if(fence_${fences}_text STREQUAL "")
                set(fence_${fences}_first "${line}")
            endif()
            string(APPEND fence_${fences}_text "${line}\n")
            set(seen_${page_lines} "${line}")
        elseif(NOT comment AND line MATCHES "^```([a-z0-9+-]*) *$")
            set(open ${page_lines})
            math(EXPR fences "${fences} + 1")
            set(fence_${fences}_line ${page_lines})
            set(fence_${fences}_word "${CMAKE_MATCH_1}")
            set(fence_${fences}_first "")
            set(fence_${fences}_text "")
        else()
            guide_uncomment(${page_lines} "${line}" line)
            if(NOT line MATCHES "^[ \t>]*(```|~~~)")
            elseif(crooked)   # its end
                set(crooked OFF)
            else()
                set(crooked ON)
                guide_error(${page_lines} "a fence is three backticks at the start of the line, and a word such as c")
            endif()
            set(seen_${page_lines} "${line}")
            set(prose_${page_lines} "${line}")
        endif()
    endwhile()
    if(open)
        guide_error(${open} "this fence is never closed")
    elseif(comment)
        guide_error(${comment} "this comment is never closed")
    endif()
endmacro()

# Sorts the fences of the page that guide_walk read:
#   programs                         their names; program_NAME, script_NAME: the texts; program_NAME_line, script_NAME_line: of the fences
#   pieces                           how many; piece_N: the number of its fence
macro(guide_sort)
    set(programs)
    set(pieces 0)
    set(fence 0)
    while(fence LESS fences)
        math(EXPR fence "${fence} + 1")
        set(first "${fence_${fence}_first}")
        set(at ${fence_${fence}_line})
        if(first MATCHES "^/\\* ([a-z_]+)\\.c \\*/$")
            set(program ${CMAKE_MATCH_1})
            if(NOT fence_${fence}_word STREQUAL "c")
                guide_error(${at} "the program ${program} must be in a fence that begins with ```c")
            endif()
            get_property(other GLOBAL PROPERTY guide_program_${program})
            if(other)
                guide_error(${at} "the program ${program} is already in ${other}")
            endif()
            set_property(GLOBAL PROPERTY guide_program_${program} "${guide_page}:${at}")
            list(APPEND programs ${program})
            set(program_${program} "${fence_${fence}_text}")
            set(program_${program}_line ${at})
            math(EXPR next "${fence} + 1")
            if(next GREATER fences OR NOT fence_${next}_first STREQUAL "# ${program}.test")
                guide_error(${at} "the program ${program} has no script: the next fence must begin with # ${program}.test")
            else()
                set(script_${program} "${fence_${next}_text}")
                set(script_${program}_line ${fence_${next}_line})
                set(fence ${next})
            endif()
        elseif(first MATCHES "^/\\* *[^ ]*\\.[cC]( |\\*|:|$)")
            guide_error(${at} "the name of a program has only the letters a to z and _, and its line is /* name.c */")
        elseif(first MATCHES "^# ([a-z_]+)\\.test *$")
            guide_error(${at} "a script without its program: the fence before it must begin with /* ${CMAKE_MATCH_1}.c */")
        elseif(fence_${fence}_word STREQUAL "c" AND NOT first STREQUAL "/* wrong */")
            math(EXPR pieces "${pieces} + 1")
            set(piece_${pieces} ${fence})
        endif()
    endwhile()
endmacro()

# Makes the program and its test. What the compiler gets says that it comes from the page.
function(guide_build_program program)
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/guide/${program}")
    set(text "${program_${program}}")
    math(EXPR line "${program_${program}_line} + 1")
    guide_write("${CMAKE_CURRENT_BINARY_DIR}/guide/${program}.c" "${text}")
    guide_write("${dir}/${program}.c" "#line ${line} \"${file}\"\n${text}")
    bare_add_app(guide_${program} "${dir}/${program}.c")
    set_target_properties(guide_${program} PROPERTIES OUTPUT_NAME ${program} RUNTIME_OUTPUT_DIRECTORY "${dir}")
    if(MSVC)   # /W3 and /W4 together are a warning of their own
        get_target_property(options guide_${program} COMPILE_OPTIONS)
        string(REPLACE "/W3" "/W4" options "${options}")
        set_target_properties(guide_${program} PROPERTIES COMPILE_OPTIONS "${options}")
        target_compile_definitions(guide_${program} PRIVATE _CRT_SECURE_NO_WARNINGS)   # fopen, strcat
    elseif(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        list(APPEND strict -Werror=format-truncation)
    endif()
    if(NOT MSVC)   # those that bare_add_app lets pass
        list(APPEND strict -Werror=deprecated-declarations -Werror=unused-result)
    endif()
    target_compile_options(guide_${program} PRIVATE ${BARE_STRICT} ${strict})

    # The script has the page's name, and as many empty lines before it as the page has lines.
    get_filename_component(script "${file}" NAME)
    string(REPEAT "\n" ${script_${program}_line} above)
    guide_write("${dir}/${script}" "${above}${script_${program}}")
    add_test(NAME guide_${program} COMMAND bare_cli test $<TARGET_FILE:guide_${program}> "${script}" WORKING_DIRECTORY "${dir}")
    set_tests_properties(guide_${program} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
endfunction()

# The pieces of a page are one file of the target guide_pieces.
function(guide_build_pieces slug)
    set(all "#include \"bare.h\"\n")
    set(n 0)
    while(n LESS pieces)
        math(EXPR n "${n} + 1")
        set(fence ${piece_${n}})
        math(EXPR line "${fence_${fence}_line} + 1")
        set(text "#line ${line} \"${file}\"\n${fence_${fence}_text}")
        if(fence_${fence}_first STREQUAL "/* outside */")
            string(APPEND all "${text}")
        else()
            string(APPEND all "void guide_piece_${line}(void);\nvoid guide_piece_${line}(void) {\n#include \"piece.h\"\n    while (bare_frame()) {\n${text}    }\n}\n")
        endif()
    endwhile()
    guide_write("${CMAKE_CURRENT_BINARY_DIR}/guide/pieces/${slug}.c" "${all}")
    if(NOT TARGET guide_pieces)
        add_library(guide_pieces OBJECT)
        target_link_libraries(guide_pieces PRIVATE bare)
        target_include_directories(guide_pieces PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guide)
        target_compile_definitions(guide_pieces PRIVATE BARE__GNU_FORMATS)   # as bare_add_app
        # A piece doesn't show all: what it leaves unused, or declares again, is no mistake.
        if(MSVC)
            target_compile_definitions(guide_pieces PRIVATE _CRT_SECURE_NO_WARNINGS)
            target_compile_options(guide_pieces PRIVATE ${BARE_STRICT} /wd4100 /wd4101 /wd4189 /wd4210 /wd4456 /wd4457 /wd4459 /wd4505 /wd4702)
        else()
            target_compile_options(guide_pieces PRIVATE ${BARE_STRICT} -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-parameter
                                                        -Wno-unused-function -Wno-unused-local-typedefs)
        endif()
    endif()
    target_sources(guide_pieces PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/guide/pieces/${slug}.c")
endfunction()

# A page that ctest holds to its word. The file is relative to the repository. It may have so many lines and bytes; 0: any number.
function(bare_check_page page lines bytes)
    set(file "${PROJECT_SOURCE_DIR}/${page}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    guide_walk("${file}" "${page}")
    guide_sort()
    get_filename_component(slug "${page}" NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9]+" "_" slug "${slug}")
    foreach(program IN LISTS programs)
        if(program MATCHES "^(pieces|extracts_exactly|text_.*|page_.*)$")
            guide_error(${program_${program}_line} "guide_${program} is a name of the checker's own")
        elseif(DEFINED script_${program} AND NOT TARGET guide_${program})   # or guide_sort has said what is wrong
            guide_build_program(${program})
        endif()
    endforeach()
    if(pieces)
        guide_build_pieces(${slug})
    endif()
    add_test(NAME guide_page_${slug} COMMAND ${CMAKE_COMMAND} "-DPAGES=${file}" -DLINES=${lines} -DBYTES=${bytes} "-DROOT=${PROJECT_SOURCE_DIR}"
             -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guide_text.cmake)
    set_tests_properties(guide_page_${slug} PROPERTIES TIMEOUT 60)
endfunction()
