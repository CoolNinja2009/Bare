foreach(name arena id emit layout input gpu shared scene anim text scroll style edit doc widgets a11y noise denoise handy)
    add_executable(test_${name} test_${name}.c)
    target_link_libraries(test_${name} PRIVATE bare_core)
    target_include_directories(test_${name} PRIVATE ${PROJECT_SOURCE_DIR}/src/core)
    target_compile_options(test_${name} PRIVATE ${BARE_WARNINGS})
    add_test(NAME ${name} COMMAND test_${name})
endforeach()
if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(test_handy PRIVATE Threads::Threads)
endif()
if(MSVC)
    target_compile_definitions(test_handy PRIVATE _CRT_SECURE_NO_WARNINGS)   # freopen, fopen
endif()
# An app outside C11 mode (a Visual Studio project without /std:c11) has bare.h too, without _Generic.
add_executable(test_old_c test_old_c.c)
target_link_libraries(test_old_c PRIVATE bare_core)
target_compile_options(test_old_c PRIVATE ${BARE_WARNINGS})
set_target_properties(test_old_c PROPERTIES C_STANDARD 99)
add_test(NAME old_c COMMAND test_old_c)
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
add_executable(test_inspect test_inspect.c ${PROJECT_SOURCE_DIR}/src/test/target.c ${PROJECT_SOURCE_DIR}/src/test/sight.c ${script})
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
if(BARE_TESTABLE)
add_executable(test_headless test_headless.c)
target_link_libraries(test_headless PRIVATE bare ${BARE_SDL3_TARGET})
target_include_directories(test_headless PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_options(test_headless PRIVATE ${BARE_WARNINGS})
add_test(NAME headless COMMAND test_headless)
set_tests_properties(headless PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
else()
    # Nothing in the library knows the variable, so it can't do anything. No app is started: it would open a window.
    add_test(NAME not_testable COMMAND ${CMAKE_COMMAND} -DLIB=$<TARGET_FILE:bare> -P ${CMAKE_CURRENT_SOURCE_DIR}/untestable.cmake)
endif()

# What SDL's events become. The dummy driver has no desktop: the window is only memory.
if(BARE_SDL3_TARGET)
    add_executable(test_sdl3 test_sdl3.c)
    target_link_libraries(test_sdl3 PRIVATE bare ${BARE_SDL3_TARGET})
    target_include_directories(test_sdl3 PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_options(test_sdl3 PRIVATE ${BARE_WARNINGS})
    add_test(NAME sdl3 COMMAND test_sdl3)
    set_tests_properties(sdl3 PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
endif()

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
if(TARGET bare_cli AND BARE_TESTABLE)
    set(apps plain crash hang early noisy launch form tricky lively loader mistake reload hints why seen rows desk home shaders)
    if(WIN32)
        list(APPEND apps rude)
    endif()
    foreach(name IN LISTS apps)
        add_executable(app_${name} apps/${name}.c)
        set_target_properties(app_${name} PROPERTIES OUTPUT_NAME ${name} RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
        target_link_libraries(app_${name} PRIVATE bare)
        target_compile_options(app_${name} PRIVATE ${BARE_WARNINGS})
        if(MSVC)
            target_compile_definitions(app_${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
    endforeach()

    target_compile_definitions(app_reload PRIVATE BARE_TEST_ROOT="${PROJECT_SOURCE_DIR}" BARE_TEST_FONT="Inter-Bold.ttf")

    # An app with bare_rt. Every file of the library is linked in, so nothing that one of them needs can be missing.
    add_executable(app_rt apps/plain.c)
    set_target_properties(app_rt PROPERTIES OUTPUT_NAME rt RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
    target_link_libraries(app_rt PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,bare_rt_links>")
    target_compile_options(app_rt PRIVATE ${BARE_WARNINGS})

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
    cli_test(ends_halfway 1 ${early} "ARGS=--\;frame" "MATCH=after the last command")
    cli_test(exit_code 0 ${early} "ARGS=--\;code\;7" "MATCH=passed\;note.*exit code 7")
    cli_test(exit_code_3 0 ${early} "ARGS=--\;code\;3" "MATCH=passed\;note.*exit code 3")   # Windows' abort() can end with 3 too
    cli_test(exit_code_3_halfway 1 ${early} "ARGS=--\;frame\;3" "MATCH=after the last command.*exit code 3")
    cli_test(arguments 1 ${early} TRICKY=ON)
    cli_test(noisy 2 APP=$<TARGET_FILE:app_noisy> "MATCH=crashed\;line 099999\;done" "NOT_MATCH=passed\;the first line\;line 099900")
    cli_test(path 0 ${plain} "COPY=täst app" MATCH=passed)
    cli_test(missing 2 APP=no/such/app MATCH=no/such/app)
    cli_test(not_a_program 2 APP=${CMAKE_CURRENT_SOURCE_DIR}/cli.cmake "MATCH=can't run")
    set(no_rt "^bare: bare test doesn't work with bare_rt yet\n$")
    cli_test(rt 2 APP=$<TARGET_FILE:app_rt> "MATCH=${no_rt}")
    cli_test(rt_tree 2 APP=$<TARGET_FILE:app_rt> WORD=tree "MATCH=${no_rt}")
    cli_test(rt_time 2 APP=$<TARGET_FILE:app_rt> WORD=time "ARGS=--runs\;1" "MATCH=not measured: bare test doesn't work with bare_rt yet" "NOT_MATCH=[0-9] ms")
    add_test(NAME test_without_the_tool COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:app_plain> -P ${CMAKE_CURRENT_SOURCE_DIR}/alone.cmake)
    set_tests_properties(test_without_the_tool PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
    # What takes pictures and videos of an app in a window would end it in the middle of a test.
    set(left_out "note BARE_[A-Z_]+ of the environment is left out[^\n]*shot")
    foreach(what "BARE_CAPTURE=a.bmp" "BARE_RECORD=a.mp4" "BARE_EVENTS=1:move:5:5")
        string(REGEX MATCH "^[A-Z_]+" name "${what}")
        cli_test(without_${name} 0 ${plain} "ENVIRONMENT=${what}" "DO=wait 3\; wait 3" "MATCH=^passed\;${left_out}\;${name}" "NOT_MATCH=note.*note")
    endforeach()
    cli_test(tree_without_BARE_CAPTURE 0 ${plain} WORD=tree "ENVIRONMENT=BARE_CAPTURE=a.bmp" "DO=wait 3" "MATCH=${left_out}" "NOT_MATCH=note.*note")
    cli_test(time_without_BARE_CAPTURE 0 ${plain} WORD=time "ENVIRONMENT=BARE_CAPTURE=a.bmp" "ARGS=--cpu\;--runs\;2" "MATCH=first finished frame\;${left_out}" "NOT_MATCH=note.*note")
    cli_test(help 0 ARGS=help "MATCH=bare test APP")
    cli_test(unknown_word 2 ARGS=dance "MATCH=bare test APP")

    # Scripts: what the tool refuses before it starts the app. `never` isn't an app, so starting it would say something else.
    set(never APP=no/such/app)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/empty.test "\n# nothing yet\n")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/wrong.test "click #a\n\nclik #b\n")
    cli_test(script_empty 2 ${never} SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/empty.test "MATCH=empty.test: no commands")
    cli_test(script_wrong 2 ${never} SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/wrong.test "MATCH=wrong.test:3: unknown command")
    cli_test(script_missing 2 ${never} SCRIPT=no/such.test "MATCH=can't read the script no/such.test")
    cli_test(commands_wrong 2 ${never} "DO=click #a # b\; c" "MATCH=^-c: a comment")
    cli_test(commands_none 2 ${never} "DO=# nothing" "MATCH=-c: no commands")
    foreach(size 0x100 100 100x 100x99999 -5x5 100x100x1 1e2x100)
        cli_test(size_${size} 2 ${never} "ARGS=--size\;${size}" "MATCH=--size needs")
    endforeach()
    foreach(scale 0 -1 nan 100 1.5x)
        cli_test(scale_${scale} 2 ${never} "ARGS=--scale\;${scale}" "MATCH=--scale needs")
    endforeach()
    cli_test(size_and_scale_too_large 2 ${never} "ARGS=--size\;3000x1000\;--scale\;2" "MATCH=3840x2160")

    # A file that is loaded in every frame is a mistake, whichever call loads it; before the loop it is none.
    set(reload APP=$<TARGET_FILE:app_reload>)
    set(again "again in every frame: load it once, before the loop")
    set(reload_image "bare_image_load loads .*avatar.png. ${again}")
    set(reload_font "bare_font_load loads .*Inter-Bold.ttf. ${again}")
    set(reload_doc "bare_doc_load loads .*reload.c. ${again}")
    set(reload_sound "bare_sound_load loads .no/such.wav. ${again}")
    foreach(what image font doc sound)
        cli_test(reload_${what} 1 ${reload} "ARGS=--\;${what}" "DO=wait 1\; wait 1" "MATCH=mistake in the app: ${reload_${what}}" NOT_MATCH=passed)
    endforeach()
    cli_test(reload_once 0 ${reload} "ARGS=--\;once" "DO=wait 1\; wait 1" MATCH=passed "NOT_MATCH=in every frame")

    # A check that waited in vain right after wait, in an app that slept all that time, says how an app wakes up.
    set(hint "\n  hint     nothing asked for a frame while the script waited: an app sleeps until there is input. bare_every.1. or bare_wake_in.1. wakes it, and bare_time.. is its clock, not time..\n")
    set(sleeper APP=$<TARGET_FILE:app_form>)
    cli_test(sleep_hint 1 ${sleeper} "DO=wait 3\; expect text \"Never\"" "MATCH=no element matches.*${hint}")
    cli_test(sleep_hint_value 1 ${sleeper} "DO=wait 3\; expect slider \"Volume\" value \"60\"" "MATCH=found    slider.*${hint}")
    cli_test(sleep_hint_contains 1 ${sleeper} "DO=wait 3\; expect slider \"Volume\" contains \"60\"" "MATCH=found    slider.*${hint}")
    cli_test(sleep_hint_too_few 1 ${sleeper} "DO=wait 3\; expect button \"Delete\" count 4" "MATCH=3 elements match.*${hint}")
    cli_test(sleep_hint_not_for_too_many 1 ${sleeper} "DO=wait 3\; expect button \"Delete\" count 2" "MATCH=3 elements match" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_without_wait 1 ${sleeper} "DO=expect text \"Never\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_wait_not_last 1 ${sleeper} "DO=wait 3\; hover #plus\; expect text \"Never\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_awake 1 ${sleeper} "DO=click button \"Later\"\; wait 3\; expect text \"Never\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_drawing 1 APP=$<TARGET_FILE:app_tricky> "ARGS=--\;endless" "DO=wait 3\; expect text \"Never\"" SAW= "MATCH=no element matches" "NOT_MATCH=  hint     ")
    # A frame that the app asks for only during the wait counts too.
    foreach(how wake_in every)
        cli_test(sleep_hint_late_${how} 1 APP=$<TARGET_FILE:app_tricky> "ARGS=--\;late-${how}" "DO=wait 3\; expect text \"Never\"" SAW=
            "MATCH=no element matches" "NOT_MATCH=  hint     ")
    endforeach()
    cli_test(sleep_hint_woken 1 APP=$<TARGET_FILE:app_loader> "ARGS=--\;after-wait" "DO=wait 3\; expect text \"Never\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    # What says that the script is wrong.
    cli_test(sleep_hint_not_for_a_wrong_role 1 ${sleeper} "DO=wait 3\; expect text \"Plus\"" "MATCH=the text in a control is its name" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_not_for_elsewhere 1 ${sleeper} "DO=wait 3\; expect text \"Todo 0\" in #rows" "MATCH=only elsewhere" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_not_for_a_wrong_in 1 ${sleeper} "DO=wait 3\; expect text \"Never\" in #nowhere" "MATCH=what follows in" "NOT_MATCH=  hint     ")
    # What no frame would change.
    cli_test(sleep_hint_not_for_states 1 ${sleeper} "DO=wait 3\; expect checkbox \"News\" selected" "MATCH=it isn't selected" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_not_for_gone 1 ${sleeper} "DO=wait 3\; expect button \"Plus\" gone" "MATCH=it is still there" "NOT_MATCH=  hint     ")
    cli_test(sleep_hint_not_for_two 1 ${sleeper} "DO=wait 3\; expect button \"Delete\"" "MATCH=3 elements match" "NOT_MATCH=  hint     ")

    # A control that got no room: said in bare tree, and in a failure that has to do with it.
    set(hints APP=$<TARGET_FILE:app_hints>)
    # The line of the source that says bare_row. One that goes over several lines gets the compiler's choice of them.
    set(no_room "needs a row with a .width too .hints.c:14.")
    set(note_room "needs a row with a .width too .hints.c:(18|19).")
    set(slider_hint "\n  hint     slider \"Volume\" is only 18 wide, so it can't be moved: its .width = BARE_GROW ${no_room}\n")
    set(slider_mark "slider \"Volume\"[^\n]*! only 18 wide, can't be moved: .width = BARE_GROW ${no_room}")
    set(input_mark "edit \"Note\"[^\n]*! only 24 wide while empty: .width = BARE_GROW ${note_room}")
    cli_test(cramped_tree 0 ${hints} "ARGS=--\;cramped" WORD=tree "DO=wait 0" "MATCH=${slider_mark}\;${input_mark}")
    cli_test(cramped_tree_all 0 ${hints} WORD=tree "ARGS=--all\;--\;cramped" "DO=wait 0" "MATCH=${slider_mark}\;${input_mark}")
    cli_test(cramped_clicked 1 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; expect text \"Volume 60\"" "MATCH=no element matches.*${slider_hint}"
        "NOT_MATCH=  hint     .*  hint     ")
    cli_test(cramped_dragged 1 ${hints} "ARGS=--\;cramped" "DO=drag slider \"Volume\" by 50 0\; expect text \"Volume 80\"" "MATCH=${slider_hint}")
    cli_test(cramped_input 1 ${hints} "ARGS=--\;cramped" "DO=click edit \"Note\"\; expect text \"never\""
        "MATCH=hint     edit \"Note\" is only 24 wide while it is empty: its .width = BARE_GROW ${note_room}")
    # It has grown with its text, so it isn't certain any more.
    cli_test(cramped_input_typed 1 ${hints} "ARGS=--\;cramped" "DO=type \"hi\" in edit \"Note\"\; expect text \"never\"" "NOT_MATCH=  hint     ")
    cli_test(cramped_is_the_target 1 ${hints} "ARGS=--\;cramped" "DO=expect slider \"Volume\" value \"60\"" "MATCH=${slider_hint}")
    cli_test(cramped_not_used 1 ${hints} "ARGS=--\;cramped" "DO=click button \"Mute\"\; expect text \"never\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(cramped_used_before 1 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; click button \"never\"" "MATCH=${slider_hint}")
    cli_test(cramped_passes 0 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; expect text \"Playing\"" MATCH=passed "NOT_MATCH=  hint     \;only")
    cli_test(cramped_tree_roomy 0 ${hints} "ARGS=--\;roomy" WORD=tree "DO=wait 0"
        "MATCH=slider \"Tiny\"[^\n]*! only 10 wide, can't be moved\n\;slider \"Column\"[^\n]*! only 18 wide[^\n]*needs a column with a .width too"
        "NOT_MATCH=(Balance|Wide|Hinted|Tall)\"[^\n]*only\;box[^\n]*only")
    cli_test(cramped_for_its_size 1 ${hints} "ARGS=--\;roomy" "DO=click slider \"Tiny\"\; expect text \"never\""
        "MATCH=hint     slider \"Tiny\" is only 10 wide, so it can't be moved\n" NOT_MATCH=BARE_GROW)

    # A key that the script pressed, the app asked for, and a focused element took.
    set(field "type \"37\" in edit \"Celsius\"")
    set(want "expect text \"converted\"")
    set(asked "\n  hint     the app asked for the")
    cli_test(key_enter_in_a_field 1 ${hints} "ARGS=--\;enter" "DO=${field}\; key enter\; ${want}"
        "MATCH=${asked} Enter key, but edit \"Celsius\" took it. Use .submitted of that bare_input, and call it only once in a frame: bool enter = " "NOT_MATCH=  hint     .*  hint     ")
    cli_test(key_letter_in_a_field 1 ${hints} "ARGS=--\;letter" "DO=${field}\; key s\; ${want}"
        "MATCH=${asked} S key, but edit \"Celsius\" had the focus and took it. A field keeps the keys it types with: use another key or a button\n" NOT_MATCH=bare_focus)
    cli_test(key_escape_after_a_click 1 ${hints} "ARGS=--\;escape" "DO=click button \"Delete all\"\; key escape\; expect text \"closed\""
        "MATCH=${asked} Escape key, but button \"Delete all\" had the focus and took it: call bare_focus.0. after the click\n")
    cli_test(key_still_there_after_a_wait 1 ${hints} "ARGS=--\;enter" "DO=${field}\; key enter\; wait 1\; ${want}" "MATCH=${asked} Enter key")
    # When not all of it is true.
    cli_test(key_not_asked 1 ${hints} "ARGS=--\;submitted" "DO=${field}\; key escape\; ${want}" "NOT_MATCH=  hint     ")
    cli_test(key_not_taken 1 ${hints} "ARGS=--\;enter" "DO=key enter\; expect text \"never\"" "NOT_MATCH=  hint     ")
    cli_test(key_not_taken_by_a_button 1 ${hints} "ARGS=--\;enter" "DO=click button \"Delete all\"\; key enter\; expect text \"never\"" "NOT_MATCH=  hint     ")
    cli_test(key_answered_another_way 1 ${hints} "ARGS=--\;both" "DO=${field}\; key enter\; expect text \"never\"" "NOT_MATCH=  hint     ")
    cli_test(key_another_key 1 ${hints} "ARGS=--\;escape" "DO=${field}\; key enter\; ${want}" "MATCH=no element matches.*\n  hint     edit \"Celsius\" took Enter [(].submitted was true[)]" "NOT_MATCH=the app asked")
    cli_test(key_a_click_since 1 ${hints} "ARGS=--\;enter" "DO=${field}\; key enter\; click button \"Delete all\"\; ${want}" "NOT_MATCH=  hint     ")
    cli_test(key_not_for_a_click 1 ${hints} "ARGS=--\;enter" "DO=${field}\; key enter\; window \"never\"" "NOT_MATCH=  hint     ")
    # Bare's own widgets ask for keys too, and that is not the app.
    cli_test(key_a_widget_asked 1 ${hints} "ARGS=--\;enter" "DO=hover slider \"Level\"\; click edit \"Celsius\"\; hover slider \"Level\"\; key left\; ${want}"
        "NOT_MATCH=  hint     ")
    cli_test(key_passes 0 ${hints} "ARGS=--\;submitted" "DO=${field}\; key enter\; ${want}" MATCH=passed "NOT_MATCH=  hint     ")

    # What has nothing to do with the failure.
    set(no_hint "NOT_MATCH=  hint     ")
    cli_test(cramped_not_for_gone 1 ${hints} "ARGS=--\;cramped" "DO=expect slider \"Volume\" gone" "MATCH=it is still there" "${no_hint}")
    cli_test(cramped_not_for_absent 1 ${hints} "ARGS=--\;cramped" "DO=expect slider \"Volume\" absent" "MATCH=it is there" "${no_hint}")
    cli_test(cramped_not_for_a_complaint 1 ${hints} "ARGS=--\;broken" "DO=click slider \"Volume\"\; click button \"Break\"\; expect text \"never\""
        "MATCH=duplicate element id" "${no_hint}")
    cli_test(cramped_not_for_an_answer 1 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; answer-dialog \"a.txt\"" "MATCH=dialog" "${no_hint}")
    cli_test(key_passed_since 1 ${hints} "ARGS=--\;either" "DO=${field}\; key enter\; ${want}\; expect text \"never\"" "${no_hint}")
    cli_test(key_tab 1 ${hints} "ARGS=--\;tab" "DO=click button \"Convert\"\; key tab\; expect text \"never\"" "${no_hint}")
    cli_test(key_enter_in_lines 1 ${hints} "ARGS=--\;enter" "DO=type \"a\" in edit \"Note\"\; key enter\; ${want}"
        "MATCH=${asked} Enter key, but edit \"Note\" had the focus and took it. A field keeps the keys it types with: use another key or a button\n"
        NOT_MATCH=bare_focus)
    cli_test(key_read_only 1 ${hints} "ARGS=--\;readonly" "DO=click edit \"Celsius\"\; key enter\; ${want}"
        "MATCH=${asked} Enter key, but edit \"Celsius\" took it. Use .submitted of that bare_input, and call it only once in a frame: bool enter = ")
    cli_test(key_comma 1 ${hints} "ARGS=--\;comma" "DO=${field}\; key comma\; ${want}" "MATCH=${asked} comma key, but edit")
    cli_test(key_find_bar 1 ${hints} "ARGS=--\;editor" "DO=click edit\; key shortcut+f\; key enter\; expect text \"never\""
        "MATCH=${asked} Enter key, but edit[^\n]*A field keeps the keys" NOT_MATCH=submitted)

    # Two reasons, and one line: the one that is nearer to the failure.
    cli_test(one_key_before_cramped 1 ${hints} "ARGS=--\;cramped-key" "DO=click slider \"Volume\"\; click edit \"Name\"\; key s\; expect text \"Saved\"" "MATCH=${asked} S key, but edit \"Name\"" "NOT_MATCH=  hint     .*  hint     ")
    cli_test(one_cramped_before_slept 1 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; wait 2\; expect text \"Volume: 70\"" "MATCH=${slider_hint}" "NOT_MATCH=  hint     .*  hint     ")
    cli_test(one_target_before_slept 1 ${hints} "ARGS=--\;cramped" "DO=wait 2\; expect slider \"Volume\" value \"70\"" "MATCH=${slider_hint}" "NOT_MATCH=  hint     .*  hint     ")
    cli_test(one_slept_before_an_older_one 1 ${hints} "ARGS=--\;cramped" "DO=click slider \"Volume\"\; click button \"Mute\"\; wait 2\; expect text \"never\"" "MATCH=\n  hint     nothing asked for a frame" "NOT_MATCH=  hint     .*  hint     ")
    cli_test(one_key_before_slept 1 ${hints} "ARGS=--\;cramped-key" "DO=click edit \"Name\"\; key s\; wait 2\; expect text \"Saved\"" "MATCH=${asked} S key" "NOT_MATCH=  hint     .*  hint     ")
    # Enter was lost, and more was typed behind what it should have sent. Once something else was done, that may be the reason as well,
    # so nothing is said; nor that only the numbers differ, which would lead away from the key.
    cli_test(kept 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; expect text \"2 plants\"" "MATCH=${asked} Enter key, but edit \"Plant\" took it. Use .submitted of that bare_input, and call it only once in a frame: bool enter = " "NOT_MATCH=  hint     .*  hint     ")
    cli_test(kept_by_name 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\" in edit \"Plant\"\; wait 1\; expect text \"2 plants\"" "MATCH=${asked} Enter key, but edit \"Plant\" took it. Use .submitted of that bare_input, and call it only once in a frame: bool enter = " "NOT_MATCH=  hint     .*  hint     ")
    cli_test(kept_for_the_field 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; expect edit \"Plant\" value \"Cactus\"" "MATCH=${asked} Enter key, but edit \"Plant\" took it. Use .submitted of that bare_input, and call it only once in a frame: bool enter = " "NOT_MATCH=  hint     .*  hint     ")
    cli_test(kept_not_after_a_click 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"Add\"\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(kept_not_after_a_click_and_a_wait 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"Add\"\; wait 1\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(kept_not_after_another_key 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; key end\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(kept_not_for_another_text 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"Help\"\; expect text \"Help text\"" "MATCH=no element matches" "NOT_MATCH=  hint     ")
    cli_test(kept_not_for_another_control 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; expect checkbox \"Rare\" checked" "NOT_MATCH=  hint     ")
    # .submitted is read too: the app did something at Enter.
    cli_test(key_read_both_ways 1 ${hints} "ARGS=--\;finds" "DO=type \"ab\" in edit \"Find\"\; key enter\; expect text \"length 5\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(key_read_both_ways_later 1 ${hints} "ARGS=--\;finds" "DO=type \"ab\" in edit \"Find\"\; key enter\; type \"cd\"\; click button \"Search\"\; expect text \"length 5\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(key_read_both_ways_typed 1 ${hints} "ARGS=--\;finds" "DO=type \"ab\" in edit \"Find\"\; key enter\; type \"cd\"\; expect text \"length 5\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(key_asked_only_without_submitted 1 ${hints} "ARGS=--\;finds-quietly" "DO=type \"ab\" in edit \"Find\"\; key enter\; expect text \"length 5\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(kept_right 0 ${hints} "ARGS=--\;plants-right" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"Add\"\; expect text \"2 plants\"" MATCH=passed)
    cli_test(kept_not_when_added_otherwise 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; click button \"Add\"\; type \"Cactus\" in edit \"Plant\"\; click button \"Add\"\; expect text \"3 plants\"" "MATCH=only the numbers differ" "NOT_MATCH=the app asked")
    cli_test(kept_not_in_another_field 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\" in edit \"Other\"\; click button \"Add\"\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(kept_not_after_a_passed_check 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; expect text \"0 plants\"\; click button \"Add\"\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(kept_not_from_an_empty_field 1 ${hints} "ARGS=--\;plants" "DO=click edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"Add\"\; expect text \"2 plants\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(kept_not_for_a_click 1 ${hints} "ARGS=--\;plants" "DO=type \"Fern\" in edit \"Plant\"\; key enter\; type \"Cactus\"\; click button \"never\"" "MATCH=no element matches" "NOT_MATCH=the app asked")
    cli_test(key_long_name 1 ${hints} "ARGS=--\;long-name" "DO=click edit #long\; key s\; expect text \"Saved\"" "MATCH=but edit \"x+.\"\"[.][.][.] had the focus and took it")

    # A clock that stands still, seen by an expect alone.
    set(clock "\n  hint     only the numbers differ. The number may be worked out wrong. if time should change it, call bare_every.1. in each frame, as the app slept while this waited\n")
    set(stands "\n  hint     only the numbers differ, and frames came. The number may be worked out wrong. if it is a clock, time.. and clock.. stand still in a test: use bare_time..\n")
    set(later "expect text \"Time: 30 s\"")
    cli_test(clock_asleep 1 ${hints} "ARGS=--\;timer" "DO=click button \"Start\"\; ${later}" "MATCH=no element matches.*${clock}"
        "NOT_MATCH=  hint     .*  hint     ")
    cli_test(clock_awake 1 ${hints} "ARGS=--\;ticking" "DO=click button \"Start\"\; ${later}" "MATCH=no element matches.*${stands}"
        "NOT_MATCH=  hint     .*  hint     ")
    cli_test(clock_awake_after_wait 1 ${hints} "ARGS=--\;ticking" "DO=click button \"Start\"\; wait 2\; ${later}" "MATCH=${stands}")
    cli_test(clock_other_words 1 ${hints} "ARGS=--\;timer" "DO=click button \"Start\"\; expect text \"Timer: 30 s\"" "MATCH=no element matches"
        "${no_hint}")
    cli_test(clock_not_a_text 1 ${hints} "ARGS=--\;timer" "DO=expect button \"Start 2\"" "MATCH=no element matches" "${no_hint}")
    cli_test(clock_after_wait 1 ${hints} "ARGS=--\;timer" "DO=click button \"Start\"\; wait 2\; ${later}" "MATCH=nothing asked for a frame"
        "NOT_MATCH=only the numbers differ")
    cli_test(clock_beside_another 1 ${hints} "ARGS=--\;timer" "DO=click slider \"Volume\"\; ${later}" "MATCH=only 18 wide"
        "NOT_MATCH=only the numbers differ")

    # A number that is added to in every frame, not once.
    set(paris "click button \"Paris\"")
    set(two "expect text \"Score: 2 of 3\"")
    set(once "changed in [0-9]+ frames after one")
    set(belongs "what happens once belongs in the if (...clicked), not in the loop\n")
    string(REPLACE "(" "[(]" belongs "${belongs}")
    string(REPLACE ")" "[)]" belongs "${belongs}")
    cli_test(runaway 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${paris}\; ${two}"
        "MATCH=no element matches.*\n  hint     \"Score: [0-9]+ of 3\" ${once} click: ${belongs}" "NOT_MATCH=  hint     .*  hint     \;only the numbers")
    cli_test(runaway_second_click 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${paris}\; click button \"Skip\"\; expect text \"Volume: 50\"\; ${two}"
        "MATCH=${once} click: ${belongs}")
    cli_test(runaway_key 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${paris}\; key f5\; ${two}" "MATCH=${once} key: ${belongs}")
    cli_test(runaway_with_a_caret 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${paris}\; type \"a\" in edit \"Note\"\; ${two}" "MATCH=${once} type: ${belongs}")
    cli_test(runaway_not_once 1 ${hints} "ARGS=--\;quiz-score" "DO=${paris}\; ${two}" "MATCH=${clock}" NOT_MATCH=changed)
    cli_test(runaway_not_after_wait 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${paris}\; wait 1\; ${two}" "MATCH=no element matches" NOT_MATCH=changed)
    cli_test(runaway_not_before_a_click 1 ${hints} "ARGS=--\;quiz-runaway" "DO=${two}" "MATCH=${clock}" NOT_MATCH=changed)
    foreach(how runaway-every always counts-up started)   # it may be a clock or an animation
        cli_test(runaway_not_${how} 1 ${hints} "ARGS=--\;quiz-${how}" "DO=${paris}\; expect text \"Score: 0 of 3\"" "MATCH=no element matches" NOT_MATCH=changed)
    endforeach()
    cli_test(runaway_not_a_stopwatch 1 ${hints} "ARGS=--\;quiz-stopwatch" "DO=${paris}\; expect text \"Time: 30.00 s\"" "MATCH=${clock}" NOT_MATCH=changed)
    cli_test(runaway_not_ticking 1 ${hints} "ARGS=--\;ticking" "DO=click button \"Start\"\; ${later}" "MATCH=no element matches" NOT_MATCH=changed)
    # What follows a mouse or a keyboard changes with every event.
    cli_test(runaway_not_a_drag 1 ${hints} "ARGS=--\;quiz-score" "DO=drag slider \"Volume\" by 50 0\; expect text \"Volume: 99\"" "MATCH=${clock}" NOT_MATCH=changed)
    cli_test(runaway_not_typing 1 ${hints} "ARGS=--\;quiz-score" "DO=type \"abcdef\" in edit \"Note\"\; expect text \"7 letters\"" "MATCH=no element matches" NOT_MATCH=changed)

    cli_test(clock_moves 1 ${hints} "ARGS=--\;quiz-always" "DO=expect text \"Score: 0 of 3\"" "MATCH=no element matches" "${no_hint}")
    cli_test(clock_a_wrong_sum 1 ${hints} "ARGS=--\;quiz-score-every" "DO=${paris}\; ${two}" "MATCH=no element matches.*${stands}")
    cli_test(clock_a_caret 1 ${hints} "ARGS=--\;quiz-score" "DO=click edit \"Note\"\; ${two}" "MATCH=no element" "NOT_MATCH=frames came")
    cli_test(clock_a_runaway 1 ${hints} "ARGS=--\;quiz-runaway-every" "DO=${paris}\; ${two}" "MATCH=no element matches.*\n  hint     it was there for one frame only, during click button \"Paris\"\n" "NOT_MATCH=changed in")

    # What is drawn only in the frame of a click or a key.
    set(delete "click button \"Delete\"")
    set(sure "expect text \"Are you sure?\"")
    set(set_a_bool ", it is drawn once: set a bool there, declared before the loop, and draw it under if [(]the bool[)]\n")
    set(clicked "If it stands inside if [(]....clicked[)]${set_a_bool}")
    set(one_hint "NOT_MATCH=  hint     .*  hint     ")
    cli_test(once_click 1 ${hints} "ARGS=--\;once" "DO=${sure} absent\; ${delete}\; ${sure}"
        "MATCH=no element matches.*\n  hint     text \"Are you sure[?]\" was there for one frame only, right after the click. ${clicked}" "${one_hint}")
    cli_test(once_local 1 ${hints} "ARGS=--\;once" "DO=click button \"Local\"\; expect text \"Local question\"" "MATCH=text \"Local question\" was there.*${clicked}" "${one_hint}")
    cli_test(once_next_action 1 ${hints} "ARGS=--\;once" "DO=${delete}\; expect text \"Waiting\"\; click button \"Yes\"" "MATCH=hint     button \"Yes\" was there for one frame only, right after the click")
    cli_test(once_count 1 ${hints} "ARGS=--\;once" "DO=${delete}\; expect button \"No\" count 1" "MATCH=hint     button \"No\" was there for one frame only")
    cli_test(once_after_wait 1 ${hints} "ARGS=--\;once" "DO=${delete}\; wait 1\; ${sure}" "MATCH=was there for one frame only" "${one_hint}")
    cli_test(once_double_click 1 ${hints} "ARGS=--\;once" "DO=double-${delete}\; ${sure}" "MATCH=was there for 2 frames only, right after the double-click. ${clicked}")
    cli_test(once_submitted 1 ${hints} "ARGS=--\;once" "DO=click edit \"Name\"\; key enter\; expect text \"Sent\""
        "MATCH=text \"Sent\" was there for one frame only, right after the key. If it stands inside if [(]bare_key_pressed[(]...[)][)] or if [(]....submitted[)]${set_a_bool}")
    cli_test(once_key 1 ${hints} "ARGS=--\;once" "DO=key f5\; expect text \"Refreshed\"" "MATCH=text \"Refreshed\" was there for one frame only, right after the key")
    cli_test(once_changed 1 ${hints} "ARGS=--\;once" "DO=type \"abc\" in edit \"Word\"\; expect text \"Edited\""
        "MATCH=text \"Edited\" was there for 3 frames only, right after the typing. If it stands inside if [(]....changed[)]${set_a_bool}")
    cli_test(once_typed_enter 1 ${hints} "ARGS=--\;steps" "DO=type \"milk\\n\" in edit \"Item\"\; expect text \"Added\""
        "MATCH=text \"Added\" was there for one frame only, right after the typing. If it stands inside if [(]....changed[)] or if [(]....submitted[)]${set_a_bool}")
    cli_test(once_checkbox 1 ${hints} "ARGS=--\;once" "DO=click checkbox \"News\"\; expect text \"Changed\""
        "MATCH=right after the click. If it stands inside if [(]bare_checkbox[(]...[)][)]${set_a_bool}")
    # It was never there, or left for another reason.
    cli_test(once_not_never 1 ${hints} "ARGS=--\;once" "DO=${delete}\; expect text \"never\"" "MATCH=no element matches" "${no_hint}")
    cli_test(once_not_an_older_click 1 ${hints} "ARGS=--\;once" "DO=${delete}\; click button \"Leave\"\; ${sure}" "MATCH=no element matches.*\n  hint     it was there for one frame only, during click button \"Delete\"\n" "NOT_MATCH=right after the")
    cli_test(once_not_for_a_state 1 ${hints} "ARGS=--\;once" "DO=${delete}\; expect button \"Delete\" selected" "MATCH=it isn't selected" "${no_hint}")
    cli_test(once_not_what_was_there 1 ${hints} "ARGS=--\;once" "DO=click button \"Leave\"\; expect text \"Until then\"" "MATCH=no element matches.*\n  hint     it was there until click button \"Leave\"\n" "NOT_MATCH=right after the")
    cli_test(once_not_a_toast 1 ${hints} "ARGS=--\;once" "DO=click button \"Toast\"\; wait 3\; expect text \"Copied\"" "MATCH=no element matches" "NOT_MATCH=right after the")
    cli_test(once_not_while_held 1 ${hints} "ARGS=--\;once" "DO=click button \"Hold\"\; expect text \"Held\"" "MATCH=no element matches.*\n  hint     it was there for (one frame|[0-9]+ frames) only, during click button \"Hold\"\n" "NOT_MATCH=right after the")
    cli_test(once_not_while_a_key_is_held 1 ${hints} "ARGS=--\;once" "DO=key f6\; expect text \"Scores\"" "MATCH=no element matches.*\n  hint     it was there for (one frame|[0-9]+ frames) only, during key f6\n" "NOT_MATCH=right after the")
    cli_test(once_not_a_tip 1 ${hints} "ARGS=--\;once" "DO=click button \"Hold\"\; hover text \"Waiting\"\; expect text \"A tip\"" "MATCH=no element matches.*\n  hint     it was there until hover text \"Waiting\"\n" "NOT_MATCH=right after the")
    cli_test(once_not_what_typing_took_away 1 ${hints} "ARGS=--\;once" "DO=type \"ab\" in edit \"Word\"\; expect text \"Ant\"" "MATCH=no element matches.*\n  hint     it was there for (one frame|[0-9]+ frames) only, during type \"ab\" in edit \"Word\"\n" "NOT_MATCH=right after the")
    cli_test(once_not_a_step 1 ${hints} "ARGS=--\;once" "DO=click button \"Load\"\; expect text \"Loading\"" "MATCH=no element matches.*\n  hint     it was there for one frame only, during click button \"Load\"\n" "NOT_MATCH=right after the")
    foreach(step "turn|Move|Computer's turn" "player|Pass|Player 2" "swap|Swap|b" "saving|Save|Saving...")
        string(REPLACE "|" ";" step "${step}")
        list(GET step 0 name)
        list(GET step 1 button)
        list(GET step 2 text)
        cli_test(once_not_${name} 1 ${hints} "ARGS=--\;steps" "DO=click button \"${button}\"\; expect text \"${text}\"" "MATCH=no element matches" "NOT_MATCH=right after the")
    endforeach()
    cli_test(once_not_while_shift_is_held 1 ${hints} "ARGS=--\;steps" "DO=key shift+a\; expect text \"Shift is held\"" "MATCH=no element matches.*\n  hint     it was there for (one frame|[0-9]+ frames) only, during key shift[+]a\n" "NOT_MATCH=right after the")
    cli_test(once_gone 0 ${hints} "ARGS=--\;once" "DO=${delete}\; ${sure} gone\; ${sure} absent" MATCH=passed "${no_hint}")

    # The window is too small for what is in it. 24 + 60 + 16 + 40 + 16 + 40 + 16 + 20 + 24 = 256
    set(convert "click button \"Convert\"")
    set(needs "outside the window, and nothing scrolls to it.*\n  hint     the window is 300 x 150 and this needs at least")
    set(give "give the column around it .scroll = BARE_SCROLL_Y\n")
    cli_test(small 1 ${hints} "ARGS=--\;small-grow" "DO=${convert}"
        "MATCH=${needs} 256 of height: make the window larger in bare_window[(]300, 256, ...[)]\n" "${one_hint}")
    cli_test(small_fixed 0 ${hints} "ARGS=--size\;300x256\;--\;small-grow" "DO=${convert}\; expect text \"Result\"" MATCH=passed)
    cli_test(small_expect 1 ${hints} "ARGS=--\;small-grow" "DO=expect text \"Result\"" "MATCH=hint     the window is 300 x 150 and this needs at least 256 of height")
    cli_test(small_without_a_height 1 ${hints} "ARGS=--size\;300x150\;--\;small-fit" "DO=${convert}"
        "MATCH=${needs} 256 of height: give the column around it .height = BARE_GROW, .scroll = BARE_SCROLL_Y\n")
    # 24 + 270 + 16 + 90 + 24
    cli_test(small_wide 1 ${hints} "ARGS=--\;small-wide" "DO=${convert}"
        "MATCH=${needs} 424 of width: make the window larger in bare_window[(]424, 150, ...[)]\n")
    cli_test(small_wide_by_an_option 1 ${hints} "ARGS=--size\;300x150\;--\;small-wide" "DO=${convert}"
        "MATCH=${needs} 424 of width: give the row around it .scroll = BARE_SCROLL_X\n")
    # 960 is less than the screen of the test, and more than an ordinary one shows
    cli_test(small_for_an_ordinary_screen 1 ${hints} "ARGS=--\;small-tall" "DO=${convert}" "MATCH=${needs} 960 of height: ${give}")
    cli_test(small_by_the_script 1 ${hints} "ARGS=--\;small-grow" "DO=resize 300x140\; ${convert}"
        "MATCH=hint     the window is 300 x 140 and this needs at least 256 of height: ${give}")
    cli_test(small_by_an_option 1 ${hints} "ARGS=--size\;300x140\;--\;small-grow" "DO=${convert}" "MATCH=256 of height: ${give}")
    cli_test(small_for_any_screen 1 ${hints} "ARGS=--\;small-huge" "DO=${convert}" "MATCH=at least 3196 of height: ${give}")
    cli_test(small_scrolls 0 ${hints} "ARGS=--\;small-scroll" "DO=${convert}" MATCH=passed "${no_hint}")
    foreach(how clip drawer)
        cli_test(small_not_${how} 1 ${hints} "ARGS=--\;small-${how}" "DO=${convert}" "MATCH=nothing scrolls to it" "${no_hint}")
    endforeach()
    foreach(how window-high percent)   # it grows with the window
        cli_test(small_not_${how} 1 ${hints} "ARGS=--\;small-${how}" "DO=${convert}" "MATCH=nothing scrolls to it" "NOT_MATCH=make the window")
    endforeach()
    # Boxes in boxes: what the hint says is done in the test after it.
    cli_test(small_pages 1 ${hints} "ARGS=--\;small-pages" "DO=${convert}" "MATCH=${needs} 250 of height: make the window larger in bare_window[(]300, 250, ...[)]\n")
    cli_test(small_pages_larger 0 ${hints} "ARGS=--size\;300x250\;--\;small-pages" "DO=${convert}" MATCH=passed)
    cli_test(small_pages_by_the_script 1 ${hints} "ARGS=--\;small-pages" "DO=resize 300x140\; ${convert}" "MATCH=250 of height: ${give}")
    cli_test(small_pages_scroll 0 ${hints} "ARGS=--\;small-pages-scroll" "DO=resize 300x140\; ${convert}" MATCH=passed)
    cli_test(small_toolbar 1 ${hints} "ARGS=--\;small-toolbar" "DO=${convert}" "MATCH=${needs} 390 of width: make the window larger in bare_window[(]390, 150, ...[)]\n")
    cli_test(small_toolbar_larger 0 ${hints} "ARGS=--size\;390x150\;--\;small-toolbar" "DO=${convert}" MATCH=passed)
    cli_test(small_toolbar_by_an_option 1 ${hints} "ARGS=--size\;300x150\;--\;small-toolbar" "DO=${convert}"
        "MATCH=390 of width: give the row around it .scroll = BARE_SCROLL_X\n")
    cli_test(small_toolbar_scroll 0 ${hints} "ARGS=--size\;300x150\;--\;small-toolbar-scroll" "DO=${convert}" MATCH=passed)
    # Of two columns around it the hint says which.
    cli_test(small_group 1 ${hints} "ARGS=--size\;300x150\;--\;small-group" "DO=${convert}"
        "MATCH=250 of height: give the column around it [(]hints.c:[0-9]+[)] .scroll = BARE_SCROLL_Y\n")
    cli_test(small_group_scroll 0 ${hints} "ARGS=--size\;300x150\;--\;small-group-scroll" "DO=${convert}" MATCH=passed)
    cli_test(small_by_the_script_scroll 0 ${hints} "ARGS=--\;small-scroll" "DO=resize 300x140\; ${convert}" MATCH=passed)
    foreach(how low middle pages-fit)
        cli_test(small_not_${how} 1 ${hints} "ARGS=--size\;300x150\;--\;small-${how}" "DO=${convert}" "MATCH=nothing scrolls to it" "${no_hint}")
    endforeach()
    cli_test(small_not_low_larger 1 ${hints} "ARGS=--\;small-low" "DO=${convert}" "MATCH=nothing scrolls to it" "${no_hint}")
    cli_test(small_not_in_view 1 ${hints} "ARGS=--\;small-grow" "DO=expect edit \"Celsius\" value \"1\"" "MATCH=found    edit \"Celsius\"" "${no_hint}")
    cli_test(small_not_for_gone 1 ${hints} "ARGS=--\;small-grow" "DO=expect button \"Convert\" gone" "MATCH=it is still there" "${no_hint}")

    # Facts about the failure that the test saw (src/test/why.c). *-right is the same app, repaired as the hint says.
    set(why APP=$<TARGET_FILE:app_why>)
    set(one_hint "NOT_MATCH=  hint  .*  hint  ")
    # What the test saw happen: a thing that was there and left.
    cli_test(why_left_by_a_click 1 ${why} "ARGS=--\;left" "DO=expect text \"Report.txt\"\; click button \"Delete\"\; expect text \"Are you sure?\"\; expect text \"Report.txt\" count 1" "MATCH=\n  hint     it was there until click button \"Delete\"\n" "${one_hint}")
    cli_test(why_left_unasked_before 1 ${why} "ARGS=--\;left" "DO=click button \"Delete\"\; click button \"Copy\"\; expect text \"Report.txt\"" "MATCH=\n  hint     it was there until click button \"Delete\"\n" "${one_hint}")
    cli_test(why_left_for_a_click 1 ${why} "ARGS=--\;left" "DO=click button \"Delete\"\; click text \"Report.txt\"" "MATCH=\n  hint     it was there until click button \"Delete\"\n" "${one_hint}")
    cli_test(why_left_after_the_first_frame 1 ${why} "ARGS=--\;left" "DO=expect text \"Welcome\"" "MATCH=\n  hint     it was there in the first frame, and gone in the next one, without any input\n" "${one_hint}")
    cli_test(why_left_at_the_start 1 ${why} "ARGS=--\;left" "DO=expect text \"Loading\"" "MATCH=\n  hint     it was there for 2 frames, and then gone, without any input\n" "${one_hint}")
    cli_test(why_left_by_itself 1 ${why} "ARGS=--\;left" "DO=click button \"Copy\"\; wait 5\; expect text \"Copied\"" "MATCH=\n  hint     it was there, and left without any input, during wait 5\n" "${one_hint}")
    cli_test(why_left_after_a_moment 1 ${why} "ARGS=--\;left" "DO=click button \"Blink\"\; wait 3\; expect text \"Now\"" "MATCH=\n  hint     it was there for one frame only, during wait 3\n" "${one_hint}")
    cli_test(why_left_number 1 ${why} "ARGS=--\;left" "DO=expect text \"Pears: 0\"\; click button \"Remove\"\; expect text \"Pears: 0\"" "MATCH=\n  hint     it was there until click button \"Remove\"\n" "${one_hint}")
    cli_test(why_left_not_never 1 ${why} "ARGS=--\;left" "DO=click button \"Delete\"\; expect text \"never\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_left_not_known_to_be_gone 1 ${why} "ARGS=--\;left" "DO=click button \"Delete\"\; expect text \"Report.txt\" gone\; click button \"No\"\; expect text \"Report.txt\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_left_right 0 ${why} "ARGS=--\;left-right" "DO=click button \"Delete\"\; expect text \"Report.txt\" gone\; click button \"No\"\; expect text \"Report.txt\"" "MATCH=passed")
    cli_test(why_left_not_another_number 1 ${why} "ARGS=--\;left" "DO=click button \"Add\"\; expect text \"Pears: 1\"\; click button \"Remove\"\; expect text \"Pears: 0\"" "MATCH=no element matches" "NOT_MATCH=it was there")
    cli_test(why_left_not_for_a_state 1 ${why} "ARGS=--\;left" "DO=click button \"Delete\"\; expect text \"Are you sure?\" focused" "MATCH=it doesn't have the focus" "${no_hint}")
    # A number that is counted up, or down, from the start.
    cli_test(why_counts_up 1 ${why} "ARGS=--\;counts" "DO=expect text \"5 of 5\"" "MATCH=\n  hint     \"[0-9]+ of 5\" changed in [0-9]+ frames without any input: what is counted in the loop is counted again in every frame, so give it its first value inside the loop, before the counting, as in count = 0.\n" "${one_hint}")
    cli_test(why_counts_down 1 ${why} "ARGS=--\;counts" "DO=expect text \"Left: 5\"" "MATCH=\n  hint     \"Left: -[0-9]+\" changed in [0-9]+ frames without any input: what is counted in the loop is counted again in every frame, so give it its first value inside the loop, before the counting, as in count = 0.\n" "${one_hint}")
    cli_test(why_counts_down_of_several 1 ${why} "ARGS=--\;counts" "DO=expect text \"5 out of 6\"" "MATCH=\n  hint     \"-[0-9]+ out of 6\" changed in [0-9]+ frames without any input: what is counted in the loop is counted again in every frame, so give it its first value inside the loop, before the counting, as in count = 0.\n" "${one_hint}")
    cli_test(why_counts_right 0 ${why} "ARGS=--\;counts-right" "DO=expect text \"5 of 5\"\; expect text \"Left: 5\"" "MATCH=passed")
    cli_test(why_counts_not_when_ready 1 ${why} "ARGS=--\;counts" "DO=expect text \"Ready: 3\"" "MATCH=only the numbers differ" NOT_MATCH=changed)
    cli_test(why_counts_not_a_clock 1 ${why} "ARGS=--\;counts-clock" "DO=expect text \"5 of 5\"" "MATCH=no element matches" NOT_MATCH=changed)
    # Almost the same text.
    cli_test(why_almost_a_sign 1 ${why} "ARGS=--\;almost" "DO=expect text \"Total: 0\"" "MATCH=\n  hint     the only difference: the app's text has \"[$]\" before \"0\"\n" "${one_hint}")
    cli_test(why_almost_a_line_end 1 ${why} "ARGS=--\;almost" "DO=expect text \"Buy milk\"" "MATCH=\n  hint     the only difference: the app's text has \".n\" at the end\n" "${one_hint}")
    cli_test(why_almost_a_percent 1 ${why} "ARGS=--\;almost" "DO=expect text \"Tip: 10%\"" "MATCH=\n  hint     the only difference: the app's text lacks \"%\" at the end\n" "${one_hint}")
    cli_test(why_almost_a_space 1 ${why} "ARGS=--\;almost" "DO=expect text \"Hello world\"" "MATCH=\n  hint     the only difference: the app's text has a space before \"world\"\n" "${one_hint}")
    cli_test(why_almost_capitals 1 ${why} "ARGS=--\;almost" "DO=expect text \"Are you sure?\"" "MATCH=\n  hint     the only difference is capital letters: the app writes \"Are You Sure[?]\"\n" "${one_hint}")
    cli_test(why_almost_a_format 1 ${why} "ARGS=--\;almost" "DO=expect text \"Apples: 0\"" "MATCH=\n  hint     the only difference: the app's text has \"%d\" in place of \"0\". bare_text shows a % as it is: bare_text[(]bare_fmt[(]...[)][)] fills it in\n" "${one_hint}")
    cli_test(why_almost_a_button 1 ${why} "ARGS=--\;almost" "DO=click button \"Save as...\"" "MATCH=\n  hint     the only difference: the button's name lacks \"...\" at the end\n" "${one_hint}")
    cli_test(why_almost_two_texts 1 ${why} "ARGS=--\;almost" "DO=expect text \"Milk: 6\"" "MATCH=\n  hint     it stands in two texts: \"Milk:\" and \"6\". Make it one: bare_text[(]bare_fmt[(]\"Milk: %d\", n[)][)]\n" "${one_hint}")
    cli_test(why_almost_three_texts 1 ${why} "ARGS=--\;almost" "DO=expect text \"5 of 7\"" "MATCH=\n  hint     it stands in three texts: \"5\", \"of\" and \"7\". Make it one bare_text\n" "${one_hint}")
    cli_test(why_almost_two_words 1 ${why} "ARGS=--\;almost" "DO=expect text \"Good morning\"" "MATCH=\n  hint     it stands in two texts: \"Good\" and \"morning\". Make it one bare_text\n" "${one_hint}")
    cli_test(why_almost_right 0 ${why} "ARGS=--\;almost-right" "DO=expect text \"Total: 0\"\; expect text \"Buy milk\"\; expect text \"Tip: 10%\"\; expect text \"Hello world\"\; expect text \"Are you sure?\"\; expect text \"Apples: 0\"\; expect text \"Milk: 6\"\; click button \"Save as...\"" "MATCH=passed")
    cli_test(why_almost_not_another_word 1 ${why} "ARGS=--\;almost" "DO=expect text \"Apples\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_not_another_number 1 ${why} "ARGS=--\;almost" "DO=expect text \"Milk: 7\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_not_far_apart 1 ${why} "ARGS=--\;almost" "DO=expect text \"Bread: 9\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_not_one_that_the_script_knows 1 ${why} "ARGS=--\;almost" "DO=expect text \"Done?\"\; expect text \"Done!\"\; expect text \"Done.\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_not_with_an_id 1 ${why} "ARGS=--\;almost" "DO=expect button \"Save as...\" #other" "MATCH=no element matches" "${no_hint}")
    # A control that the app set back.
    cli_test(why_undone_slider 1 ${why} "ARGS=--\;undone" "DO=click button \"Mute\"\; click slider \"Volume\"\; expect text \"Volume: 50\"" "MATCH=\n  hint     slider \"Volume\" was moved to 50, and then the app itself set its variable to 0\n" "${one_hint}")
    cli_test(why_undone_slider_itself 1 ${why} "ARGS=--\;undone" "DO=click button \"Mute\"\; click slider \"Volume\"\; expect slider \"Volume\" value \"50\"" "MATCH=\n  hint     slider \"Volume\" was moved to 50, and then the app itself set its variable to 0\n" "${one_hint}")
    cli_test(why_undone_drag 1 ${why} "ARGS=--\;undone" "DO=click button \"Mute\"\; drag slider \"Volume\" by 46 0\; expect text \"Volume: 75\"" "MATCH=\n  hint     slider \"Volume\" was moved to 75, and then the app itself set its variable to 0\n" "${one_hint}")
    cli_test(why_undone_checkbox 1 ${why} "ARGS=--\;undone" "DO=click checkbox \"Dark\"\; expect checkbox \"Dark\" checked" "MATCH=\n  hint     checkbox \"Dark\" was checked, and then the app itself set its variable to false\n" "${one_hint}")
    cli_test(why_undone_field 1 ${why} "ARGS=--\;undone" "DO=type \"A\" in edit \"Name\"\; expect text \"Hello A\"" "MATCH=\n  hint     edit \"Name\" had \"A\" typed into it, and then the app itself set its text to \"\"\n" "${one_hint}")
    cli_test(why_undone_field_itself 1 ${why} "ARGS=--\;undone" "DO=type \"A\" in edit \"Name\"\; expect edit \"Name\" value \"A\"" "MATCH=\n  hint     edit \"Name\" had \"A\" typed into it, and then the app itself set its text to \"\"\n" "${one_hint}")
    cli_test(why_undone_right 0 ${why} "ARGS=--\;undone-right" "DO=click button \"Mute\"\; click slider \"Volume\"\; expect text \"Volume: 50\"\; click checkbox \"Dark\"\; expect checkbox \"Dark\" checked\; type \"A\" in edit \"Name\"\; expect text \"Hello A\"" "MATCH=passed")
    cli_test(why_undone_not_rounded 1 ${why} "ARGS=--\;undone" "DO=click slider \"Steps\"\; expect text \"Steps: 70\"" "MATCH=no element matches" "NOT_MATCH=the app itself")
    cli_test(why_undone_not_when_reset 1 ${why} "ARGS=--\;undone" "DO=click checkbox \"Sound\"\; click button \"Reset\"\; expect checkbox \"Sound\" checked" "MATCH=found    checkbox" "NOT_MATCH=the app itself")
    cli_test(why_undone_not_when_added 1 ${why} "ARGS=--\;undone" "DO=type \"Milk\" in edit \"Todo\"\; click button \"Add\"\; expect text \"Bread and Milk\"" "MATCH=no element matches" "NOT_MATCH=the app itself")
    cli_test(why_undone_not_when_submitted 1 ${why} "ARGS=--\;undone" "DO=type \"Milk\\n\" in edit \"Todo\"\; expect text \"Bread and Milk\"" "MATCH=no element matches" "NOT_MATCH=the app itself")
    cli_test(why_undone_not_by_the_user 1 ${why} "ARGS=--\;undone" "DO=click checkbox \"Wifi\"\; expect checkbox \"Wifi\" checked" "MATCH=found    checkbox" "NOT_MATCH=the app itself")
    cli_test(why_undone_not_another_number 1 ${why} "ARGS=--\;undone" "DO=click button \"Mute\"\; click slider \"Volume\"\; expect text \"Volume: 60\"" "MATCH=no element matches" "NOT_MATCH=the app itself")
    # Enter in a field that does nothing.
    cli_test(why_enter 1 ${why} "ARGS=--\;enter" "DO=type \"100\" in edit \"Celsius\"\; key enter\; expect text \"212.0 F\"" "MATCH=\n  hint     edit \"Celsius\" took Enter [(].submitted was true[)], and no text on the screen changed. What Enter should do goes into if [(]bare_input[(]...[)].submitted[)]\n" "${one_hint}")
    cli_test(why_enter_typed 1 ${why} "ARGS=--\;enter" "DO=type \"100\\n\" in edit \"Celsius\"\; expect text \"212.0 F\"" "MATCH=\n  hint     edit \"Celsius\" took Enter [(].submitted was true[)], and no text on the screen changed. What Enter should do goes into if [(]bare_input[(]...[)].submitted[)]\n" "${one_hint}")
    cli_test(why_enter_right 0 ${why} "ARGS=--\;enter-right" "DO=type \"100\" in edit \"Celsius\"\; key enter\; expect text \"212.0 F\"" "MATCH=passed")
    cli_test(why_enter_not_when_it_did_something 1 ${why} "ARGS=--\;enter" "DO=type \"1\\n\" in edit \"Other\"\; expect text \"212.0 F\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_enter_not_after_another_action 1 ${why} "ARGS=--\;enter" "DO=type \"100\\n\" in edit \"Celsius\"\; click checkbox \"Quiet\"\; expect text \"212.0 F\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_enter_not_in_lines 1 ${why} "ARGS=--\;enter" "DO=type \"1\\n\" in edit \"Lines\"\; expect text \"212.0 F\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_enter_not_without_it 1 ${why} "ARGS=--\;enter" "DO=type \"100\" in edit \"Celsius\"\; expect text \"212.0 F\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_enter_not_for_what_is_there 1 ${why} "ARGS=--\;enter" "DO=type \"100\\n\" in edit \"Celsius\"\; expect checkbox \"Quiet\" checked" "MATCH=found    checkbox" "${no_hint}")
    # A text beside a field.
    cli_test(why_label 1 ${why} "ARGS=--\;label" "DO=type \"1\" in edit \"Celsius\"" "MATCH=\n  hint     a text beside a field doesn't name it: give that bare_input [(]why.c:[0-9]+[)] .label = \"Celsius\"\n" "${one_hint}")
    cli_test(why_label_colon 1 ${why} "ARGS=--\;label-two" "DO=expect edit \"City\"" "MATCH=\n  hint     a text beside a field doesn't name it: give that bare_input .label = \"City\"\n" "${one_hint}")
    cli_test(why_label_right 0 ${why} "ARGS=--\;label-right" "DO=type \"1\" in edit \"Celsius\"" "MATCH=passed")
    cli_test(why_label_not_without_a_text 1 ${why} "ARGS=--\;label" "DO=type \"1\" in edit \"Town\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_label_not_a_named_field 1 ${why} "ARGS=--\;label-right" "DO=type \"1\" in edit \"Settings\"" "MATCH=no element matches" "${no_hint}")

    # Two of them fit, and the surer one is said. (Counted up before left: why_counts_up, which stood there in the first frame.)
    cli_test(why_order_undone_before_left 1 ${why} "ARGS=--\;undone" "DO=click button \"Mute\"\; drag slider \"Volume\" by -18 0\; expect text \"Volume: 40\"" "MATCH=\n  hint     slider \"Volume\" was moved to 40, and then" "${one_hint}")
    cli_test(why_order_almost_before_enter 1 ${why} "ARGS=--\;enter" "DO=type \"1\\n\" in edit \"Celsius\"\; expect text \"Ready\"" "MATCH=\n  hint     the only difference" "${one_hint}")
    cli_test(why_order_left_before_enter 1 ${why} "ARGS=--\;enter" "DO=type \"1\\n\" in edit \"Celsius\"\; expect text \"Old\"" "MATCH=\n  hint     it was there in the first frame" "${one_hint}")

    # What left in another window than the one that commands were for.
    cli_test(why_windows_left 1 ${why} "ARGS=--\;windows" "DO=expect text \"Item 1\"\; window \"Tools\"\; click button \"Delete all\"\; window \"Why\"\; expect text \"Item 1\"" "MATCH=\n  hint     it was there until click button \"Delete all\"\n" "${one_hint}")
    cli_test(why_windows_left_after_a_wait 1 ${why} "ARGS=--\;windows" "DO=window \"Tools\"\; click button \"Delete all\"\; wait 2\; window \"Why\"\; click button \"Nothing\"\; expect text \"Item 1\"" "MATCH=\n  hint     it was there until click button \"Delete all\"\n" "${one_hint}")
    cli_test(why_windows_not_undone 1 ${why} "ARGS=--\;windows" "DO=type \"A\" in edit \"Name\"\; window \"Tools\"\; click button \"Clear\"\; window \"Why\"\; expect edit \"Name\" value \"A\"" "MATCH=found    edit" "NOT_MATCH=the app itself")
    # A number that goes on, but not past the wanted one.
    cli_test(why_counts_not_percent 1 ${why} "ARGS=--\;goes-on" "DO=expect text \"Loading 100%\"" "MATCH=\n  hint     only the numbers differ.*bare_every[(]1[)]" "${one_hint}")
    cli_test(why_counts_not_part 1 ${why} "ARGS=--\;goes-on" "DO=expect text \"Loaded 50 %\"" "MATCH=\n  hint     only the numbers differ.*bare_every[(]1[)]" "${one_hint}")
    cli_test(why_counts_not_dice 1 ${why} "ARGS=--\;goes-on" "DO=expect text \"Dice: 7\"" "MATCH=\n  hint     only the numbers differ.*bare_every[(]1[)]" "${one_hint}")
    # An app that slept, where the text was there before.
    cli_test(why_sleeps 1 ${why} "ARGS=--\;sleeps" "DO=click button \"Start\"\; expect text \"Running\"\; wait 4\; expect text \"Ready\"" "MATCH=\n  hint     nothing asked for a frame while the script waited" "${one_hint}")
    cli_test(why_sleeps_count 1 ${why} "ARGS=--\;sleeps" "DO=click button \"Start\"\; wait 4\; expect text \"Ready\" count 1" "MATCH=\n  hint     nothing asked for a frame while the script waited" "${one_hint}")
    cli_test(why_sleeps_right 0 ${why} "ARGS=--\;sleeps-right" "DO=click button \"Start\"\; expect text \"Running\"\; wait 4\; expect text \"Ready\"" "MATCH=passed")
    cli_test(why_sleeps_not_before_a_surer_one 1 ${why} "ARGS=--\;sleeps" "DO=click button \"Start\"\; wait 4\; expect text \"Running!\"" "MATCH=\n  hint     the only difference: the app's text lacks \"!\" at the end\n" "${one_hint}")
    # More commands than are watched: how long it was there before isn't known.
    string(REPEAT "click button \"Copy\"\\; " 62 many)
    cli_test(why_left_long_ago 1 ${why} "ARGS=--\;left" "DO=click button \"Copy\"\; click button \"Delete\"\; ${many}expect text \"Report.txt\"" "MATCH=\n  hint     it was there until click button \"Delete\"\n" "${one_hint}")
    # What stands in pieces, and what only looks like it.
    cli_test(why_almost_a_minus 1 ${why} "ARGS=--\;board" "DO=expect text \"Left: -5\"" "MATCH=\n  hint     it stands in two texts: \"Left:\" and \"-5\". Make it one bare_text\n" "${one_hint}")
    cli_test(why_almost_a_leading_zero 1 ${why} "ARGS=--\;board" "DO=expect text \"Clock: 09\"" "MATCH=\n  hint     it stands in two texts: \"Clock:\" and \"09\". Make it one bare_text\n" "${one_hint}")
    cli_test(why_almost_not_two_numbers 1 ${why} "ARGS=--\;board" "DO=expect text \"10\"" "MATCH=no element matches" "NOT_MATCH=two texts")
    cli_test(why_almost_not_far_to_the_side 1 ${why} "ARGS=--\;board" "DO=expect text \"Price Total\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_not_below 1 ${why} "ARGS=--\;board" "DO=expect text \"Over Under\"" "MATCH=no element matches" "${no_hint}")
    cli_test(why_almost_a_field 1 ${why} "ARGS=--\;fills" "DO=type \"a\" in edit \"Name\"" "MATCH=\n  hint     the only difference: the field's name has \":\" at the end\n" "${one_hint}")
    # Only what was typed was typed, and long texts end between two characters, with their quote.
    cli_test(why_undone_not_typed 1 ${why} "ARGS=--\;fills" "DO=click button \"Fill\"\; expect edit \"Name:\" value \"ann\"" "MATCH=found    edit" NOT_MATCH=typed)
    string(REPEAT "é" 55 long)
    cli_test(why_undone_long 1 ${why} "ARGS=--\;fills" "DO=type \"a${long}\" in edit \"Name:\"\; expect edit \"Name:\" value \"a${long}\"" "MATCH=had \"a[^\"]+\"[.][.][.] typed into it, and then the app itself set its text to \"\"\n" "NOT_MATCH=xc3")

    # A check that passes for a frame which only the test drew.
    set(start "click button \"Start\"")
    set(up "expect text \"Time is up\"")
    set(only "note only the test drew the frame that shows this: a user would still see the old picture. Call bare_every.1. in each frame: ")
    set(alone "NOT_MATCH=only the test")
    cli_test(alone 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; ${up}" "MATCH=passed.*${only}${up}\n" "NOT_MATCH=only the test.*only the test")
    cli_test(alone_after_wait 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; wait 4\; ${up}" "MATCH=${only}${up}\n")
    cli_test(alone_gone 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; expect text \"Running\" gone" "MATCH=${only}expect text \"Running\" gone\n")
    cli_test(alone_second_after_wait 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; wait 4\; expect text \"Bright\"\; ${up}"
        "MATCH=${only}${up}\n" "NOT_MATCH=picture. Call[^\n]*Bright")
    # The check is for another window than the one before the wait, and that is where it has to have been untrue.
    cli_test(alone_other_window 0 ${hints} "ARGS=--\;alarm-windows" "DO=${start}\; wait 4\; window \"Second\"\; ${up}" "MATCH=${only}${up}\n")
    cli_test(alone_other_window_and_back 0 ${hints} "ARGS=--\;alarm-windows" "DO=${start}\; wait 4\; window \"Second\"\; window \"Hints\"\; ${up}"
        "MATCH=${only}${up}\n")
    cli_test(alone_not_in_the_other_window 0 ${hints} "ARGS=--\;alarm-windows"
        "DO=${start}\; wait 4\; window \"Second\"\; expect text \"Steady\"\; expect text \"Bright\" absent" MATCH=passed "${alone}")
    # What the wait brought was asked for, and stays so when a later check finds something that wasn't.
    cli_test(alone_not_what_was_woken_before 0 ${hints} "ARGS=--\;alarm-woken" "DO=${start}\; wait 1\; expect text \"Done\"\; ${up}\; expect text \"Done\""
        "MATCH=passed.*${only}${up}\n" "NOT_MATCH=picture. Call[^\n]*Done")
    cli_test(alone_asked_too_late 0 ${hints} "ARGS=--\;alarm-late-every" "DO=${start}\; ${up}" "MATCH=${only}${up}\n")
    foreach(how every wake-in continuous)   # the app asked for it
        cli_test(alone_not_${how} 0 ${hints} "ARGS=--\;alarm-${how}" "DO=${start}\; ${up}" MATCH=passed "${alone}")
        cli_test(alone_not_${how}_after_wait 0 ${hints} "ARGS=--\;alarm-${how}" "DO=${start}\; wait 4\; ${up}" MATCH=passed "${alone}")
    endforeach()
    cli_test(alone_not_by_a_caret 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; click edit \"Note\"\; ${up}" MATCH=passed "${alone}")
    cli_test(alone_not_after_an_action 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; wait 4\; click button \"Switch\"\; ${up}\; expect text \"Plain\""
        MATCH=passed "${alone}")
    cli_test(alone_not_true_before 0 ${hints} "ARGS=--\;alarm-none" "DO=${start}\; expect text \"Running\"\; wait 1\; expect text \"Running\""
        MATCH=passed "${alone}")
    cli_test(alone_not_by_a_thread 0 APP=$<TARGET_FILE:app_loader> "ARGS=--\;still" "DO=expect text \"Loaded 42\"" SAW= MATCH=passed "${alone}")

    # What commands do to an app.
    set(form APP=$<TARGET_FILE:app_form>)
    set(tricky APP=$<TARGET_FILE:app_tricky>)
    set(scripts ${CMAKE_CURRENT_SOURCE_DIR}/scripts)
    cli_test(size_and_scale 0 ${form} "ARGS=--size\;640x480\;--scale\;1.5\;--\;size" "SAW=640x480 at 1.5")
    cli_test(clicks 0 ${form} SCRIPT=${scripts}/clicks.test
        "SAW=name A\;name Ad\;name Ada\;save clicked\;saved Ada\;news on\;plus hovered\;plus clicked\;plus clicked\;plus clicked\;plus double clicked\;plus right clicked")
    cli_test(hover 1 ${form} SCRIPT=${scripts}/hover.test "SAW=plus hovered" "MATCH=hover.test:2  hover #save\n  disabled")
    cli_test(keys 0 ${form} SCRIPT=${scripts}/keys.test
        "SAW=shortcut s\;key a\;name a\;name aB\;shortcut s\;name aB \;name aB -\;name aB -!\;name C\;submitted C\;plus hovered\;plus clicked")
    cli_test(type 0 ${form} SCRIPT=${scripts}/type.test
        "SAW=name A\;name Ad\;name Ada\;name Ada \;name Ada L\;name Ada Lo\;name Ada Lov\;name Ada Love\;email a\;email ad\;email ada\;email ada@\;email ada@x\;note 1 o\;note 2 on\;note 3 one\;note 4 \;note 5 t\;note 6 tw\;note 7 two\;email ada@xH\;email ada@xHi\;email ada@xHi \;email éada@xHi \;note 8 two!")
    cli_test(scroll 0 ${form} SCRIPT=${scripts}/scrolling.test "SAW=rows at 300\;rows at 200\;rows at 120000\;row 4000\;rows at 210\;row 7\;few 12\;few 0")
    cli_test(scroll_past_the_end 1 ${form} "DO=scroll #rows to 5000" "MATCH=no item 5000.*0 to 4999")
    cli_test(scroll_past_the_end_few 1 ${form} "DO=scroll #few to 20" "MATCH=no item 20.*0 to 19")
    cli_test(drag 0 ${form} SCRIPT=${scripts}/drag.test
        "SAW=volume 50\;volume 53\;volume 56\;volume 59\;volume 62\;volume 66\;volume 69\;volume 72\;volume 75\;card dropped in the bin after 8 moves\;card dropped outside after 8 moves")
    cli_test(wait 0 ${form} SCRIPT=${scripts}/wait.test SAW=)
    cli_test(type_without_focus 1 ${form} "DO=type \"x\"" "MATCH=no text field has the focus")
    cli_test(type_in_a_button 1 ${form} "DO=type \"x\" in #plus" "MATCH=no text field has the focus.*#plus")
    cli_test(type_loses_the_focus 1 ${tricky} "DO=type \"abcd\" in #code" "SAW=code a\;code ab\;code abc" "MATCH=lost the focus.*\"d\"")
    cli_test(type_read_only 1 ${tricky} "DO=type \"x\" in edit \"Fixed\"" SAW= "MATCH=read-only")

    # Scrolling to an item is refused where the wheel would be, and it ends with the item in view.
    set(lively APP=$<TARGET_FILE:app_lively>)
    cli_test(scroll_to_in_covered 1 ${tricky} "DO=scroll button \"Under\" to 0" SAW= "MATCH=covered by box #sheet")
    cli_test(scroll_to_in_disabled 1 ${tricky} "DO=scroll button \"Off\" to 0" SAW= "MATCH=\n  disabled")
    cli_test(scroll_to_without_scrolling 1 ${form} "DO=scroll button \"Plus\" to 0" SAW= "MATCH=nothing scrolls in it")
    cli_test(scroll_to_counted 0 ${lively} "DO=scroll #plain to 700\; click #plain[700]\; scroll #plain to 3\; click #plain[3]" "SAW=plain 700\;plain 3")
    cli_test(scroll_to_indexed 0 ${lively} "DO=scroll #indexed to 700\; click #indexed[700]\; scroll #indexed to 3\; click #indexed[3]"
        "SAW=indexed 700\;indexed 3")
    cli_test(scroll_to_never_arrives 1 ${lively} "DO=scroll #stuck to 700" SAW= "MATCH=item 700 .*out of sight")
    cli_test(scroll_to_never_arrives_indexed 1 ${lively} "DO=scroll #stuck_indexed to 700" SAW= "MATCH=item 700 .*out of sight")
    cli_test(scroll_nothing 0 ${form} "DO=hover #bin\; scroll #plus 30" "MATCH=passed.*note nothing scrolled: scroll #plus 30")
    cli_test(scroll_something 0 ${form} "DO=scroll #rows 30" "SAW=rows at 30" "NOT_MATCH=nothing scrolled")

    # A drag looks where it drops.
    cli_test(drag_to_one_that_dodges 1 ${tricky} "ARGS=--\;watch" "DO=drag button \"Slide\" to button \"Dodger\"" "SAW=Slide held\;Slide let go"
        "MATCH=what it is dragged to keeps moving away")
    cli_test(drag_to_one_that_vanishes 1 ${tricky} "ARGS=--\;watch" "DO=drag button \"Slide\" to button \"Shy\"" "SAW=Slide held\;Slide let go"
        "MATCH=what it is dragged to went away")
    cli_test(drag_to_one_that_is_covered 1 ${tricky} "ARGS=--\;watch" "DO=drag button \"Slide\" to button \"Popup\"" "SAW=Slide held\;Slide let go"
        "MATCH=covered by box #popup")
    cli_test(drag_in_a_list_that_moves 0 ${lively} "DO=drag #sort[0] to #sort[3]" "SAW=row 0 dropped on row 3")
    cli_test(drag_to_one_that_is_cut_off 0 ${form} "ARGS=--size\;460x700" "DO=drag #card to #few" "SAW=card dropped outside after 8 moves")

    # What the mouse carries lies over the place it is dropped on, and doesn't cover it. What stays put does.
    cli_test(drag_with_a_ghost 0 ${lively} "DO=drag #token to #zone" "SAW=token dropped in the zone")
    cli_test(drag_with_a_ghost_let_through 0 ${lively} "ARGS=--\;through" "DO=drag #token to #zone" "SAW=token dropped in the zone")
    cli_test(drag_with_a_ghost_over_a_cover 1 ${lively} "DO=drag #token to #second" "SAW=token dropped in the second zone" "MATCH=covered by box #veil")
    foreach(spring snappy smooth)
        cli_test(drag_with_a_${spring}_ghost_near 0 ${lively} "ARGS=--\;${spring}" "DO=drag #token to #near" "SAW=token dropped near")
        cli_test(drag_with_a_${spring}_ghost_far 0 ${lively} "ARGS=--\;${spring}" "DO=drag #token to #far" "SAW=token dropped far")
        cli_test(drag_with_a_${spring}_ghost_over_a_cover 1 ${lively} "ARGS=--\;${spring}" "DO=drag #token to #second" "SAW=token dropped in the second zone"
            "MATCH=covered by box #veil.*drag ... by X Y")
    endforeach()
    cli_test(drag_with_a_ghost_that_never_rests 1 ${lively} "ARGS=--\;wobble" "DO=drag #token to #zone" "SAW=token dropped in the zone"
        "MATCH=covered by text \"A token\".*drag ... by X Y")
    cli_test(drag_with_a_ghost_to_a_dot 1 ${lively} "DO=drag #token to #dot" "SAW=token dropped on the dot"
        "MATCH=covered by text \"A token\".*too small.*drag ... by X Y")
    cli_test(drag_with_a_ghost_to_one_that_dodges 0 ${lively} "DO=drag #token to #sly" "SAW=token dropped outside"
        "MATCH=note box #sly .*moved out of the way: let go where it was")
    cli_test(drag_under_its_own_panel 1 ${lively} "DO=drag #chip to #below" SAW= "MATCH=covered by box #panel.*drag ... by X Y")
    cli_test(drag_under_its_own_panel_that_grew 1 ${lively} "DO=drag #chip to #lower" "SAW=chip let go" "MATCH=covered by box #panel.*drag ... by X Y")
    cli_test(drag_by_a_grip 0 ${lively} "DO=drag #grip[0] to #bar[2]" "SAW=bar 0 dropped on bar 2")
    cli_test(drag_in_a_list_that_swaps 0 ${lively} "DO=drag #swap[0] to #swap[2]\; drag #swap[3] to #swap[1]" "SAW=order 1 2 0 3\;order 3 1 2 0")
    cli_test(drag_in_a_list_that_glides 0 ${lively} "ARGS=--\;glide" "DO=drag #swap[0] to #swap[2]" "SAW=order 1 2 0 3")
    cli_test(scroll_to_in_a_scrolling_parent 0 ${lively} "DO=scroll #inner to 8\; click #inner[8]" "SAW=inner 8")
    # The held row stays in its list, so at the end it can't follow the mouse any further. The app's own order is what counts.
    foreach(how still still-glide live live-glide)
        cli_test(drag_a_rank_${how}_0_to_2 0 ${lively} "ARGS=--\;${how}" "DO=drag #handle[0] to #rank[2]" "SAW=ranks 1 2 0")
        cli_test(drag_a_rank_${how}_2_to_0 0 ${lively} "ARGS=--\;${how}" "DO=drag #handle[2] to #rank[0]" "SAW=ranks 2 0 1")
        cli_test(drag_a_rank_${how}_0_to_1 0 ${lively} "ARGS=--\;${how}" "DO=drag #handle[0] to #rank[1]" "SAW=ranks 1 0 2")
        cli_test(drag_a_rank_${how}_1_to_2 0 ${lively} "ARGS=--\;${how}" "DO=drag #handle[1] to #rank[2]" "SAW=ranks 0 2 1")
    endforeach()
    cli_test(drag_with_a_fenced_ghost 0 ${lively} "ARGS=--\;fenced" "DO=drag #token to #edge" "SAW=token dropped on the edge")
    cli_test(drag_with_a_ghost_to_a_round_one 0 ${lively} "DO=drag #token to #round" "SAW=token dropped on the round one")
    cli_test(drag_with_a_ghost_to_a_strip 0 ${lively} "DO=drag #token to #strip" "SAW=token dropped on the strip")

    # An element stays the same one when its name changes.
    cli_test(double_click_renames 0 ${lively} "DO=double-click button \"Play\"\; click button \"Play\"" "SAW=Play clicked\;Pause clicked double\;Play clicked")
    cli_test(hover_renames 0 ${lively} "DO=click button \"Buy\"" "SAW=Buy it now clicked")

    cli_test(double_click_on_another_role 1 ${lively} "DO=double-click #morph" "SAW=Morph clicked" "MATCH=the first click of the two made it go away")

    # What happens in between.
    cli_test(waits_for_a_picture 0 ${lively} "DO=click button \"Load\"\; click button \"Loaded\"" "SAW=Load clicked\;picture loaded\;Loaded clicked")
    cli_test(closes_during_a_click 1 ${lively} "DO=click button \"Another\"\; click button \"Closer\"\; key a" "SAW=Another clicked"
        "MATCH=before the script was done.*during -c  click button \"Closer\"")
    cli_test(closes_during_a_drag 1 ${lively} "DO=drag button \"Closer\" to #plain" SAW= "MATCH=during -c  drag button \"Closer\"")
    cli_test(closes_while_typing 1 ${lively} "DO=type \"abc\" in edit \"Code\"" "SAW=code a\;code ab" "MATCH=during -c  type \"abc\"")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/control.test "type\t\"abc\\x07\\nfail 9\\x1b\" in #code\n")
    cli_test(control_characters_stay_in_a_line 1 ${tricky} SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/control.test "SAW=code a\;code ab\;code abc"
        "MATCH=control.test:1  type.t.abc.*untyped  \".x07.nfail 9.x1b\"")

    # What a user couldn't do either. SAW= : the app was told nothing.
    cli_test(sliding 0 ${tricky} SCRIPT=${scripts}/sliding.test "SAW=Slide clicked\;Slider clicked\;Springy clicked\;Springy clicked\;Springy clicked")
    cli_test(no_match 1 ${tricky} "DO=click button \"Gone\"" SAW= "MATCH=FAIL -c  click button \"Gone\"\n  no element matches")
    cli_test(name_of_a_control 1 ${tricky} "DO=click text \"Under\"" SAW= "MATCH=button \"Under\"")
    cli_test(two_matches 1 ${tricky} "DO=click button \"Twin\"" SAW= "MATCH=2 elements match.*\"Twin\" .10,220.*\"Twin\" .110,220")
    cli_test(disabled 1 ${tricky} "DO=click button \"Off\"" SAW= "MATCH=\n  disabled")
    cli_test(covered 1 ${tricky} "DO=click button \"Under\"" SAW= "MATCH=covered by box #sheet")
    cli_test(covered_by_a_nameless_box 1 ${tricky} "DO=click button \"Nameless\"" SAW= "MATCH=covered by box.*tricky.c:[0-9]+")
    cli_test(passthrough 1 ${tricky} "DO=click button \"Ghost\"" SAW= "MATCH=the mouse goes through it")
    cli_test(transparent 1 ${tricky} "DO=click #faint" SAW= "MATCH=fully transparent")
    cli_test(no_size 1 ${tricky} "DO=click #flat" SAW= "MATCH=has no size")
    cli_test(outside 1 ${tricky} "DO=click button \"Away\"" SAW= "MATCH=outside the window")
    cli_test(card_with_a_disabled_button 1 ${tricky} "DO=click #offer" SAW= "MATCH=button \"Buy\" disabled")
    cli_test(vanishes 1 ${tricky} "DO=click button \"Shy\"" SAW= "MATCH=went away.*mouse")
    cli_test(dodges 1 ${tricky} "DO=click button \"Dodger\"" SAW= "MATCH=moved away.*mouse")
    cli_test(covered_when_hovered 1 ${tricky} "DO=click button \"Popup\"" SAW= "MATCH=covered by box #popup")
    cli_test(endless 0 ${tricky} "ARGS=--\;endless" "DO=click button \"Slide\"" "SAW=Slide clicked" "MATCH=passed.*still animating" "NOT_MATCH=animating.*animating")
    cli_test(never_still 1 ${tricky} "ARGS=--\;endless" "DO=click button \"Runner\"" SAW= "MATCH=never stops moving")
    cli_test(ends_during_a_command 1 ${tricky} "ARGS=--\;quit" "DO=click button \"End\"" "SAW=End clicked" "MATCH=after the last command.*during -c  click button \"End\"")
    cli_test(crashes_during_a_command 2 ${tricky} "ARGS=--\;crash" "DO=click button \"End\"" "SAW=End clicked" "MATCH=crashed.*during -c  click button \"End\"")

    # What the app shows. A check that isn't true takes 5 real seconds.
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/states.test [=[
expect button "Save" disabled
expect #name value ""
type "Ada" in #name
expect edit "Name" focused
expect button "Save" enabled
expect #name value "Ada"
expect #name contains "da"
expect checkbox "News" unchecked
click checkbox "News"
expect checkbox "News" checked
expect list-item "Chosen" selected
expect slider "Volume" value "0"
click slider "Volume"
expect slider "Volume" value "50"
expect progress "Copying" value "2.5"
expect button "Delete" count 3
expect button "Delete" in #todo[1]
expect #todo[1] contains "Todo 1"
expect list-item "Row 3" in #rows
expect #rows contains "Row 3"
]=])
    cli_test(states 0 ${form} SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/states.test PICTURE=none)
    cli_test(waits_for_a_timer 0 ${form} "DO=click button \"Later\"\; expect text \"Arrived\"")
    cli_test(gone_after_delete 0 ${form} "DO=click button \"Delete\" in #todo[1]\; expect #todo[1] gone\; expect text \"Deleted\"\; expect text \"Deleted\" gone\; expect button \"Delete\" count 2"
        "NOT_MATCH=never there")
    cli_test(gone_needs_a_sighting 1 ${form} "DO=expect text \"Deletd\" gone"
        "MATCH=\n  was never there: is the target right. For something that should never appear, use absent\n")
    cli_test(gone_but_still_there 1 ${form} "DO=expect #todo[0] gone" "MATCH=\n  it is still there\n  found    box #todo.0.")
    cli_test(gone_but_scrolled_away 1 ${form} "DO=expect #few[12] gone" "MATCH=still there, only out of sight\n  found    button \"Few 12\" #few.12.")
    cli_test(absent 0 ${form} "DO=expect text \"Error\" absent\; expect link count 0"
        "MATCH=note it was never there in this test.*: expect text \"Error\" absent.*: expect link count 0")
    cli_test(absent_after_it_was_there 0 ${form} "DO=click button \"Delete\" in #todo[1]\; expect #todo[1] absent" "NOT_MATCH=there in this|there after")
    # absent looks once. What an action brings later is missed, so it says that; not when time went by, or without an action before it.
    set(once "note absent looked only once, right after the action")
    cli_test(absent_right_after_an_action 0 ${form} "DO=click button \"Later\"\; expect text \"Arrived\" absent" "MATCH=${once}[^\n]*wait 3[^\n]*: expect text \"Arrived\" absent")
    cli_test(absent_after_a_wait 1 ${form} "DO=click button \"Later\"\; wait 3\; expect text \"Arrived\" absent" "MATCH=\n  it is there. absent looks at once" "NOT_MATCH=${once}")
    cli_test(absent_after_a_wait_or_a_look 0 ${form} "DO=expect text \"Nope\" absent\; click button \"Plus\"\; wait 3\; expect text \"Nope\" absent\; click button \"Plus\"\; expect #name\; expect text \"Nope\" absent"
        "NOT_MATCH=${once}")
    cli_test(absent_does_not_wait 1 ${form} "DO=click button \"Delete\" in #todo[1]\; expect text \"Deleted\" absent"
        "MATCH=\n  it is there. absent looks at once: for what should leave, use gone\n  found    text \"Deleted\"")
    cli_test(absent_but_there 1 ${form} "DO=expect button \"Save\" absent" "MATCH=\n  it is there. absent looks at once[^\n]*\n  found    button \"Save\" #save disabled")
    cli_test(absent_with_a_long_list 0 ${form} "DO=expect #row[4000] absent\; expect #row[4001] absent"
        "MATCH=note rows of a long list that are out of view aren't looked for, so this proves nothing about them: expect #row.4000. absent.*nothing about them: expect #row.4001. absent")
    cli_test(gone_with_a_long_list 0 ${form} "DO=expect #row[3]\; scroll #rows 3000\; expect #row[3] gone\; expect #row[3] count 0"
        "MATCH=proves nothing about them: expect #row.3. gone.*proves nothing about them: expect #row.3. count 0")
    cli_test(gone_but_always_transparent 1 ${form} "DO=expect text \"Faint\" gone" "MATCH=\n  it is there, but fully transparent, and was so all the time\n  found    text \"Faint\"")
    cli_test(absent_when_transparent 0 ${form} "DO=expect text \"Faint\" absent")
    function(not_so name expect)   # expect fails on form, and says these things in this order
        list(JOIN ARGN ".*" says)
        string(REPLACE "[" "." says "${says}")
        string(REPLACE "]" "." says "${says}")
        cli_test(not_${name} 1 ${form} "DO=expect ${expect}" "MATCH=FAIL -c  expect .*${says}.*\n  picture  bare-test/cmd-1.png\n" PICTURE=bare-test/cmd-1.png)
    endfunction()
    not_so(visible "text \"Saved\"" "\n  no element matches\n" "near     text")
    not_so(visible_in_a_long_list "#row[4000]" "\n  no element matches\n  a long list has only the rows in view. If its number is its place in the list, write this in the line before: scroll #rows to 4000\n")
    not_so(visible_in_a_long_list_by_name "list-item \"Row 4000\"" "\n  no element matches\n  a long list has only the rows in view. If it is one of them, write this in the line before, with its place from 0: scroll #rows to N\n")
    cli_test(click_in_a_long_list 1 ${form} "DO=click #row[4000]" "MATCH=\n  no element matches\n  a long list has only the rows in view. If its number is its place in the list, write this in the line before: scroll #rows to 4000\n")
    cli_test(scrolled_to_in_a_long_list 0 ${form} "DO=scroll #rows to 4000\; expect #row[4000]\; expect list-item \"Row 4000\"")
    cli_test(a_strip_is_not_visible 1 ${form} "DO=scroll #few 38\; expect button \"Few 0\"" "MATCH=\n  only a [0-9.]+ px strip of it is in view. A hover")
    cli_test(half_is_visible 0 ${form} "DO=scroll #few 20\; expect button \"Few 0\"")
    not_so(visible_scrolled "button \"Few 12\"" "\n  it is out of sight. A hover of it" "found    button \"Few 12\"")
    not_so(visible_transparent "text \"Faint\"" "\n  it is fully transparent\n" "found    text \"Faint\"")
    not_so(visible_twice "button \"Delete\"" "\n  3 elements match" "match    button \"Delete\" " "   ! write button \"Delete\" in box #todo[0]\n")
    not_so(named_so "text \"Plus\"" "no element matches\n  instead  button \"Plus\" #plus" "write button and that name")
    not_so(in_nothing "button \"Delete\" in #todo[7]" "no element matches what follows in\n" "near     box #todo[")
    not_so(in_there "button \"Plus\" in #todo[1]" "no element matches in there, only elsewhere\n  found    button \"Plus\"")
    not_so(checked "checkbox \"News\" checked" "\n  found    checkbox \"News\" unchecked")
    not_so(checked_mixed "checkbox \"Some\" checked" "\n  found    checkbox \"Some\" mixed")
    not_so(unchecked_mixed "checkbox \"Some\" unchecked" "\n  found    checkbox \"Some\" mixed")
    not_so(checked_text "text \"Todo 0\" checked" "\n  it isn't checked. If it can be" "found    text \"Todo 0\"")
    not_so(unchecked_text "text \"Todo 0\" unchecked" "\n  only a checkbox and a radio can be unchecked" "found    text \"Todo 0\"")
    not_so(selected "list-item \"Other\" selected" "\n  it isn't selected\n  found    list-item \"Other\"")
    not_so(selected_button "#plus selected" "\n  it isn't selected. Items")
    not_so(focused "#name focused" "\n  it doesn't have the focus\n  found    edit \"Name\"" "focus    nothing has it")
    not_so(enabled "#save enabled" "\n  found    button \"Save\" #save disabled")
    not_so(enabled_text "text \"Todo 0\" enabled" "\n  nothing shows that it can be used")
    cli_test(failure_without_near 1 ${form} "DO=expect #name focused" "NOT_MATCH=near ")
    not_so(disabled "#plus disabled" "\n  it isn't disabled\n  found    button \"Plus\"")
    not_so(disabled_for_screen_readers "button \"Dim\" disabled" "clicks still go through" "found    button \"Dim\" disabled.")
    not_so(value "slider \"Volume\" value \"5\"" "\n  found    slider \"Volume\" 0 .0..100.")
    not_so(value_empty "#name value \"Ada\"" "found    edit \"Name\" #name")
    not_so(value_text "text \"Todo 0\" value \"Todo 0\"" "\n  it has no value. The text in it is its name")
    not_so(contains "#todo[1] contains \"Todo 2\"" "\n  that text isn't in it\n  found    box #todo[1]" "in it    text \"Todo 1\"")
    not_so(contains_its_label "#name contains \"Name\"" "\n  that text isn't in it\n")
    not_so(count "button \"Delete\" count 2" "\n  3 elements match\n  found    button \"Delete\"" "a long list has only")
    not_so(count_none "button \"Delette\" count 2" "\n  0 elements match\n" "near     button \"Delete\"")
    cli_test(password_value 1 ${form} "DO=expect edit \"Secret\" value \"hunter2\"" "MATCH=a password field never shows its value" "NOT_MATCH=found[^\n]*hunter")
    cli_test(password_contains 1 ${form} "DO=expect edit \"Secret\" contains \"hunter\"" "MATCH=a password field never shows its value" "NOT_MATCH=found[^\n]*hunter")
    cli_test(failure_text 1 ${form} SCRIPT=${scripts}/failure.test SAME=${CMAKE_CURRENT_SOURCE_DIR}/expected/failure.txt PICTURE=bare-test/failure-3.png)
    cli_test(failure_text_of_a_click 1 ${tricky} "DO=hover button \"Off\"\; key a" SAW= PICTURE=bare-test/cmd-1.png
        "MATCH=\n  disabled\n  found    button \"Off\" disabled [^\n]*\n  picture  bare-test/cmd-1.png\n$")
    cli_test(no_place_for_the_picture 1 ${form} "DO=click #save" BLOCK=ON "MATCH=\n  picture  none: can't write bare-test/cmd-1.png\n")
    set(seen APP=$<TARGET_FILE:app_seen>)
    foreach(name Exact:exact Round:round Offset:offset Scaled:scaled Nested:nest Clipped:patch)
        string(REPLACE ":" ";" name ${name})
        list(GET name 1 by)
        list(GET name 0 name)
        cli_test(covered_${name} 1 ${seen} "DO=expect button \"${name}\"" "MATCH=\n  covered by box #${by} [^\n]*\n  found    button \"${name}\"")
    endforeach()
    set(uncovered)
    foreach(name Partly Through Corner Front Pale Cut Two Glass Picture)
        string(APPEND uncovered "expect button \"${name}\"\n")
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/uncovered.test "${uncovered}expect #parent\nexpect #tall\n")
    cli_test(uncovered 0 ${seen} SCRIPT=${CMAKE_CURRENT_BINARY_DIR}/uncovered.test)
    cli_test(covered_nameless 1 ${tricky} "DO=expect button \"Nameless\"" "MATCH=\n  covered by box [^\n]* from tricky.c:[0-9]+\n")
    cli_test(covered_popup 1 ${tricky} "DO=hover button \"Popup\"\; expect button \"Popup\"" "MATCH=\n  covered by box #popup ")
    cli_test(covered_in_the_tree 0 ${seen} WORD=tree "MATCH=button \"Exact\" [^\n]*   ! covered by box #exact .*button \"Partly\" [^!]*\n" "NOT_MATCH=(Partly|Through|Corner|Front|Pale|Cut|Two|Glass|Picture)\" [^\n]*covered")
    cli_test(one_of_three_is_seen 0 ${seen} "DO=expect text \"ok\"\; expect text \"ok\" count 1")
    cli_test(unseen_are_marked 1 ${seen} "DO=expect text \"both\"" "MATCH=\n  3 elements match.*\n  match    text \"both\" .50,220 [^\n]*   ! fully transparent")
    cli_test(enabled_by_a_role 0 ${seen} "DO=expect #tile enabled\; expect button \"Two\" enabled")
    cli_test(enabled_box 1 ${seen} "DO=expect #plain enabled" "MATCH=\n  nothing shows that it can be used")
    cli_test(enabled_list 1 ${seen} "DO=expect list \"Things\" enabled" "MATCH=\n  nothing shows that it can be used")
    cli_test(near_is_the_id_first 1 ${seen} "DO=expect box #mark[1] \"Ocean\"" "MATCH=\n  no element matches\n  near     box #mark.1. ")
    cli_test(editor_value 0 ${seen} "DO=type \"one\" in #code\; key Enter\; type \"two\"\; expect #code value \"one\\ntwo\"\; expect #code contains \"one\"\; expect #code contains \"two\"\; expect #filled value \"alpha\\nbeta\"")
    cli_test(editor_value_is_not_a_line 1 ${seen} "DO=type \"one\" in #code\; key Enter\; type \"two\"\; expect #code value \"two\"" "MATCH=\n  found    edit \"Code\" #code value \"one.ntwo\" focused")
    cli_test(absent_but_flashed 0 ${seen} "DO=click button \"Flash\"\; expect text \"Oops\" absent"
        "MATCH=note it was there after the last command and went away: use gone if that is right: expect text \"Oops\" absent")
    cli_test(absent_but_flashed_at_the_start 0 ${seen} "ARGS=--\;flash" "DO=expect text \"Oops\" absent" "MATCH=note it was there after the start and went away: use gone if that is right: expect text")
    # A row that is only scrolled away isn't gone, and the report says so whatever its ID is.
    set(rows APP=$<TARGET_FILE:app_rows>)
    set(blind "proves nothing about them: expect")
    foreach(row "names #fruit-3" "sorted #row[996]" "far #row[5003]")
        string(REGEX MATCH "^[a-z]+" how "${row}")
        string(REGEX REPLACE "^[a-z]+ " "" row "${row}")
        string(REGEX REPLACE "[][]" "." any "${row}")
        cli_test(row_${how}_gone 0 ${rows} "ARGS=--\;${how}" "DO=expect ${row}\; scroll #rows 3000\; expect ${row} gone\; expect ${row} absent\; expect ${row} count 0"
            "MATCH=${blind} ${any} gone.*${blind} ${any} absent.*${blind} ${any} count 0")
    endforeach()
    cli_test(row_by_name_gone 0 ${rows} "DO=expect list-item \"fruit-996\"\; scroll #rows 3000\; expect list-item \"fruit-996\" gone" "MATCH=${blind} list-item")
    cli_test(gone_outside_the_list 0 ${rows} "DO=click button \"Close\"\; expect button \"Close\" gone" "MATCH=${blind} button \"Close\" gone")
    # What was outside the list can be in the part of it that nobody saw.
    cli_test(gone_but_a_row_reads_the_same 0 ${rows} "ARGS=--\;moved" "DO=expect text \"Zoe\"\; click button \"Dismiss\"\; expect text \"Zoe\" gone\; expect text \"Zoe\" absent\; expect text \"Zoe\" count 0\; scroll #rows to 900\; expect text \"Zoe\""
        "MATCH=${blind} text \"Zoe\" gone.*${blind} text \"Zoe\" absent.*${blind} text \"Zoe\" count 0")
    cli_test(gone_but_moved_into_the_list 0 ${rows} "ARGS=--\;moved" "DO=expect #task[5]\; click button \"Dismiss\"\; expect #task[5] gone\; scroll #rows to 900\; expect #task[5]"
        "MATCH=${blind} #task.5. gone")
    cli_test(gone_without_a_list 0 ${rows} "ARGS=--\;none" "DO=expect text \"Nope\" absent" "NOT_MATCH=long list")
    cli_test(row_far_hint 1 ${rows} "ARGS=--\;far" "DO=click #row[5900]"
        "MATCH=\n  a long list has only the rows in view, and this may be another: scroll #rows by pixels, as in scroll #rows 500, or filter it\n" "NOT_MATCH=scroll #rows to")
    cli_test(row_named_hint 1 ${rows} "ARGS=--\;names" "DO=click #fruit-900" "MATCH=\n  a long list has only the rows in view, and this may be another")
    cli_test(twins_that_compete 1 ${seen} "DO=click text \"both\"" "MATCH=\n  2 elements match[^\n]*\n  match    text \"both\" .10,220 [^\n]*\n  match    text \"both\" .90,220 " "NOT_MATCH=transparent|one of 3")
    cli_test(twins_all_transparent 1 ${seen} "DO=click text \"ok\" in #mark[0]" "MATCH=\n  it is fully transparent\n")
    if(BARE_BUILD_EXAMPLES)
        cli_test(row_hint_without_an_id 1 APP=$<TARGET_FILE_DIR:bare_cli>/editor${CMAKE_EXECUTABLE_SUFFIX} "DO=click #row[1169]"
            "MATCH=\n  a long list has only the rows in view, and this may be another: scroll it by pixels on a row, as in scroll #row.0. 500\n  or give the list an .id: if the row's number is its place in it, scroll #ID to 1169 gets there\n")
        cli_test(row_of_a_filtered_list 0 APP=$<TARGET_FILE_DIR:bare_cli>/editor${CMAKE_EXECUTABLE_SUFFIX}
            "DO=type \"man\" in edit \"Type to filter 5,000 rows\"\; scroll text \"mango 11\" 2160\; expect #row[1169]\; scroll #row[1169] -2160\; expect #row[1169] gone\; expect #row[1169] absent\; expect #row[1169] count 0"
            "MATCH=${blind} #row.1169. gone.*${blind} #row.1169. absent.*${blind} #row.1169. count 0")
        cli_test(twin_in_a_strip 1 APP=$<TARGET_FILE_DIR:bare_cli>/scroll${CMAKE_EXECUTABLE_SUFFIX} "ARGS=--size\;1200x260" "DO=click text \"Card 1\"" "MATCH=\n  [0-9]+ elements match, and it must be one")
    endif()

    # What an action means mustn't depend on where something is scrolled to.
    foreach(twin "Away:out of sight" "Covered:covered by box #lid")
        string(REPLACE ":" ";" twin "${twin}")
        list(GET twin 1 mark)
        list(GET twin 0 twin)
        set(at "button \"${twin}\"")
        set(n 0)
        foreach(do "click ${at}" "double-click ${at}" "right-click ${at}" "hover ${at}" "scroll ${at} 10" "scroll ${at} to 1" "drag ${at} by 5 5" "drag ${at} to #free"
                "drag #free to ${at}" "type \"x\" in edit \"${twin} field\"")
            math(EXPR n "${n} + 1")
            cli_test(twin_${twin}_${n} 1 ${rows} "DO=${do}" "MATCH=\n  2 elements match, and it must be one.*   ! ${mark}")
        endforeach()
        cli_test(twin_${twin}_expect 0 ${rows} "DO=expect ${at}")
    endforeach()
    cli_test(twin_transparent 0 ${rows} "DO=click button \"Clear\"\; drag #free to button \"Clear\"\; type \"x\" in edit \"Clear field\"\; expect edit \"Clear field\" value \"x\"")
    cli_test(near_is_the_id_out_of_view 1 ${form} "DO=expect button \"Nope\" #few[12]" "MATCH=\n  near     button \"Few 12\" #few.12. [^\n]*   ! out of sight\n")
    set(loader APP=$<TARGET_FILE:app_loader>)
    cli_test(loader 0 ${loader} "DO=expect text \"Loading\"\; expect text \"Loaded 42\"\; expect text \"Loading\" gone" MATCH=passed)
    cli_test(loader_asleep 0 ${loader} "ARGS=--\;still" "DO=expect text \"Loaded 42\"" MATCH=passed)

    # What Bare says about the app.
    set(mistake APP=$<TARGET_FILE:app_mistake>)
    cli_test(mistake_fails 1 ${mistake} "ARGS=--\;duplicate" "MATCH=FAIL the app\n  mistake in the app: duplicate element id at [^\n]*mistake.c:[0-9]+ .first used at [^\n]*mistake.c:[0-9]+")
    cli_test(mistake_after_a_click 1 ${mistake} "ARGS=--\;later" "DO=expect #go\; click #go\; expect text \"Hello\""
        "MATCH=FAIL -c  click #go\n  mistake in the app: duplicate element id .*\n  after    expect #go\n  picture  bare-test/cmd-2.png")
    cli_test(mistake_unclosed 1 ${mistake} "ARGS=--\;unclosed" "MATCH=mistake in the app: container opened at .*mistake.c:[0-9]+ was never closed"
        "NOT_MATCH=never closed.*never closed")
    cli_test(mistake_outside 1 ${mistake} "ARGS=--\;outside" "MATCH=mistake in the app: bare_text at .*mistake.c:[0-9]+ called outside a frame")
    foreach(what input paragraph visible editor)
        cli_test(mistake_outside_${what} 1 ${mistake} "ARGS=--\;outside-${what}" "MATCH=mistake in the app: bare_${what} at .*mistake.c:[0-9]+ called outside a frame")
    endforeach()
    cli_test(mistake_after_many_notes 1 ${mistake} "ARGS=--\;many" "DO=click #go\; expect text \"Hello\"" "MATCH=mistake in the app: duplicate element id")
    # An app can ask bare_picture_failed, so this is no mistake.
    cli_test(picture_is_a_note 0 ${mistake} "ARGS=--\;picture" "DO=wait 6\; expect text \"Hello\"" "MATCH=note bare: bare_picture: can't open \"no/such.png\"" "NOT_MATCH=can't open.*can't open")
    cli_test(broken_picture_is_a_note 0 ${mistake} "ARGS=--\;broken" "MATCH=note bare: bare_picture: can't decode ")
    cli_test(mistake_image 1 ${mistake} "ARGS=--\;image" "MATCH=mistake in the app: bare_image_load: can't load \"no/such.png\"")
    cli_test(mistake_font 1 ${mistake} "ARGS=--\;font" "MATCH=mistake in the app: bare_font_load: can't read \"no/such.ttf\"")
    cli_test(harmless_notes_pass 0 ${mistake} "ARGS=--\;harmless" "DO=expect text \"Hello\"" "MATCH=passed.*note bare: bare_image_free: image 12345 isn't alive")

    if(WIN32)
        target_link_libraries(app_home PRIVATE shell32)   # SHGetFolderPath
    endif()
    # The user's files. The app writes into every folder that a variable leads to, and links to the real home from there.
    set(home APP=$<TARGET_FILE:app_home> REAL_HOME=ON)
    foreach(name HOME USERPROFILE APPDATA LOCALAPPDATA XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME XDG_STATE_HOME)
        string(APPEND new "${name} is new\\;")
        list(APPEND real "${name} is real")
    endforeach()
    string(APPEND new "wrote 8 files and more\\;wrote in 6 usual folders\\;Documents is new")
    string(REPLACE ";" "\\;" real "${real}")
    cli_test(profile 0 ${home} "ARGS=--\;write" "SAW=${new}" MATCH=passed "NOT_MATCH=couldn't delete")
    cli_test(profile_of_a_crash 2 ${home} "ARGS=--\;write\;crash" "SAW=${new}" MATCH=crashed)
    cli_test(profile_of_a_timeout 2 ${home} "ARGS=--timeout\;10\;--\;write\;hang" "SAW=${new}" "MATCH=timed out")
    cli_test(profile_when_interrupted 2 ${home} "LAUNCH=${launch}\;interrupt" "ARGS=--\;write\;hang" "SAW=${new}" MATCH=interrupted)
    cli_test(profile_kept 0 ${home} "ARGS=--keep-profile\;--" "SAW=${real}" MATCH=passed)

    # Whole apps, as a user would test them.
    if(BARE_BUILD_EXAMPLES)
        set(examples $<TARGET_FILE_DIR:bare_cli>)
        foreach(name widgets editor scroll windows)
            cli_test(example_${name} 0 APP=${examples}/${name}${CMAKE_EXECUTABLE_SUFFIX} SCRIPT=${scripts}/${name}.test MATCH=^passed)
        endforeach()
        add_test(NAME cli_same_50_times COMMAND ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DAPP=${examples}/editor${CMAKE_EXECUTABLE_SUFFIX}
                 -DSCRIPT=${scripts}/editor.test -DCOUNT=50 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli/same -P ${CMAKE_CURRENT_SOURCE_DIR}/same.cmake)
        set_tests_properties(cli_same_50_times PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
    endif()

    # What is on the desktop meanwhile.
    if(WIN32)
        add_executable(test_unseen_win32 test_unseen_win32.c)
        target_compile_options(test_unseen_win32 PRIVATE ${BARE_WARNINGS})
        target_link_libraries(test_unseen_win32 PRIVATE user32)
        if(MSVC)
            target_compile_definitions(test_unseen_win32 PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
        if(BARE_BUILD_EXAMPLES)
            foreach(name widgets windows)
                add_test(NAME unseen_${name} COMMAND test_unseen_win32 0 0 $<TARGET_FILE:bare_cli> test ${examples}/${name}.exe ${scripts}/${name}.test)
                list(APPEND unseen unseen_${name})
            endforeach()
        endif()
        add_test(NAME unseen_rude COMMAND test_unseen_win32 2 2 $<TARGET_FILE:bare_cli> test $<TARGET_FILE:app_rude>)
        set_tests_properties(unseen_rude ${unseen} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
        add_executable(test_desktop_win32 test_desktop_win32.c)
        target_compile_options(test_desktop_win32 PRIVATE ${BARE_WARNINGS})
        target_link_libraries(test_desktop_win32 PRIVATE user32)
        if(MSVC)
            target_compile_definitions(test_desktop_win32 PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
        add_test(NAME one_hidden_desktop COMMAND test_desktop_win32 $<TARGET_FILE:bare_cli> test $<TARGET_FILE:app_form> -c "expect #save")
        set_tests_properties(one_hidden_desktop PROPERTIES TIMEOUT 60)
    endif()

    # bare tree
    if(BARE_BUILD_EXAMPLES)
        cli_test(tree 0 APP=$<TARGET_FILE_DIR:bare_cli>/widgets${CMAKE_EXECUTABLE_SUFFIX} WORD=tree SAME=${CMAKE_CURRENT_SOURCE_DIR}/expected/widgets.txt PICTURE=none)
    endif()
    cli_test(tree_password 0 ${form} WORD=tree "DO=type \"swordfish\" in edit \"Secret\"" "MATCH=edit \"Secret\" focused " "NOT_MATCH=hunter\;swordfish")
    cli_test(tree_after_commands 0 ${form} WORD=tree "DO=click checkbox \"News\"" "MATCH=checkbox \"News\" checked " NOT_MATCH=passed)
    cli_test(tree_after_a_failure 1 ${form} WORD=tree "DO=click #sav" "MATCH=FAIL -c  click #sav\n  no element matches\n  near     button \"Save\" #save" NOT_MATCH=Plus)
    cli_test(tree_of_a_mistake 1 ${mistake} WORD=tree "ARGS=--\;duplicate" "MATCH=button \"One\" #same .*button \"Two\" #same .*FAIL the app\n  mistake in the app: duplicate")
    cli_test(tree_in_a_test 0 ${mistake} "DO=tree\; click #go" "MATCH=TREE -c  tree\n  text \"Hello\" [^\n]*\n  button \"Go\" #go ")
    cli_test(tree_all 0 ${form} WORD=tree ARGS=--all "MATCH=\n  .box. [^\n]*   from form.c:[0-9]+\n.*button \"Save\" #save")
    cli_test(tree_all_marks_the_layout 0 ${form} WORD=tree "ARGS=--all\;--size\;120x90" "MATCH=\n *[^\n]*   ! clipped [0-9]+%")
    cli_test(tree_leaves_the_layout_to_all 0 ${form} WORD=tree "ARGS=--size\;120x90" "NOT_MATCH=! clipped\;! cut\;! overflows")
    cli_test(tree_says_what_is_hidden 0 ${form} WORD=tree "MATCH=text \"Faint\" [^\n]*! fully transparent.*button \"Few 12\"|button \"Few 12\"[^\n]*! out of sight.*text \"Faint\"")
    cli_test(tree_takes_no_script 2 ${never} WORD=tree ARGS=some.test "MATCH=commands after -c")
    cli_test(all_is_for_tree 2 ${never} ARGS=--all "MATCH=unknown option --all")

    # The examples of docs/TESTING.md
    if(BARE_BUILD_EXAMPLES)
        foreach(name night signup save lines)
            if(name STREQUAL "lines")
                set(what -DLINES=ON)
            else()
                set(what -DNAME=${name})
            endif()
            add_test(NAME docs_${name} COMMAND ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DDOC=${PROJECT_SOURCE_DIR}/docs/TESTING.md
                     -DBIN=$<TARGET_FILE_DIR:bare_cli> -DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX} "-DSHOWS=night signup save" ${what}
                     -DWORK=${CMAKE_CURRENT_BINARY_DIR}/docs/${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/docs.cmake)
            set_tests_properties(docs_${name} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
        endforeach()
    endif()

    # The pages for agents. guide.cmake says how one is written. The file, and how many lines and bytes it may have.
    include(${CMAKE_CURRENT_SOURCE_DIR}/guide.cmake)
    bare_check_page("agents please read this file and do what it tells.md" 600 32768)
    file(GLOB_RECURSE topics CONFIGURE_DEPENDS RELATIVE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/docs/agents/*.md)
    foreach(page IN LISTS topics)
        bare_check_page("${page}" 200 0)
    endforeach()
    bare_check_page(tests/guide/sample.md 200 0)

    # What must fail, and what has to be said, with the page's line.
    bare_check_page(tests/guide/refused.md 200 0)
    set_tests_properties(guide_fails PROPERTIES PASS_REGULAR_EXPRESSION "FAIL refused\\.md:21  expect text .Ho..*refused\\.md: its script fails")
    set_tests_properties(guide_notes PROPERTIES PASS_REGULAR_EXPRESSION "refused\\.md: it passes with a note")
    bare_check_page(tests/guide/broken.md 200 0 BROKEN)
    set_tests_properties(guide_broken PROPERTIES PASS_REGULAR_EXPRESSION "broken\\.md[:(]12[^\n]*error")
    set_tests_properties(guide_broken_pieces PROPERTIES PASS_REGULAR_EXPRESSION "broken\\.md[:(]40[^\n]*error")

    foreach(name no_script another_script script_alone misspelt_script misspelt_script_name misspelt_after_one checks_nothing
            main_without_a_name main_outside unknown_word unknown_word_script c_with_an_include c_with_a_call c_within_a_line
            unknown_wildcard code_and_a_comment code_and_a_link name_of_a_program program_not_c same_name_twice same_name_on_two_pages unclosed
            unclosed_comment fence_not_at_start unknown_name unknown_name_in_code unknown_option dead_link dead_link_reference dead_link_of_a_name
            link_outside link_with_a_space link_other_case dead_anchor dead_anchor_there a_line_too_many a_byte_too_many just_fits)
        list(APPEND guide_cases text_${name})
    endforeach()
    foreach(name IN LISTS guide_cases ITEMS extracts_exactly runs_in_an_empty_folder)
        string(REGEX REPLACE "^text_" "" case ${name})
        add_test(NAME guide_${name} COMMAND ${CMAKE_COMMAND} -DCASE=${case} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/guide/cases/${case}
                 -DBUILT=${CMAKE_CURRENT_BINARY_DIR}/guide/sample.c -DBARE=$<TARGET_FILE:bare_cli>
                 -DSAVER=$<TARGET_FILE:guide_saver>
                 -DSCRIPT=${CMAKE_CURRENT_BINARY_DIR}/guide/saver/sample.md -P ${CMAKE_CURRENT_SOURCE_DIR}/guide_bad.cmake)
        set_tests_properties(guide_${name} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60)
    endforeach()

    # bare cc: the hints after a failed build. test_cc has the output of all three compilers in files, the others ask the compiler of this
    # build. A failed build of the folder's own files is no failure of a test, so they aren't targets.
    set(tool ${PROJECT_SOURCE_DIR}/tools/bare)
    add_executable(test_cc test_cc.c ${tool}/advice.c ${tool}/alike.c ${tool}/around.c ${tool}/errors.c ${tool}/mixup.c ${tool}/names.c ${tool}/source.c
                   ${tool}/spawn_$<IF:$<BOOL:${WIN32}>,win32,posix>.c)
    add_executable(fake_cc apps/fake_cc.c)
    set_target_properties(fake_cc PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
    foreach(name test_cc fake_cc)
        target_compile_options(${name} PRIVATE ${BARE_WARNINGS})
        if(MSVC)
            target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
    endforeach()
    if(WIN32)
        target_link_libraries(test_cc PRIVATE user32 shell32 advapi32)
    endif()
    add_test(NAME cc_messages COMMAND test_cc ${CMAKE_CURRENT_BINARY_DIR}/cc_messages.txt WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/cc)

    bare_app_options(options)
    if(MSVC)
        list(APPEND options /std:c11)
    else()
        list(APPEND options -std=gnu11)
    endif()
    if(APPLE AND CMAKE_OSX_SYSROOT)   # else its compiler finds no <stdlib.h>: CMake adds this by itself for a target only
        list(APPEND options -isysroot "${CMAKE_OSX_SYSROOT}")
    endif()
    string(REPLACE ";" "\\;" options "${options}")
    set(cc ${CMAKE_COMMAND} -DBARE=$<TARGET_FILE:bare_cli> -DFAKE=$<TARGET_FILE:fake_cc> -DHEADER=${PROJECT_SOURCE_DIR}/include/bare.h
        -DCOMPILER=${CMAKE_C_COMPILER} -DID=${CMAKE_C_COMPILER_ID} "-DOPTIONS=${options}")
    if(MSVC)   # its compiler finds no header by itself
        set(variables ${CMAKE_CURRENT_BINARY_DIR}/cc_variables.cmake)
        add_test(NAME cc_variables COMMAND ${CMAKE_COMMAND} -DSETUP=${variables} "-DVCVARS=${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build/vcvars64.bat"
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/cc.cmake)
        set_tests_properties(cc_variables PROPERTIES FIXTURES_SETUP cc_variables)
        list(APPEND cc -DVARIABLES=${variables})
    endif()
    foreach(name fine theme fields other_kind input style no_address no_struct unknown constants events raylib imgui condition to_bool assign own mixed mixed_color callback number brackets label headers obeyed)
        add_test(NAME cc_${name} COMMAND ${cc} -DCASE=${name} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cc/${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/cc.cmake)
        set_tests_properties(cc_${name} PROPERTIES FIXTURES_REQUIRED cc_variables TIMEOUT 120)
    endforeach()
    foreach(name exit_codes arguments not_started no_header usage)
        add_test(NAME cc_${name} COMMAND ${cc} -DWHAT=${name} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cc/${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/cc.cmake)
        set_tests_properties(cc_${name} PROPERTIES FIXTURES_REQUIRED cc_variables TIMEOUT 60)
    endforeach()

    # bare_add_app: what must not build, and what must. They are built in this folder, so one after the other. A failed build alone would
    # prove little: the error has to be in that file.
    set(wrong wrong_padding wrong_return)
    if(NOT MSVC)   # it only warns about the colour (the option for an error stops .opacity = 0.5 too), and checks no format of bare_fmt
        list(APPEND wrong wrong_color wrong_format)
    endif()
    foreach(name IN LISTS wrong ITEMS slips)
        bare_add_app(app_${name} apps/${name}.c)
        set_target_properties(app_${name} PROPERTIES EXCLUDE_FROM_ALL ON RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
        add_test(NAME app_${name} COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR} --config $<CONFIG> --target app_${name})
        set_tests_properties(app_${name} PROPERTIES RESOURCE_LOCK build ENVIRONMENT "LC_ALL=C" TIMEOUT 300)
    endforeach()
    foreach(name IN LISTS wrong)
        set_tests_properties(app_${name} PROPERTIES PASS_REGULAR_EXPRESSION "${name}\\.c[^\n]*error")
    endforeach()

    # An app that isn't made with bare_add_app gets no warning that it didn't get before.
    if(MINGW AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
        add_executable(app_old_formats EXCLUDE_FROM_ALL apps/old_formats.c)
        set_target_properties(app_old_formats PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/apps)
        target_link_libraries(app_old_formats PRIVATE bare)
        target_compile_options(app_old_formats PRIVATE -Wall -Wextra -Werror=format)
        add_test(NAME app_old_formats COMMAND ${CMAKE_COMMAND} --build ${PROJECT_BINARY_DIR} --config $<CONFIG> --target app_old_formats)
        set_tests_properties(app_old_formats PROPERTIES RESOURCE_LOCK build TIMEOUT 300)
    endif()

    # starter/, copied and built as an agent does it, with this build's compiler and its sources of SDL and stb.
    set(compiler -G ${CMAKE_GENERATOR})
    set(same -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_STB=${stb_SOURCE_DIR})
    if(BARE_SDL3_SYSTEM)
        list(APPEND same -DBARE_SDL3_SYSTEM=ON)
    else()
        list(APPEND same -DFETCHCONTENT_SOURCE_DIR_SDL3=${sdl3_SOURCE_DIR})
    endif()
    if(CMAKE_GENERATOR_PLATFORM)
        list(APPEND compiler -A ${CMAKE_GENERATOR_PLATFORM})
    endif()
    if(CMAKE_GENERATOR_TOOLSET)
        list(APPEND compiler -T ${CMAKE_GENERATOR_TOOLSET})
    endif()
    if(NOT CMAKE_GENERATOR MATCHES "Visual Studio|Xcode")   # these find their own
        list(APPEND compiler -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM} -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE})
    endif()
    string(REPLACE ";" "\\;" same "${compiler};${same}")
    string(REPLACE ";" "\\;" compiler "${compiler}")
    set(hints ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR} -DBARE=$<TARGET_FILE:bare_cli> "-DOPTIONS=${compiler}")
    add_test(NAME cc_cmake COMMAND ${hints} -DCONFIG=$<CONFIG> "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/cc/cmake hints" -P ${CMAKE_CURRENT_SOURCE_DIR}/hints.cmake)
    set_tests_properties(cc_cmake PROPERTIES TIMEOUT 300)
    set(starter ${CMAKE_COMMAND} -DSTARTER=${PROJECT_SOURCE_DIR}/starter "-DOPTIONS=${same}")
    add_test(NAME starter COMMAND ${starter} -DBARE_SOURCE=${PROJECT_SOURCE_DIR} -DCONFIG=$<CONFIG>
             "-DWORK=${PROJECT_BINARY_DIR}/starter test/my app" -P ${CMAKE_CURRENT_SOURCE_DIR}/starter.cmake)
    set_tests_properties(starter PROPERTIES LABELS slow PROCESSORS 4 TIMEOUT 900
                         ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;UseMultiToolTask=true")   # the last one is MSBuild's: SDL's files at the same time
    add_test(NAME starter_without_bare COMMAND ${starter} -DLOST=ON "-DWORK=${PROJECT_BINARY_DIR}/starter test/lost"
             -P ${CMAKE_CURRENT_SOURCE_DIR}/starter.cmake)
    add_test(NAME starter_finds_bare COMMAND ${starter} -DFIND=ON "-DWORK=${PROJECT_BINARY_DIR}/starter test/find/app"
             -P ${CMAKE_CURRENT_SOURCE_DIR}/starter.cmake)
    set_tests_properties(starter_without_bare starter_finds_bare PROPERTIES TIMEOUT 120)

    include(${CMAKE_CURRENT_SOURCE_DIR}/desk.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/gpu.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/time.cmake)
endif()
