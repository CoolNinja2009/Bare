foreach(name arena id emit layout input gpu shared scene anim text scroll style edit doc widgets a11y noise denoise)
    add_executable(test_${name} test_${name}.c)
    target_link_libraries(test_${name} PRIVATE bare_core)
    target_include_directories(test_${name} PRIVATE ${PROJECT_SOURCE_DIR}/src/core)
    target_compile_options(test_${name} PRIVATE ${BARE_WARNINGS})
    add_test(NAME ${name} COMMAND test_${name})
endforeach()
target_compile_definitions(test_text PRIVATE BARE_TEST_ASSETS="${PROJECT_SOURCE_DIR}/examples/assets/")

# The backend's DXBC edits are plain C, tested on the shader blobs FXC made.
add_executable(test_dxbc test_dxbc.c ${PROJECT_SOURCE_DIR}/src/backend/dxbc.c)
target_include_directories(test_dxbc PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/shaders/generated)
target_compile_options(test_dxbc PRIVATE ${BARE_WARNINGS})
add_test(NAME dxbc COMMAND test_dxbc)

# What a test sees: the core's list of elements, and the test tool's targets and lines.
set(script ${PROJECT_SOURCE_DIR}/src/test/script.c ${PROJECT_SOURCE_DIR}/src/test/command.c
    ${PROJECT_SOURCE_DIR}/src/test/element.c ${PROJECT_SOURCE_DIR}/src/test/expect.c
    ${PROJECT_SOURCE_DIR}/src/test/read.c ${PROJECT_SOURCE_DIR}/src/test/suggest.c
    ${PROJECT_SOURCE_DIR}/src/test/words.c)
add_executable(test_inspect test_inspect.c ${PROJECT_SOURCE_DIR}/src/test/target.c ${script})
target_link_libraries(test_inspect PRIVATE bare_core)
target_include_directories(test_inspect PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/src/core)
target_compile_options(test_inspect PRIVATE ${BARE_WARNINGS})
add_test(NAME inspect COMMAND test_inspect)

# The language of the tests. Without the library on purpose: the tool has to read a script without it.
foreach(t script suggest)
    add_executable(test_${t} test_${t}.c ${script})
    target_include_directories(test_${t} PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/include)
    target_compile_options(test_${t} PRIVATE ${BARE_WARNINGS})
    if(UNIX)
        target_link_libraries(test_${t} PRIVATE m)
    endif()
endforeach()
add_test(NAME script COMMAND test_script)
add_test(NAME script_suggest COMMAND test_suggest)

# The Beater's snapshot file (instant start), plain C.
add_executable(test_beater test_beater.c ${PROJECT_SOURCE_DIR}/src/beater.c)
target_include_directories(test_beater PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_beater PRIVATE ${BARE_WARNINGS})
if(MSVC)
    target_compile_definitions(test_beater PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME beater COMMAND test_beater)

# The EXIF orientation of photos (bare_picture), plain C.
add_executable(test_orient test_orient.c)
target_include_directories(test_orient PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_orient PRIVATE ${BARE_WARNINGS})
add_test(NAME orient COMMAND test_orient)

# BARE_RECORD's video encoder (Media Foundation on Windows), without a window or GPU.
add_executable(test_record test_record.c ${PROJECT_SOURCE_DIR}/src/backend/record_win32.c)
target_include_directories(test_record PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_record PRIVATE ${BARE_WARNINGS})
if(MSVC)
    target_compile_definitions(test_record PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
    target_link_libraries(test_record PRIVATE mfplat mfreadwrite mfuuid ole32)
endif()
add_test(NAME record COMMAND test_record)

# The system's decoders behind bare_sound_load and bare_video_load, on files written here (no window or GPU).
add_executable(test_media test_media.c ${PROJECT_SOURCE_DIR}/src/backend/media_win32.c
               ${PROJECT_SOURCE_DIR}/src/backend/record_win32.c)
target_include_directories(test_media PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_media PRIVATE ${BARE_WARNINGS})
if(MSVC)
    target_compile_definitions(test_media PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
    target_link_libraries(test_media PRIVATE d3d11 dxgi dxguid windowscodecs mfplat mfreadwrite mfuuid ole32 uuid shell32)
else()
    target_link_libraries(test_media PRIVATE m)
endif()
add_test(NAME media COMMAND test_media)

# bare_sound_loop / bare_sound_volume on SDL's dummy audio driver (nothing is heard).
add_executable(test_sound test_sound.c)
target_link_libraries(test_sound PRIVATE bare ${BARE_SDL3_TARGET})
target_compile_options(test_sound PRIVATE ${BARE_WARNINGS})
add_test(NAME sound COMMAND test_sound)

# Binding names for Diligent (bare_rt), on the SPIR-V Bare ships.
add_executable(test_spirv test_spirv.c ${PROJECT_SOURCE_DIR}/src/backend/spirv_names.c)
target_include_directories(test_spirv PRIVATE ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/shaders/generated)
target_compile_options(test_spirv PRIVATE ${BARE_WARNINGS})
if(MSVC)
    target_compile_definitions(test_spirv PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
# A ray-query shader (Vulkan-only SPIR-V) and one with every kind of compute
# binding, through bare_add_shaders; the header is committed.
bare_add_shaders(test_spirv OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/generated/probe_shaders.h
                 SOURCES shaders/rt_probe.glsl shaders/compute_probe.glsl)
add_test(NAME spirv COMMAND test_spirv)

# The CPU renderer of the first frames, without a window or GPU.
add_executable(test_soft test_soft.c ${PROJECT_SOURCE_DIR}/src/backend/sdl3/soft.c)
target_include_directories(test_soft PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(test_soft PRIVATE ${BARE_SDL3_TARGET})
target_compile_options(test_soft PRIVATE ${BARE_WARNINGS})
add_test(NAME soft COMMAND test_soft)

# A whole app on the headless platform (BARE_TEST). It makes no window; the dummy driver makes sure of that if it ever tried.
add_executable(test_headless test_headless.c)
target_link_libraries(test_headless PRIVATE bare)
target_include_directories(test_headless PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_headless PRIVATE ${BARE_WARNINGS})
add_test(NAME headless COMMAND test_headless)
set_tests_properties(headless PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)

# Where anchored windows go (src/place.c), plain C.
add_executable(test_place test_place.c ${PROJECT_SOURCE_DIR}/src/place.c)
target_include_directories(test_place PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_compile_options(test_place PRIVATE ${BARE_WARNINGS})
if(UNIX)
    target_link_libraries(test_place PRIVATE m)
endif()
add_test(NAME place COMMAND test_place)

# The bare tool on small apps of its own (tests/apps). They go beside the tests, not into bin, which CI packs. The dummy driver is
# there in case an app ever got past BARE_TEST.
if(TARGET bare_cli)
    foreach(name plain crash hang early noisy launch)
        add_executable(app_${name} apps/${name}.c)
        set_target_properties(app_${name} PROPERTIES OUTPUT_NAME ${name} RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
        target_link_libraries(app_${name} PRIVATE bare)
        target_compile_options(app_${name} PRIVATE ${BARE_WARNINGS})
        if(MSVC)
            target_compile_definitions(app_${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
    endforeach()

    add_executable(test_report test_report.c ${PROJECT_SOURCE_DIR}/tools/bare/report.c)
    target_compile_options(test_report PRIVATE ${BARE_WARNINGS})
    if(MSVC)
        target_compile_definitions(test_report PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME report COMMAND test_report)

    # cli_test(NAME EXIT [cli.cmake's variables as KEY=value...])
    function(cli_test name exit)
        set(set)
        foreach(pair IN LISTS ARGN)
            string(REPLACE ";" "\\;" pair "${pair}")
            list(APPEND set "-D${pair}")
        endforeach()
        add_test(NAME cli_${name} COMMAND ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DEXIT=${exit}
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli/${name} ${set} -P ${CMAKE_CURRENT_SOURCE_DIR}/cli.cmake)
        set_tests_properties(cli_${name} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
    endfunction()
    set(plain APP=$<TARGET_FILE:app_plain>)
    set(crash APP=$<TARGET_FILE:app_crash>)
    set(hang APP=$<TARGET_FILE:app_hang>)
    set(early APP=$<TARGET_FILE:app_early>)

    cli_test(plain 0 ${plain} MATCH=passed "NOT_MATCH=note the app")
    cli_test(crash 2 ${crash} MATCH=crashed NOT_MATCH=passed)
    cli_test(abort 2 ${crash} "ARGS=--\;abort" "MATCH=crashed\;[Aa]bort")
    cli_test(crash_at_end 2 ${crash} "ARGS=--\;late" "MATCH=crashed\;while closing\;the last words" NOT_MATCH=passed)
    cli_test(hang 2 ${hang} "ARGS=--timeout\;2" "MATCH=timed out")
    cli_test(hang_before_a_window 2 ${hang} "ARGS=--timeout\;2\;--\;before" "MATCH=timed out.*before it opened a window")
    cli_test(hang_with_a_child 2 ${hang} "ARGS=--timeout\;2\;--\;child" STILL=dots "MATCH=timed out")
    cli_test(hang_after_the_end 0 ${hang} "ARGS=--\;after" "MATCH=passed\;note.*didn't end")
    set(launch $<TARGET_FILE:app_launch>)
    cli_test(interrupted 2 ${hang} "LAUNCH=${launch}\;interrupt" "ARGS=--\;child" STILL=dots MATCH=interrupted)
    if(WIN32)
        cli_test(console_closed 2 ${hang} "LAUNCH=${launch}\;close" "ARGS=--\;child" STILL=dots)
        cli_test(exit_code_3_without_a_window 2 ${early} "ARGS=--\;exit\;3" "MATCH=crashed\;abort.*returns 3")
    else()
        cli_test(ignored_children 2 ${crash} "LAUNCH=${launch}\;ignore" "ARGS=--\;late" "MATCH=crashed\;while closing")
        cli_test(ignored_children_plain 0 ${plain} "LAUNCH=${launch}\;ignore" MATCH=passed)
    endif()
    cli_test(early 1 ${early} "MATCH=before it opened a window" NOT_MATCH=passed)
    cli_test(ends_halfway 1 ${early} "ARGS=--\;frame" "MATCH=before the script was done")
    cli_test(exit_code 0 ${early} "ARGS=--\;code\;7" "MATCH=passed\;note.*exit code 7")
    cli_test(exit_code_3 0 ${early} "ARGS=--\;code\;3" "MATCH=passed\;note.*exit code 3")   # Windows' abort() can end with 3 too
    cli_test(exit_code_3_halfway 1 ${early} "ARGS=--\;frame\;3" "MATCH=before the script was done.*exit code 3")
    cli_test(arguments 1 ${early} TRICKY=ON)
    cli_test(noisy 2 APP=$<TARGET_FILE:app_noisy> "MATCH=crashed\;line 099999\;done" "NOT_MATCH=passed\;the first line\;line 099900")
    cli_test(path 0 ${plain} "COPY=täst app" MATCH=passed)
    cli_test(missing 2 APP=no/such/app MATCH=no/such/app)
    cli_test(not_a_program 2 APP=${CMAKE_CURRENT_SOURCE_DIR}/cli.cmake "MATCH=can't run")
    cli_test(help 0 ARGS=help "MATCH=bare test APP")
    cli_test(unknown_word 2 ARGS=dance "MATCH=bare test APP")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/empty.test "\n")
    cli_test(script_file 0 "ARGS=test\;$<TARGET_FILE:app_plain>\;${CMAKE_CURRENT_BINARY_DIR}/empty.test" MATCH=passed)
    cli_test(script_not_yet 2 "ARGS=test\;$<TARGET_FILE:app_plain>\;-c\;click x" "MATCH=not supported yet")
endif()
