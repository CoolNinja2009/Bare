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
