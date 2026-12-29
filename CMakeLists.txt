cmake_minimum_required(VERSION 3.24)
project(Bare VERSION 0.1.0 LANGUAGES C)

set(BARE_BACKEND "SDL3" CACHE STRING "Backend pair: SDL3 (SOKOL comes in M9)")
set_property(CACHE BARE_BACKEND PROPERTY STRINGS SDL3)
# Tests and examples build by default only when Bare is the top-level project,
# not when an app pulls it in with add_subdirectory or FetchContent.
option(BARE_BUILD_TESTS "Build the headless unit tests" ${PROJECT_IS_TOP_LEVEL})
option(BARE_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
option(BARE_BUILD_CLI "Build the bare tool (bare test: runs an app with nothing on the desktop)" ${PROJECT_IS_TOP_LEVEL})
option(BARE_TESTABLE "Put the app's side of bare test into the library. OFF: BARE_TEST does nothing, for an app that is shipped" ON)
option(BARE_BUILD_SHARED "Build bare_shared, the DLL / .so / .dylib that other languages load (bindings/)" OFF)
option(BARE_BUILD_BENCH "Build the benchmarks (bench/; needs the examples)" OFF)
option(BARE_DEFAULT_FONT "Embed the default fonts (Inter in five faces and JetBrains Mono in two, Latin subsets, ~220 KB) so text works with no setup" ON)

if(BARE_BUILD_SHARED)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)   # the static libraries, SDL3 too, go into a shared one
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_definitions(_GNU_SOURCE)   # the C11 mode without extensions hides readlink, localtime_r and others
endif()

# Put every executable in build/bin (only when Bare is the top-level project:
# an app including Bare decides where its own files go).
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

if(MSVC)
    set(BARE_WARNINGS /W4)
    set(BARE_STRICT /W4 /WX)
else()
    set(BARE_WARNINGS -Wall -Wextra -Wpedantic)
    set(BARE_STRICT -Wall -Wextra -Wpedantic -Werror)
    include(CheckCCompilerFlag)
    check_c_compiler_flag(-Wc2y-extensions BARE_KNOWS_C2Y)   # clang 22 and later: bare.h uses __COUNTER__ where there is one
    if(BARE_KNOWS_C2Y AND CMAKE_C_COMPILER_ID MATCHES "Clang")
        list(APPEND BARE_WARNINGS -Wno-c2y-extensions)
        list(APPEND BARE_STRICT -Wno-c2y-extensions)
    endif()
endif()

include(FetchContent)

# stb_truetype and stb_image (header-only), pinned to a commit.
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/6b5799bae8a1fe3792691ef4b72ae26434c3e799.tar.gz
    URL_HASH SHA256=87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9)
FetchContent_MakeAvailable(stb)

# ---------------------------------------------------------------------------
# Core: no platform headers, no dependencies beyond libc/libm (and stb).
# ---------------------------------------------------------------------------
add_library(bare_core STATIC
    src/core/arena.c
    src/core/id.c
    src/core/store.c
    src/core/context.c
    src/core/tree.c
    src/core/layout.c
    src/core/easing.c
    src/core/spring.c
    src/core/anim.c
    src/core/emit.c
    src/core/hit.c
    src/core/input.c
    src/core/scroll.c
    src/core/style.c
    src/core/gpu.c
    src/core/compute.c
    src/core/bluenoise.c
    src/core/denoise.c
    src/core/scene.c
    src/core/glass.c
    src/core/font.c
    src/core/text.c
    src/core/bidi.c
    src/core/caret.c
    src/core/focus.c
    src/core/edit.c
    src/core/field.c
    src/core/widgets.c
    src/core/handy.c
    src/core/a11y.c
    src/core/inspect.c
    src/core/doc.c
    src/core/doc_edit.c
    src/core/doc_view.c
    src/core/font_stb.c
    src/core/image.c
)
target_include_directories(bare_core PUBLIC include PRIVATE src/core)
target_include_directories(bare_core SYSTEM PRIVATE ${stb_SOURCE_DIR})
if(BARE_DEFAULT_FONT)
    # file:symbol, in the order of the built-in font ids (src/core/font.c).
    foreach(entry Inter-Regular:default_font JetBrainsMono-Regular:font_mono Inter-SemiBold:font_sans_semibold
                  Inter-Bold:font_sans_bold Inter-Italic:font_sans_italic Inter-BoldItalic:font_sans_bold_italic
                  JetBrainsMono-Bold:font_mono_bold)
        string(REPLACE ":" ";" parts ${entry})
        list(GET parts 0 file)
        list(GET parts 1 symbol)
        set(in ${PROJECT_SOURCE_DIR}/assets/fonts/${file}.ttf)
        set(out ${PROJECT_BINARY_DIR}/generated/bare_${symbol}.c)
        add_custom_command(OUTPUT ${out}
            COMMAND ${CMAKE_COMMAND} -DIN=${in} -DOUT=${out} -DNAME=bare__${symbol}
                -P ${PROJECT_SOURCE_DIR}/cmake/embed_file.cmake
            DEPENDS ${in} ${PROJECT_SOURCE_DIR}/cmake/embed_file.cmake
            COMMENT "Embedding ${file}.ttf"
            VERBATIM)
        target_sources(bare_core PRIVATE ${out})
    endforeach()
    target_compile_definitions(bare_core PRIVATE BARE_HAS_DEFAULT_FONT)
endif()
target_compile_options(bare_core PRIVATE ${BARE_STRICT})
if(NOT MSVC)
    target_link_libraries(bare_core PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# Backend + simple API
# ---------------------------------------------------------------------------
option(BARE_SDL3_SYSTEM "Link the system's SDL3 (pkg-config sdl3, 3.4 or newer) instead of building it in" OFF)
if(BARE_BACKEND STREQUAL "SDL3")
    if(BARE_SDL3_SYSTEM)
        # Linux packages that already carry or depend on SDL3: one copy, the system's
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(BARE_SDL3 REQUIRED IMPORTED_TARGET GLOBAL sdl3>=3.4)
        set(BARE_SDL3_TARGET PkgConfig::BARE_SDL3)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.4.20
            GIT_SHALLOW TRUE
            PATCH_COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/patch_sdl3.cmake
            EXCLUDE_FROM_ALL)
        FetchContent_MakeAvailable(SDL3)
        set(BARE_SDL3_TARGET SDL3::SDL3-static)
    endif()

    # The simple API, platform and media on the SDL3 platform. What follows the name are the renderer's own files.
    function(bare_add_library name)
        add_library(${name} STATIC
            src/bare.c
            src/place.c
            src/filemap.c
            src/beater.c
            src/backend/sdl3/platform_sdl3.c
            src/backend/sdl3/sound_sdl3.c
            src/backend/sdl3/see_through_mac.c
            src/backend/sdl3/see_through_win32.c
            src/backend/dxbc.c
            src/backend/media_win32.c
            src/backend/record_win32.c
            src/picture.c
            src/video.c
            ${ARGN}
        )
        if(BARE_TESTABLE)
            target_sources(${name} PRIVATE
                src/backend/headless/asked.c
                src/backend/headless/platform_headless.c
                src/backend/headless/offscreen_sdl3.c
                src/test/run.c
                src/test/act.c
                src/test/aim.c
                src/test/alone.c
                src/test/check.c
                src/test/desk.c
                src/test/events.c
                src/test/faults.c
                src/test/flash.c
                src/test/guard.c
                src/test/hints.c
                src/test/numbers.c
                src/test/paths.c
                src/test/picture.c
                src/test/sight.c
                src/test/target.c
                src/test/script.c
                src/test/command.c
                src/test/element.c
                src/test/expect.c
                src/test/read.c
                src/test/suggest.c
                src/test/why.c
                src/test/words.c)
        else()
            target_compile_definitions(${name} PRIVATE BARE_NOT_TESTABLE)
        endif()
        target_include_directories(${name} PRIVATE src shaders/generated)
        target_include_directories(${name} SYSTEM PRIVATE ${stb_SOURCE_DIR})
        target_link_libraries(${name} PUBLIC bare_core PRIVATE ${BARE_SDL3_TARGET})
        target_compile_options(${name} PRIVATE ${BARE_WARNINGS})
        if(MSVC)
            target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)   # getenv, sscanf
        endif()
        if(WIN32)
            # bare_window_backdrop (desktop duplication) and frameless windows (DWM corners)
            target_sources(${name} PRIVATE src/backend/backdrop_win32.c)
            # bare_window_blur (Windows.UI.Composition, loaded at run time)
            target_sources(${name} PRIVATE src/backend/sdl3/blur_win32.c)
            # Screen readers: Windows UI Automation over the accessibility tree
            target_sources(${name} PRIVATE src/backend/uia_win32.c)
            # bare_system_contrast: high contrast and the colours of the contrast theme
            target_sources(${name} PRIVATE src/backend/contrast_win32.c)
            target_link_libraries(${name} PRIVATE uiautomationcore oleaut32)
            target_link_libraries(${name} PRIVATE d3d11 dxgi dxguid dwmapi)
            # bare_picture: the shell's thumbnail cache, WIC still pictures, Media Foundation video (on the GPU)
            target_link_libraries(${name} PRIVATE windowscodecs mfplat mfreadwrite mfuuid ole32 uuid shell32 gdi32)
        else()
            find_package(Threads REQUIRED)
            target_link_libraries(${name} PRIVATE Threads::Threads)
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                target_sources(${name} PRIVATE src/backend/atspi_linux.c)   # screen readers: AT-SPI (libdbus loads at run time)
                target_link_libraries(${name} PRIVATE ${CMAKE_DL_LIBS})
            endif()
        endif()
        if(APPLE)
            target_link_libraries(${name} PRIVATE objc)   # see_through_mac.c: the Objective-C runtime from C
        endif()
    endfunction()

    # bare: SDL3's GPU API. Every app links this unless it asks for ray tracing.
    if(BARE_TESTABLE)
        set(headless src/backend/headless/renderer_headless.c)
        set(no_headless src/backend/headless/renderer_none.c)
    endif()
    bare_add_library(bare src/backend/sdl3/renderer_sdl3gpu.c src/backend/sdl3/d3d12_warm.c src/backend/sdl3/soft.c ${headless})

    # bare_rt: the same Bare drawn by Diligent Engine's Vulkan backend, which
    # adds ray tracing (bare_rt_*). Opt-in twice over: nothing of Diligent is
    # downloaded or compiled unless BARE_RT is on, and only apps that link
    # bare_rt instead of bare carry it.
    option(BARE_RT "Build bare_rt (Diligent Engine, Vulkan, ray tracing) for apps that link it" OFF)
    if(BARE_RT)
        enable_language(CXX)
        if(MINGW)   # Diligent only skips ATL-only code for MinGW when it sees the MinGW Makefiles generator
            set(MINGW_BUILD TRUE CACHE INTERNAL "Building with MinGW")
        endif()
        foreach(off DIRECT3D11 DIRECT3D12 OPENGL WEBGPU METAL ARCHIVER GLSLANG HLSL)
            set(DILIGENT_NO_${off} ON CACHE BOOL "" FORCE)
        endforeach()
        set(DILIGENT_INSTALL_CORE OFF CACHE BOOL "" FORCE)
        set(DILIGENT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(DiligentCore
            GIT_REPOSITORY https://github.com/DiligentGraphics/DiligentCore.git
            GIT_TAG v2.5.6
            GIT_SHALLOW TRUE
            GIT_CONFIG core.longpaths=true
            GIT_SUBMODULES ThirdParty/SPIRV-Cross ThirdParty/SPIRV-Headers ThirdParty/Vulkan-Headers
                           ThirdParty/volk ThirdParty/xxHash
            EXCLUDE_FROM_ALL)
        FetchContent_MakeAvailable(DiligentCore)
        bare_add_library(bare_rt src/backend/diligent/renderer_diligent.c src/backend/diligent/scene_diligent.c src/backend/diligent/dg_defaults.cpp
                                 src/backend/spirv_names.c ${no_headless})
        set_target_properties(bare_rt PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
        if(NOT MSVC)   # Diligent's C headers have stray semicolons and wide enum values
            set_source_files_properties(src/backend/diligent/renderer_diligent.c src/backend/diligent/scene_diligent.c
                                        PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
        endif()
        target_compile_definitions(bare_rt PRIVATE BARE_RENDERER_DILIGENT=1)
        target_link_libraries(bare_rt PRIVATE Diligent-GraphicsEngineVk-static)
    endif()

    # All of bare_rt but Diligent and the files that call it, for a test: does it link, and what does bare test say of it?
    if(BARE_BUILD_TESTS AND BARE_TESTABLE AND BARE_BUILD_CLI)
        bare_add_library(bare_rt_links src/backend/spirv_names.c tests/apps/no_diligent.c ${no_headless})
        target_compile_definitions(bare_rt_links PRIVATE BARE_RENDERER_DILIGENT=1)
        set_target_properties(bare_rt_links PROPERTIES EXCLUDE_FROM_ALL ON)
    endif()
else()
    message(FATAL_ERROR "Unknown BARE_BACKEND '${BARE_BACKEND}'")
endif()

# ---------------------------------------------------------------------------
# Shaders: compiled blobs are committed in shaders/generated/. This target
# regenerates them when glslc and shadercross are available.
# ---------------------------------------------------------------------------
find_program(BARE_GLSLC glslc)
find_program(BARE_SHADERCROSS shadercross
    HINTS ${PROJECT_SOURCE_DIR}/tools/shadercross/SDL3_shadercross-3.0.0-windows-VC-x64/bin)
if(BARE_GLSLC AND BARE_SHADERCROSS)
    add_custom_target(bare_shaders
        COMMAND ${CMAKE_COMMAND}
            -DGLSLC=${BARE_GLSLC} -DSHADERCROSS=${BARE_SHADERCROSS}
            -DSRC=${PROJECT_SOURCE_DIR}/shaders
            -DOUT=${PROJECT_SOURCE_DIR}/shaders/generated
            -DWORK=${PROJECT_BINARY_DIR}/shaders
            -P ${PROJECT_SOURCE_DIR}/cmake/compile_shaders.cmake
        COMMENT "Compiling shaders/*.glsl to SPIR-V, DXIL and MSL"
        VERBATIM)
endif()

# Apps' own shaders for canvas passes: bare_add_shaders() (cmake/BareShaders.cmake).
include(${PROJECT_SOURCE_DIR}/cmake/BareShaders.cmake)
# An app that must not build with a wrong colour or padding: bare_add_app() (cmake/BareApp.cmake).
include(${PROJECT_SOURCE_DIR}/cmake/BareApp.cmake)

# Install the public C API and the libraries needed to link it. Keep the
# advanced headers under bare/ so both <bare.h> and <bare/bare_core.h> work.
install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/ DESTINATION include)
install(TARGETS bare_core bare ARCHIVE DESTINATION lib)
if(TARGET bare_rt)
    install(TARGETS bare_rt ARCHIVE DESTINATION lib)
endif()
if(WIN32)
    set(BARE_PC_PRIVATE_LIBS "-lm -ld3d11 -ldxgi -ldxguid -ldwmapi -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -lole32 -luuid -lshell32 -lgdi32")
else()
    set(BARE_PC_PRIVATE_LIBS "-lm -pthread")
endif()
configure_file(${PROJECT_SOURCE_DIR}/cmake/bare.pc.in ${PROJECT_BINARY_DIR}/bare.pc @ONLY)
install(FILES ${PROJECT_BINARY_DIR}/bare.pc DESTINATION lib/pkgconfig)

# Bare's own denoiser (bare_denoise): its passes, header committed like the others.
bare_add_shaders(bare_core OUTPUT ${PROJECT_SOURCE_DIR}/shaders/generated/denoise_shaders.h
                 SOURCES shaders/denoise/denoise_prepass.glsl shaders/denoise/denoise_temporal.glsl
                         shaders/denoise/denoise_fix.glsl shaders/denoise/denoise_blur.glsl
                         shaders/denoise/denoise_resolve.glsl)

# ---------------------------------------------------------------------------
# The bare tool. It needs nothing of the library: it starts apps, and they do the work (src/test/run.c). The language of the tests
# is compiled into both. The library has the target name already.
# ---------------------------------------------------------------------------
if(BARE_BUILD_CLI)
    add_executable(bare_cli tools/bare/main.c tools/bare/launch.c tools/bare/report.c tools/bare/time.c
                   tools/bare/cc.c tools/bare/advice.c tools/bare/alike.c tools/bare/around.c tools/bare/errors.c tools/bare/mixup.c tools/bare/names.c tools/bare/source.c
                   tools/bare/spawn_$<IF:$<BOOL:${WIN32}>,win32,posix>.c
                   src/test/script.c src/test/command.c src/test/element.c src/test/expect.c src/test/read.c
                   src/test/suggest.c src/test/words.c)
    target_include_directories(bare_cli PRIVATE include)
    set_target_properties(bare_cli PROPERTIES OUTPUT_NAME bare)
    target_compile_options(bare_cli PRIVATE ${BARE_WARNINGS})
    if(MSVC)
        target_compile_definitions(bare_cli PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    if(WIN32)
        target_link_libraries(bare_cli PRIVATE user32 shell32 advapi32)   # the private desktop, CommandLineToArgvW, rights
    endif()
endif()

# ---------------------------------------------------------------------------
if(BARE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(BARE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(BARE_BUILD_SHARED)
    add_subdirectory(bindings)
endif()
if(BARE_BUILD_BENCH AND BARE_BUILD_EXAMPLES)
    add_subdirectory(bench)
endif()
