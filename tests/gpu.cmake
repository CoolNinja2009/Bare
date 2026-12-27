# `bare test --gpu`: the app's own shaders run, and still nothing is on the desktop. Where the tool says that there is no GPU, as on
# some of CI's computers, these are skipped. They take turns, so that whoever works at this computer doesn't feel them.
# SDL_GPU_DRIVER=direct3d12 or vulkan chooses the driver, as for every Bare app.
set(no_gpu "bare: there is no GPU for --gpu")
if(APPLE)
    set(no_gpu "${no_gpu}|bare: --gpu is not supported on macOS yet")
endif()

add_executable(test_pictures test_pictures.c)
target_include_directories(test_pictures SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_options(test_pictures PRIVATE ${BARE_WARNINGS})
if(UNIX)
    target_link_libraries(test_pictures PRIVATE m)
endif()
if(MSVC)
    target_compile_definitions(test_pictures PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The header is committed.
bare_add_shaders(app_shaders OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/generated/fill_shaders.h SOURCES shaders/fill.glsl shaders/fill_compute.glsl)

function(on_gpu)   # after cli_test
    foreach(name IN LISTS ARGN)
        set_tests_properties(cli_${name} PROPERTIES RESOURCE_LOCK gpu SKIP_REGULAR_EXPRESSION "${no_gpu}")
    endforeach()
endfunction()

set(shaders APP=$<TARGET_FILE:app_shaders> LOOK=$<TARGET_FILE:test_pictures>)
cli_test(gpu_canvas 0 ${shaders} ARGS=--gpu "DO=shot \"a.png\"" "PIXELS=a.png 0 0 00FF00\;a.png 63 63 00FF00\;a.png 66 1 0000FF"
         MATCH=^passed NOT_MATCH=note)
cli_test(gpu_read 0 ${shaders} ARGS=--gpu "SAW=pass: 64x64, the last pixel is 0 255 0\;compute: 64x64, the last pixel is 0 0 255")
cli_test(gpu_scale 0 ${shaders} "ARGS=--gpu\;--scale\;1.5" "DO=resize 300x120\; shot \"a.png\"" PICTURE=a.png
         PICTURE_IS=000001c2000000b4 "PIXELS=a.png 95 95 00FF00")
cli_test(gpu_windows 0 ${shaders} "ARGS=--gpu\;--\;second" "DO=window \"Second\"\; shot \"b.png\"\; window \"Shaders\"\; shot \"a.png\"\; window \"Second\"\; close\; window \"Shaders\"\; shot \"c.png\""
         PICTURE=b.png PICTURE_IS=0000007800000050 "PIXELS=b.png 1 1 0000FF\;a.png 1 1 00FF00\;c.png 1 1 00FF00")
on_gpu(gpu_canvas gpu_read gpu_scale gpu_windows)
# No such driver: what a computer without a GPU says.
cli_test(gpu_none 2 ${shaders} ARGS=--gpu "ENVIRONMENT=SDL_GPU_DRIVER=none" "MATCH=${no_gpu}" NOT_MATCH=passed)

# Without it the CPU only marks canvases, and says so once.
cli_test(gpu_note_of_two_pictures 0 ${shaders} "ARGS=--\;late" "DO=shot \"a.png\"\; shot \"b.png\""
         "MATCH=^passed[^\n]*\n  note canvases are only marked in the picture without --gpu: shot \"a.png\"\n$")
cli_test(gpu_note_of_shaders 0 ${shaders} "ARGS=--\;late" "DO=wait 1" "MATCH=^passed[^\n]*\n  note this app's own shaders run only with --gpu\n$")
# An app that reads one back works on what never comes, so nothing that it shows can be trusted.
set(needs_gpu "\n  this app needs --gpu: it reads a canvas back [^\n]*bare_canvas_read[^\n]*\n")
cli_test(gpu_missing 1 ${shaders} "SAW=pass: nothing\;compute: nothing" "MATCH=^failed[^\n]*\nFAIL the app${needs_gpu}" "NOT_MATCH=note\;mistake")
cli_test(gpu_missing_later 1 ${shaders} "ARGS=--\;late" "DO=shot \"a.png\"\; key space\; shot \"b.png\""
         "MATCH=^failed[^\n]*\n  note canvases are only marked [^\n]*\nFAIL -c  key space${needs_gpu}  after    shot \"a.png\"\n" NOT_MATCH=mistake)
cli_test(gpu_missing_at_the_end 1 ${shaders} "ARGS=--\;late" "DO=key space" "MATCH=FAIL -c  key space${needs_gpu}")
cli_test(gpu_missing_in_a_tree 1 ${shaders} WORD=tree "MATCH=^.nothing.\nFAIL the app${needs_gpu}")

if(BARE_BUILD_EXAMPLES)
    set(widgets APP=${examples}/widgets${CMAKE_EXECUTABLE_SUFFIX} LOOK=$<TARGET_FILE:test_pictures>)
    cli_test(gpu_widgets 0 ${widgets} ARGS=--gpu SCRIPT=${scripts}/widgets.test SAME_AS_CPU=ON)
    cli_test(gpu_like_cpu 0 ${widgets} ARGS=--gpu SCRIPT=${scripts}/pictures.test SAME_AS_CPU=ON "LIKE=gpu-start.png\;gpu-light.png")
    on_gpu(gpu_widgets gpu_like_cpu)
    if(WIN32)
        foreach(name widgets windows)
            add_test(NAME unseen_gpu_${name} COMMAND test_unseen_win32 0 0 $<TARGET_FILE:bare_cli> test ${examples}/${name}.exe ${scripts}/${name}.test --gpu)
            set_tests_properties(unseen_gpu_${name} PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy" TIMEOUT 60 RESOURCE_LOCK gpu
                                 SKIP_REGULAR_EXPRESSION "${no_gpu}")
        endforeach()
    endif()
endif()
