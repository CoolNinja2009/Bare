# The pages for agents: every program that they show is built and tested, straight from the page. A page is added with one line in
# CMakeLists.txt, bare_check_page(FILE LINES BYTES). What a page can have:
#
#   ```c                       a complete program, if the first line is its name, of the letters a to z and _. It is built with bare_add_app
#   /* clock.c */              and with Bare's own warnings as errors
#
#   ```                        the next fence is its script. It is the test guide_clock, run by bare test in an empty folder. It needs an
#   # clock.test               expect, and a note fails it too
#
#   ```c                       any other C is a piece. It is compiled inside a frame, with the variables of guide/piece.h
#   /* outside */              in the first line: it is compiled at file level. The pieces after it on that page can use it
#   /* wrong */                in the first line: it isn't compiled
#
#   ```text                    what isn't C: nothing after ```, or one of the words in guide_words. Only its bare_ names are checked
#
#   <!-- a comment -->         isn't looked at
#
# guide_text.cmake has the rest: the limits, the names and the links. An error of the compiler, of bare test and of these files has the
# page and the line in it.
#
# -Wpedantic isn't one of the warnings: GCC's refuses bare_text("a"), bare_input(buf, cap) and bare_box() without any option.
#
# Nothing here puts text of a page into a list: a ; would split it, and a [ would keep it together.

set(guide_words c text bash sh powershell cmake glsl css html jsx)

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

# Finds the first `code` of the line, which can also stand between more backticks: `` a ` ``. Sets from to where it begins and to to where
# it is over; from is -1 if there is none.
function(guide_code text from to)
    set(${from} -1 PARENT_SCOPE)
    set(begin 0)
    while(text MATCHES "^([^`]*)(`+)(.*)$")
        set(ticks "${CMAKE_MATCH_2}")
        set(text "${CMAKE_MATCH_3}")
        string(LENGTH "${CMAKE_MATCH_1}" length)
        math(EXPR begin "${begin} + ${length}")
        string(LENGTH "${ticks}" length)
        math(EXPR inside "${begin} + ${length}")
        set(end ${inside})
        set(rest "${text}")
        while(rest MATCHES "^([^`]*)(`+)(.*)$")   # only as many end it
            set(rest "${CMAKE_MATCH_3}")
            string(LENGTH "${CMAKE_MATCH_1}${CMAKE_MATCH_2}" length)
            math(EXPR end "${end} + ${length}")
            if(CMAKE_MATCH_2 STREQUAL ticks)
                set(${from} ${begin} PARENT_SCOPE)
                set(${to} ${end} PARENT_SCOPE)
                return()
            endif()
        endwhile()
        set(begin ${inside})
    endwhile()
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
        guide_code("${text}" from to)
        if(from GREATER -1 AND from LESS at)   # in `code` it isn't one
            string(SUBSTRING "${text}" 0 ${to} before)
            string(APPEND kept "${before}")
            string(SUBSTRING "${text}" ${to} -1 text)
            continue()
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
            if(NOT "${CMAKE_MATCH_1}" MATCHES "^$" AND NOT "${CMAKE_MATCH_1}" IN_LIST guide_words)
                list(JOIN guide_words ", " words)
                guide_error(${page_lines} "```${fence_${fences}_word} isn't one of ``` followed by nothing, ${words}")
            endif()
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

# Sets out to true if the text looks like C: an #include, a line that begins with a call such as bare_row(, or has one and ends as C does.
# Not so a message that names a call, or the lines of a program that a compiler prints: "   28 |     bare_text(a);".
function(guide_looks_like_c text out)
    set(${out} OFF PARENT_SCOPE)
    string(REGEX REPLACE "\n *[0-9]* +\\|[^\n]*" "" text "\n${text}")
    if(text MATCHES "\n[ \t]*(#[ \t]*include|bare_[a-z0-9_]+\\()" OR
       text MATCHES "bare_[a-z0-9_]+\\([^\n]*[;{},][ \t]*(/[/*][^\n]*)?\n")
        set(${out} ON PARENT_SCOPE)
    endif()
endfunction()

# Sorts the fences of the page that guide_walk read:
#   programs                         their names; program_NAME, script_NAME: the texts; program_NAME_line, script_NAME_line: of the fences
#   pieces                           how many; piece_N: the number of its fence
macro(guide_sort)
    set(script_line "^#[ \t]*[^ \t]*\\.test")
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
                if(next LESS_EQUAL fences AND fence_${next}_first MATCHES "${script_line}")   # it was meant to be that
                    set(fence ${next})
                endif()
            else()
                if(NOT fence_${next}_text MATCHES "\n[ \t]*expect ")
                    guide_error(${fence_${next}_line} "the script of ${program} checks nothing: it needs a line with expect")
                endif()
                set(script_${program} "${fence_${next}_text}")
                set(script_${program}_line ${fence_${next}_line})
                set(fence ${next})
            endif()
        elseif(first MATCHES "^/\\* *[^ ]*\\.[cC]( |\\*|:|$)")
            guide_error(${at} "the name of a program has only the letters a to z and _, and its line is /* name.c */")
        elseif(first MATCHES "^# ([a-z_]+)\\.test *$")
            guide_error(${at} "a script without its program: the fence before it must begin with /* ${CMAKE_MATCH_1}.c */")
        elseif(first MATCHES "${script_line}")
            guide_error(${at} "a script without its program: its first line is # name.test, and the fence before it begins with /* name.c */")
        elseif(fence_${fence}_word STREQUAL "c")
            if(first STREQUAL "/* wrong */")
            elseif(fence_${fence}_text MATCHES "(^|[^A-Za-z0-9_])(int|void)[ \t\n]+main[ \t\n]*\\(")
                guide_error(${at} "this is a whole program, so its first line must be /* name.c */")
            else()
                math(EXPR pieces "${pieces} + 1")
                set(piece_${pieces} ${fence})
            endif()
        elseif(fence_${fence}_word MATCHES "^(text)?$")
            guide_looks_like_c("${fence_${fence}_text}" is_c)
            if(is_c)
                guide_error(${at} "this looks like C, which is only checked in a fence that begins with ```c")
            endif()
        endif()
    endwhile()
endmacro()

# How the pages are compiled: with Bare's own warnings as errors, but for -Wpedantic.
if(MSVC)
    set(guide_strict ${BARE_STRICT} /utf-8)
else()
    set(guide_strict ${BARE_STRICT} -Wno-pedantic)
endif()

# A test that builds a target that must not build. In this folder, so one after the other.
function(guide_test_build target)
    set_target_properties(${target} PROPERTIES EXCLUDE_FROM_ALL ON)
    add_test(NAME ${target} COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR} --config $<CONFIG> --target ${target})
    set_tests_properties(${target} PROPERTIES RESOURCE_LOCK build ENVIRONMENT "LC_ALL=C" TIMEOUT 300)
endfunction()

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
    target_compile_options(guide_${program} PRIVATE ${guide_strict} ${strict})
    if(broken)
        guide_test_build(guide_${program})
        return()
    endif()

    # The script has the page's name, and as many empty lines before it as the page has lines.
    get_filename_component(script "${file}" NAME)
    string(REPEAT "\n" ${script_${program}_line} above)
    guide_write("${dir}/${script}" "${above}${script_${program}}")
    add_test(NAME guide_${program} COMMAND ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DAPP=$<TARGET_FILE:guide_${program}>
             "-DSCRIPT=${dir}/${script}" "-DWORK=${dir}/run" -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guide_run.cmake)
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
            string(APPEND all "void guide_piece_${slug}_${line}(void);\nvoid guide_piece_${slug}_${line}(void) {\n#include \"piece.h\"\n    while (bare_frame()) {\n${text}    }\n}\n")
        endif()
    endwhile()
    guide_write("${CMAKE_CURRENT_BINARY_DIR}/guide/pieces/${slug}.c" "${all}")
    set(target guide_pieces)
    if(broken)
        set(target guide_broken_pieces)
    endif()
    if(NOT TARGET ${target})
        add_library(${target} OBJECT)
        target_link_libraries(${target} PRIVATE bare)
        target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guide)
        target_compile_definitions(${target} PRIVATE BARE__GNU_FORMATS)   # as bare_add_app
        # A piece doesn't show all: what it leaves unused, or declares again, is no mistake.
        if(MSVC)
            target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
            target_compile_options(${target} PRIVATE ${guide_strict} /wd4100 /wd4101 /wd4189 /wd4210 /wd4456 /wd4457 /wd4459 /wd4505 /wd4702)
        else()
            target_compile_options(${target} PRIVATE ${guide_strict} -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-parameter
                                                        -Wno-unused-function -Wno-unused-local-typedefs)
        endif()
        if(broken)
            guide_test_build(${target})
        endif()
    endif()
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/guide/pieces/${slug}.c")
endfunction()

# A page that ctest holds to its word. The file is relative to the repository. It may have so many lines and bytes; 0: any number.
# BROKEN: its programs and pieces must not build. The tests guide_NAME and guide_broken_pieces only build them.
function(bare_check_page page lines bytes)
    set(broken OFF)
    if("BROKEN" IN_LIST ARGN)
        set(broken ON)
    endif()
    set(file "${PROJECT_SOURCE_DIR}/${page}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    guide_walk("${file}" "${page}")
    guide_sort()
    get_filename_component(slug "${page}" NAME_WE)
    string(REGEX REPLACE "[^A-Za-z0-9]+" "_" slug "${slug}")
    foreach(program IN LISTS programs)
        if(program MATCHES "^(pieces|broken_pieces|extracts_exactly|runs_in_an_empty_folder|text_.*|page_.*)$")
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
