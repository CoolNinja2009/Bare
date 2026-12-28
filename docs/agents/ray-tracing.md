# Ray tracing
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md), then [shaders.md](shaders.md). Ray tracing follows the way of light through triangles: real shadows, mirrors and light that bounces. Use it only if the user asks for ray traced 3D and has a computer that can do it. For other 3D use `bare_draw` with `.depth`, as [examples/draw/](../../examples/draw/) does. For glass on a user interface see [glass.md](glass.md).

**Nothing on this page was tested when it was written.** The calls and the shader below were only compiled. What they show was not looked at. Tell the user this before you begin.

## What it needs
- **Windows with MinGW** (`gcc`). With Visual Studio, on Linux and on macOS it doesn't build yet.
- A graphics card and a driver with Vulkan and ray queries. `bare_ray_tracing()` says if they are there.
- `glslc`, `shadercross` and git on PATH, and a C++ compiler, which comes with MinGW. The first build downloads and builds a large library, Diligent Engine. Ask the user before you start it.
- One window only: a second `bare_window_new` gives 0.
- **`bare test`, `bare tree` and `bare time` don't work with it:** they stop with exit code 2. Put the user interface and the rest of the app into files of their own, and test these with an app that links the normal `bare`. How the picture looks, only the user can tell you.

## Building
In `CMakeLists.txt`, write `project(MyApp C CXX)` in place of `project(MyApp C)`: the library is C++. Then take out the line `bare_add_app(myapp main.c)` and write this in its place:
```cmake
add_executable(myapp main.c)
target_link_libraries(myapp PRIVATE bare_rt)
bare_add_shaders(myapp OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/generated/my_shaders.h SOURCES shaders/room.glsl)
```
```powershell
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DBARE_DIR=C:/Bare -DBARE_RT=ON
cmake --build build --parallel 8
```

## The scene
A scene is a list of meshes, and a mesh is a list of triangles. This one has a floor and a pyramid. Call it once, before the loop. The numbers are copied.
```c
/* outside */
#include <stdint.h>

static BareScene room(void) {
    static const float    floor_at[] = { -4, 0, -4,  4, 0, -4,  4, 0, 4,  -4, 0, 4 };   /* x, y, z of each corner. y is up */
    static const uint32_t floor_of[] = { 0, 2, 1,  0, 3, 2 };                           /* three corners make a triangle */
    static const float    pyramid_at[] = { -1, 0, -1,  1, 0, -1,  1, 0, 1,  -1, 0, 1,  0, 1.6f, 0 };
    static const uint32_t pyramid_of[] = { 0, 4, 1,  1, 4, 2,  2, 4, 3,  3, 4, 0 };
    BareMesh meshes[2] = {
        { .positions = floor_at, .vertex_count = 4, .indices = floor_of, .index_count = 6 },
        { .positions = pyramid_at, .vertex_count = 5, .indices = pyramid_of, .index_count = 12 },
    };
    return bare_scene(meshes, 2);
}
```

## The shader
`shaders/room.glsl`. For each pixel it sends a ray into the scene, and from the place that it hits a second one to the sun.
```glsl
#version 460
#extension GL_GOOGLE_include_directive : require
#include "bare_rt.glsl"
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 3, binding = 0) uniform Params { vec4 eye; vec4 sun; };   /* eye.w: width of the picture through its height */

void main() {
    vec2 at = vec2((2.0 * v_uv.x - 1.0) * eye.w, 1.0 - 2.0 * v_uv.y);
    vec3 ahead = normalize(vec3(0.0, 0.5, 0.0) - eye.xyz);   /* the camera looks at the middle of the pyramid */
    vec3 right = normalize(cross(ahead, vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, ahead);
    vec3 color = vec3(0.45, 0.6, 0.85);   /* the sky */
    BareHit hit;
    if (bare_trace(eye.xyz, normalize(ahead * 2.0 + right * at.x + up * at.y), 0.001, 1000.0, hit)) {
        vec3 paint = hit.mesh == 0 ? vec3(0.7) : vec3(0.9, 0.4, 0.2);   /* 0 is the floor: the first mesh */
        vec3 to_sun = normalize(sun.xyz);
        float light = max(dot(hit.normal, to_sun), 0.0);
        if (bare_occluded(hit.position + hit.normal * 0.001, to_sun, 0.0, 1000.0)) light = 0.0;   /* in the shadow */
        color = paint * (0.2 + 0.8 * light);
    }
    o_color = vec4(color, 1.0);
}
```

## In the loop
Before the loop, after `bare_window`: `BareShader trace = bare_shader(&room_shader);`, `BareScene scene = room();` and `BareImage picture = bare_canvas(.width = 1280, .height = 720);`
```c
static BareShader trace;    /* these three are made before the loop */
static BareScene scene;
static BareImage picture;
if (bare_ray_tracing()) {
    struct { float eye[4], sun[4]; } params = { { 3, 2.5f, 4, 1280 / 720.0f }, { 0.5f, 1, 0.3f, 0 } };
    bare_pass(.target = picture, .shader = trace, .scene = scene, BARE_PARAMS(params));
    bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = picture, .image_fit = BARE_FIT_COVER);
} else {
    bare_text("This graphics card can't trace rays.");
}
```
To move a mesh, give it three rows of four numbers. The last number of a row is the way in x, y and z.
```c
static BareScene scene;
float moved[12] = { 1, 0, 0, (float)bare_time(),   0, 1, 0, 0,   0, 0, 1, 0 };
bare_scene_move(scene, 1, moved);   /* 1: the second mesh */
bare_continuous(true);
```

## Calls
| Call | |
|---|---|
| `bare_scene(meshes, count)`, `bare_scene_free(scene)` | make it once, not in each frame |
| `.normals` of `BareMesh` | one direction for each corner, for round things. Without them each triangle is flat |
| `.scene` | goes into `bare_pass` and `bare_draw`, not into `bare_compute` |
| in the shader: `bare_trace` | is `true` for a hit. `hit` has `t` (the distance), `mesh`, `triangle`, `position`, `normal`, `front` |
| in the shader: `bare_occluded` | is something between here and there? Faster than `bare_trace`, for shadows |
| random numbers in the shader | for light that bounces: the last functions in [bare_rt.glsl](../../shaders/bare_rt.glsl) |
| `bare_denoise` | makes a clean picture of one that is full of grain. For its inputs see [the guide of Bare](../GUIDE.md#denoising-bare_denoise) |

The full example is [examples/pathtrace/](../../examples/pathtrace/): a room with glass and metal, light that bounces, and `bare_denoise`. Start from it when you need more than shadows.

## Traps
| What you see | Repair |
|---|---|
| nothing is drawn | ask `bare_ray_tracing()`: without it, a pass with a `.scene` is left out |
| `cannot find -lbare_rt` | `-DBARE_RT=ON` is missing in the first cmake command |
| `bare test` ends with exit code 2 | it can't test an app that links `bare_rt`. See above |
| dark spots all over a surface | the second ray hits the place where it starts: start it at `hit.position + hit.normal * 0.001` |
| the shader can't find `bare_rt.glsl` | the line with `#extension` comes right after `#version` |
