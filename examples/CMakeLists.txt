# glibc hides POSIX (clock_gettime, readlink in screenplus_wallpaper.h) under -std=c11 unless asked
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_definitions(_DEFAULT_SOURCE)
endif()

foreach(name hello shapes glass layout buttons cards text scroll styles editor widgets code voice ascii windows)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE bare)
    target_compile_options(${name} PRIVATE ${BARE_WARNINGS})
endforeach()
# Where text.c finds avatar.png: the source tree, or "assets/" beside the exe for packaged builds.
set(BARE_EXAMPLE_ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/assets/" CACHE STRING "Folder the examples load their files from")
target_compile_definitions(text PRIVATE ASSETS="${BARE_EXAMPLE_ASSETS}")

# Reel: a recreation of a product reel, kept out of git (its text and soundtrack aren't ours); built when present.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/reel/reel.c)
    add_executable(reel reel/reel.c reel/kit.c reel/ui.c reel/orb.c reel/scenes_a.c reel/scenes_b.c)
    target_link_libraries(reel PRIVATE bare)
    target_compile_options(reel PRIVATE ${BARE_WARNINGS})
endif()

# Write: a Markdown and plain text editor on liquid glass.
add_executable(write write/write.c write/md.c)
target_link_libraries(write PRIVATE bare)
target_compile_options(write PRIVATE ${BARE_WARNINGS})

# Fluids: a GPU fluid simulation on canvases, with its own shaders.
add_executable(fluid fluid/fluid.c)
target_link_libraries(fluid PRIVATE bare)
target_compile_options(fluid PRIVATE ${BARE_WARNINGS})
bare_add_shaders(fluid OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/fluid/generated/fluid_shaders.h SOURCES
    fluid/shaders/curl.glsl fluid/shaders/vorticity.glsl fluid/shaders/divergence.glsl fluid/shaders/fade.glsl
    fluid/shaders/pressure.glsl fluid/shaders/gradient.glsl fluid/shaders/advect.glsl fluid/shaders/splat.glsl
    fluid/shaders/bloom_prefilter.glsl fluid/shaders/bloom_blur.glsl fluid/shaders/sunrays_mask.glsl
    fluid/shaders/sunrays.glsl fluid/shaders/blur.glsl fluid/shaders/display.glsl)

# Compute shaders: reaction-diffusion stepped by bare_compute.
add_executable(compute compute/compute.c)
target_link_libraries(compute PRIVATE bare)
target_compile_options(compute PRIVATE ${BARE_WARNINGS})
bare_add_shaders(compute OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/compute/generated/compute_shaders.h SOURCES
    compute/shaders/step.glsl compute/shaders/show.glsl)

# Liquid glass in motion: glass controls animated with springs and eases.
add_executable(glass_motion glass_motion/glass_motion.c)
target_link_libraries(glass_motion PRIVATE bare)
target_compile_options(glass_motion PRIVATE ${BARE_WARNINGS})
bare_add_shaders(glass_motion OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/glass_motion/generated/glass_motion_shaders.h SOURCES
    glass_motion/shaders/dunes.glsl glass_motion/shaders/petals.glsl glass_motion/shaders/wheel.glsl
    glass_motion/shaders/icons.glsl)

# Draw: your own triangles (bare_draw): a strip, instanced dots and depth-tested cubes.
add_executable(draw draw/draw.c)
target_link_libraries(draw PRIVATE bare)
target_compile_options(draw PRIVATE ${BARE_WARNINGS})
bare_add_shaders(draw OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/draw/generated/draw_shaders.h SOURCES
    draw/shaders/ribbon.glsl draw/shaders/dots.glsl draw/shaders/cubes.glsl)

# Singularity: a black hole ray traced in real time; a pixel-exact port of a
# Screen+ web wallpaper (two render targets, a 32-bit float buffer, bloom).
add_executable(singularity singularity/singularity.c)
target_link_libraries(singularity PRIVATE bare)
target_compile_options(singularity PRIVATE ${BARE_WARNINGS})
bare_add_shaders(singularity OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/singularity/generated/singularity_shaders.h SOURCES
    singularity/shaders/scene.glsl singularity/shaders/down.glsl singularity/shaders/up.glsl
    singularity/shaders/comp.glsl singularity/shaders/probe.glsl)

# Koi Pond: a garden pond seen from above (Screen+'s sample): passes and bare_draw.
add_executable(koi koi/koi.c)
target_link_libraries(koi PRIVATE bare)
target_compile_options(koi PRIVATE ${BARE_WARNINGS})
bare_add_shaders(koi OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/koi/generated/koi_shaders.h SOURCES
    koi/shaders/sim.glsl koi/shaders/base.glsl koi/shaders/floor.glsl koi/shaders/water.glsl
    koi/shaders/koi.glsl koi/shaders/float.glsl)

# Aurora: Screen+'s "Aurora" wallpaper as a program (soft light, stars, the
# cursor gathers the light); a Screen+ app wallpaper with a Customise panel.
add_executable(aurora aurora/aurora.c)
target_link_libraries(aurora PRIVATE bare)
target_compile_options(aurora PRIVATE ${BARE_WARNINGS})
if(WIN32)
    set_target_properties(aurora PROPERTIES WIN32_EXECUTABLE TRUE)   # no console window behind the wallpaper
    if(MSVC)
        target_link_options(aurora PRIVATE /ENTRY:mainCRTStartup)    # still main(), not WinMain
    endif()
endif()
bare_add_shaders(aurora OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/aurora/generated/aurora_shaders.h SOURCES
    aurora/shaders/aurora.glsl)

# Ocean: the open sea simulated on the GPU (Tessendorf FFT waves in three
# cascades, foam, spray), drawn as a mesh with a depth buffer; fly above and under it.
add_executable(ocean ocean/ocean.c)
target_link_libraries(ocean PRIVATE bare)
target_compile_options(ocean PRIVATE ${BARE_WARNINGS})
bare_add_shaders(ocean OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/ocean/generated/ocean_shaders.h SOURCES
    ocean/shaders/spectrum.glsl ocean/shaders/evolve.glsl ocean/shaders/fft.glsl ocean/shaders/assemble.glsl
    ocean/shaders/probe.glsl ocean/shaders/skymap.glsl ocean/shaders/sky.glsl ocean/shaders/ocean.glsl
    ocean/shaders/spray.glsl ocean/shaders/water.glsl ocean/shaders/dof.glsl ocean/shaders/motes.glsl
    ocean/shaders/detail.glsl ocean/shaders/down.glsl ocean/shaders/up.glsl
    ocean/shaders/final.glsl)

# Last Train: a night train stopped at a flooded station under Tokyo, through a
# MiniDV camcorder; walk the car, open the doors, look at the car hanging in the hall.
add_executable(lasttrain lasttrain/lasttrain.c)
target_link_libraries(lasttrain PRIVATE bare)
target_compile_options(lasttrain PRIVATE ${BARE_WARNINGS})
bare_add_shaders(lasttrain OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/lasttrain/generated/lasttrain_shaders.h SOURCES
    lasttrain/shaders/geo.glsl lasttrain/shaders/copy.glsl lasttrain/shaders/ao.glsl lasttrain/shaders/compose.glsl
    lasttrain/shaders/glass.glsl lasttrain/shaders/rain.glsl lasttrain/shaders/stream.glsl
    lasttrain/shaders/down.glsl lasttrain/shaders/up.glsl lasttrain/shaders/final.glsl)

# Water: a copy of the Ocean example to build on.
add_executable(water water/water.c)
target_link_libraries(water PRIVATE bare)
target_compile_options(water PRIVATE ${BARE_WARNINGS})
bare_add_shaders(water OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/water/generated/water_shaders.h SOURCES
    water/shaders/spectrum.glsl water/shaders/evolve.glsl water/shaders/fft.glsl water/shaders/assemble.glsl
    water/shaders/probe.glsl water/shaders/skymap.glsl water/shaders/sky.glsl water/shaders/ocean.glsl
    water/shaders/spray.glsl water/shaders/water.glsl water/shaders/dof.glsl water/shaders/motes.glsl
    water/shaders/detail.glsl water/shaders/down.glsl water/shaders/up.glsl
    water/shaders/final.glsl)

# Matrix Rain: Screen+'s sample (falling katakana on a canvas never cleared); bare_draw and bare_text_pixels.
add_executable(matrix matrix/matrix.c)
target_link_libraries(matrix PRIVATE bare)
target_compile_options(matrix PRIVATE ${BARE_WARNINGS})
bare_add_shaders(matrix OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/matrix/generated/matrix_shaders.h SOURCES
    matrix/shaders/rain.glsl)

# Music Tunnel: Screen+'s sample (rocksdanister's tunnel shader, blurred; album art while a song plays).
add_executable(tunnel tunnel/tunnel.c)
target_link_libraries(tunnel PRIVATE bare)
target_compile_options(tunnel PRIVATE ${BARE_WARNINGS})
target_compile_definitions(tunnel PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tunnel/assets")
bare_add_shaders(tunnel OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/tunnel/generated/tunnel_shaders.h SOURCES
    tunnel/shaders/tunnel.glsl tunnel/shaders/blur.glsl)

# Simple System: Screen+'s sample (rocksdanister's Chart.js system monitor; the card repainted as an RTX 5090).
add_executable(system system/system.c)
target_link_libraries(system PRIVATE bare)
target_compile_options(system PRIVATE ${BARE_WARNINGS})
target_compile_definitions(system PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/system/assets")
bare_add_shaders(system OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/system/generated/system_shaders.h SOURCES
    screenplus/shaders/canvas2d.glsl)

# Rain: Screen+'s sample (rocksdanister's Rainy Window, modified: rain or snow in a picture in 3D).
add_executable(rain rain/rain.c)
target_link_libraries(rain PRIVATE bare)
target_compile_options(rain PRIVATE ${BARE_WARNINGS})
target_compile_definitions(rain PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/rain/assets")
target_include_directories(rain SYSTEM PRIVATE ${stb_SOURCE_DIR})   # stb_vorbis: the rain sound (Ogg)
bare_add_shaders(rain OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/rain/generated/rain_shaders.h SOURCES rain/shaders/rain.glsl)

# Triangles & Light: Screen+'s sample (Maksim Surguy's triangle pattern on Flat Surface Shader).
add_executable(triangles triangles/triangles.c)
target_link_libraries(triangles PRIVATE bare)
target_compile_options(triangles PRIVATE ${BARE_WARNINGS})
bare_add_shaders(triangles OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/triangles/generated/triangles_shaders.h SOURCES
    screenplus/shaders/canvas2d.glsl)

# The Hill: Screen+'s sample (ykob's GLSL Hills under the time and date).
add_executable(hill hill/hill.c)
target_link_libraries(hill PRIVATE bare)
target_compile_options(hill PRIVATE ${BARE_WARNINGS})
target_compile_definitions(hill PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/hill/assets")
bare_add_shaders(hill OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/hill/generated/hill_shaders.h SOURCES
    hill/shaders/hill.glsl screenplus/shaders/canvas2d.glsl)

# Parallax.js: Screen+'s sample (the parallax.js demo scene, its CSS and animations).
add_executable(parallax parallax/parallax.c)
target_link_libraries(parallax PRIVATE bare)
target_compile_options(parallax PRIVATE ${BARE_WARNINGS})
target_compile_definitions(parallax PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/parallax/assets")
bare_add_shaders(parallax OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/parallax/generated/parallax_shaders.h SOURCES parallax/shaders/sprite.glsl)

# Periodic Table: Screen+'s sample (Mike Golus's CodePen, its CSS: glowing tiles, hover, the model, the key).
add_executable(periodic periodic/periodic.c)
target_link_libraries(periodic PRIVATE bare)
target_compile_options(periodic PRIVATE ${BARE_WARNINGS})
bare_add_shaders(periodic OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/periodic/generated/periodic_shaders.h SOURCES
    periodic/shaders/blur.glsl screenplus/shaders/canvas2d.glsl)

add_executable(medusae medusae/medusae.c)
target_link_libraries(medusae PRIVATE bare)
target_compile_options(medusae PRIVATE ${BARE_WARNINGS})
target_compile_definitions(medusae PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/medusae/assets")
bare_add_shaders(medusae OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/medusae/generated/medusae_shaders.h SOURCES
    medusae/shaders/mesh.glsl medusae/shaders/line.glsl medusae/shaders/dust.glsl medusae/shaders/post.glsl medusae/shaders/dirt.glsl)

add_executable(livingroom livingroom/livingroom.c)
target_link_libraries(livingroom PRIVATE bare)
target_compile_options(livingroom PRIVATE ${BARE_WARNINGS})
target_compile_definitions(livingroom PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/livingroom/assets")
bare_add_shaders(livingroom OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/livingroom/generated/livingroom_shaders.h SOURCES
    screenplus/shaders/three.glsl screenplus/shaders/three_page.glsl)

add_executable(musictv musictv/musictv.c)
target_link_libraries(musictv PRIVATE bare)
target_compile_options(musictv PRIVATE ${BARE_WARNINGS})
target_compile_definitions(musictv PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/musictv/assets")
bare_add_shaders(musictv OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/musictv/generated/musictv_shaders.h SOURCES
    screenplus/shaders/three.glsl screenplus/shaders/three_page.glsl screenplus/shaders/pmrem.glsl)

add_executable(nullsaint nullsaint/nullsaint.c)
target_link_libraries(nullsaint PRIVATE bare)
target_compile_options(nullsaint PRIVATE ${BARE_WARNINGS})
target_include_directories(nullsaint SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_definitions(nullsaint PRIVATE ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/nullsaint/assets")
bare_add_shaders(nullsaint OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/nullsaint/generated/nullsaint_shaders.h SOURCES
    nullsaint/shaders/ns_copy.glsl nullsaint/shaders/ns_mosh.glsl nullsaint/shaders/ns_bright.glsl nullsaint/shaders/ns_blur.glsl
    nullsaint/shaders/ns_final.glsl nullsaint/shaders/ns_present.glsl screenplus/shaders/ctx2d.glsl)

# Screen+ app wallpapers answer --screenplus-properties with their settings (see screenplus/embed_properties.cmake)
include(screenplus/embed_properties.cmake)
foreach(sp_app aurora koi singularity fluid matrix tunnel system rain triangles hill parallax periodic medusae livingroom musictv nullsaint)
    if(TARGET ${sp_app})
        screenplus_embed_properties(${sp_app} "${CMAKE_CURRENT_SOURCE_DIR}/${sp_app}/LivelyProperties.json")
        if(MSVC)
            target_compile_definitions(${sp_app} PRIVATE _CRT_SECURE_NO_WARNINGS)   # screenplus_wallpaper.h: fopen, sscanf
        endif()
    endif()
endforeach()

# With BARE_RT on: a few examples again on bare_rt (Diligent, Vulkan), to compare the two renderers.
if(TARGET bare_rt)
    foreach(name hello shapes glass text cards)
        add_executable(${name}_rt ${name}.c)
        target_link_libraries(${name}_rt PRIVATE bare_rt)
        target_compile_options(${name}_rt PRIVATE ${BARE_WARNINGS})
    endforeach()
    target_compile_definitions(text_rt PRIVATE ASSETS="${BARE_EXAMPLE_ASSETS}")
    # Canvases, passes, draws and depth: the same sources and generated shaders as the originals.
    foreach(name fluid draw ocean compute)
        get_target_property(sources ${name} SOURCES)
        get_target_property(includes ${name} INCLUDE_DIRECTORIES)
        add_executable(${name}_rt ${sources})
        target_include_directories(${name}_rt PRIVATE ${includes})
        target_link_libraries(${name}_rt PRIVATE bare_rt)
        target_compile_options(${name}_rt PRIVATE ${BARE_WARNINGS})
        if(TARGET ${name}_shaders)
            add_dependencies(${name}_rt ${name}_shaders)
        endif()
    endforeach()
    # Ray tracing: a path traced room (bare_scene, bare_rt.glsl).
    add_executable(pathtrace pathtrace/pathtrace.c pathtrace/dataset.c pathtrace/props.c)
    target_link_libraries(pathtrace PRIVATE bare_rt)
    target_compile_options(pathtrace PRIVATE ${BARE_WARNINGS})
    bare_add_shaders(pathtrace OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/pathtrace/generated/pathtrace_shaders.h
                     SOURCES pathtrace/shaders/trace.glsl pathtrace/shaders/reference.glsl
                             pathtrace/shaders/show.glsl)
    # The reel with its orb ray traced (kept out of git like the reel; built when present).
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/reel/reel.c)
        add_executable(reel_rt reel/reel.c reel/kit.c reel/ui.c reel/orb.c reel/scenes_a.c reel/scenes_b.c)
        target_link_libraries(reel_rt PRIVATE bare_rt)
        target_compile_options(reel_rt PRIVATE ${BARE_WARNINGS})
        target_compile_definitions(reel_rt PRIVATE REEL_RT)
        bare_add_shaders(reel_rt OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/reel/generated/reel_shaders.h
                         SOURCES reel/shaders/orb_trace.glsl reel/shaders/orb_show.glsl)
    endif()
endif()

# Every example carries Bare's icon on Windows: Explorer and the taskbar show it, and SDL gives the window the exe's
# first icon. Kept last so it reaches every executable above.
if(WIN32)
    enable_language(RC)
    set(bare_icon_rc ${CMAKE_CURRENT_BINARY_DIR}/bare_icon.rc)
    file(CONFIGURE OUTPUT ${bare_icon_rc} CONTENT "1 ICON \"${PROJECT_SOURCE_DIR}/assets/icon/bare.ico\"\n")
    get_property(example_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t ${example_targets})
        get_target_property(t_type ${t} TYPE)
        if(t_type STREQUAL "EXECUTABLE")
            target_sources(${t} PRIVATE ${bare_icon_rc})
        endif()
    endforeach()
endif()
