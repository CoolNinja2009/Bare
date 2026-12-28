# Your own shaders
First read [the guide](../../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md). A shader computes each pixel of a picture on the graphics card. Use one for a moving background, an effect, a simulation or 3D. Don't use one for boxes, shadows, blur or a gradient that stands still: Bare draws the first three itself, and the gradient is the next piece.

## First choose the way
| You have | Do this |
|---|---|
| a picture that doesn't move, such as a gradient | compute it in C, below. It needs no shader and no tools |
| triangles, lines or an area with colors that change | [a shader that Bare brings along](#triangles-without-any-tools). It needs no tools |
| `glslc` and `shadercross` on this computer | [your own shader](#your-own-glsl) |
| not these tools | don't write your own GLSL: the build stops with `compiling shaders needs glslc and SDL_shadercross`. Take one of the two first ways, and tell the user |

To see if the tools are there, run `glslc --version` and `shadercross --help`. `glslc` comes with the Vulkan SDK. `shadercross` is built from the source of [SDL_shadercross](https://github.com/libsdl-org/SDL_shadercross). Ask the user before you install them. If `shadercross` isn't on PATH, add its place to the first cmake command: `-DBARE_SHADERCROSS=C:/tools/shadercross.exe`. The same goes for `-DBARE_GLSLC=`.

## A gradient in C
Call this once, after `bare_window` and before the loop: `BareImage back = gradient();`. Then show it with `.image = back`.
```c
/* outside */
static BareImage gradient(void) {
    static unsigned char pixels[256][4];   /* one column of 256 pixels: red, green, blue, alpha */
    for (int y = 0; y < 256; y++) {
        pixels[y][0] = (unsigned char)(255 - y / 2);
        pixels[y][1] = (unsigned char)(90 + y / 4);
        pixels[y][2] = (unsigned char)(120 + y / 2);
        pixels[y][3] = 255;
    }
    return bare_image_from_pixels(1, 256, pixels);
}
```

## Triangles without any tools
The file `examples/draw/generated/draw_shaders.h` of Bare has a ready shader, `ribbon_shader`. It draws triangles with a color at each corner. Copy the file to the folder of your `main.c`, and write `#include "draw_shaders.h"` below `#include "bare.h"`. Before the loop, after `bare_window`: `BareShader triangles = bare_shader(&ribbon_shader);` and `BareImage chart = bare_canvas(.width = 600, .height = 200);`

A canvas is a picture that shaders draw into. This function draws a chart into it: each value is a point on the line, and a second point on the ground.
```c
/* outside */
typedef struct { float place[4], color[4]; } Corner;   /* place: x, y in pixels from the top left. The other two are 0 */

static void draw_chart(BareImage canvas, BareShader triangles, float width, float height, const float *values, int n) {
    static Corner corners[400];
    float size[4] = { width, height, 0, 0 };
    if (n > 200) n = 200;
    if (n < 2) return;
    for (int i = 0; i < n; i++) {   /* a value is from 0 to 1 */
        float x = width * i / (n - 1);
        corners[2 * i] = (Corner){ { x, height * (1 - values[i]) }, { 0.3f, 0.6f, 1, 1 } };
        corners[2 * i + 1] = (Corner){ { x, height }, { 0.1f, 0.15f, 0.3f, 1 } };
    }
    bare_draw(.target = canvas, .shader = triangles, .strip = true, .clear = true, BARE_VERTICES(corners, 2 * n), BARE_PARAMS(size));
}
```
Call `draw_chart(chart, triangles, 600, 200, values, 30);` in the loop, but only when a value has changed. Show it with `bare_box(.width = 600, .height = 200, .image = chart);`. `.strip = true` means: each corner makes a triangle with the two before it. Without it, three corners are one triangle.

## Your own GLSL
**1. The file `shaders/sky.glsl`** in your app's folder. Bare calls `main` for each pixel.
```glsl
#version 450
layout(location = 0) in vec2 v_uv;       /* from 0 to 1. 0, 0 is the top left corner */
layout(location = 0) out vec4 o_color;   /* red, green, blue, alpha: from 0 to 1 */
layout(set = 3, binding = 0) uniform Params { vec4 size; vec4 color; };   /* the values from C, in the same order */

void main() {
    float light = 0.5 + 0.5 * sin(v_uv.x * 6.0 + size.z);
    o_color = vec4(mix(color.rgb, vec3(0.05, 0.06, 0.12), v_uv.y * light), 1.0);
}
```
**2. A line at the end of `CMakeLists.txt`.** All your shaders go behind `SOURCES`. Then run the first cmake command again.
```cmake
bare_add_shaders(myapp OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/generated/my_shaders.h SOURCES shaders/sky.glsl)
```
**3. In `main.c`:** write `#include "my_shaders.h"`. The file name with `_shader` behind it is the shader: `sky.glsl` is `sky_shader`. Before the loop, after `bare_window`: `BareShader sky = bare_shader(&sky_shader);`. Above `main`, this function:
```c
/* outside */
/* A box that fills its parent and shows the shader. Call it in each frame. moves: does the picture change with time? */
static void sky_box(BareShader sky, bool moves) {
    static BareImage canvas = 0;
    static BareRect  area = { 0, 0, 0, 0 };   /* where the box was in the last frame */
    static int width = 0, height = 0;
    int w = (int)(area.w * bare_pixel_scale()), h = (int)(area.h * bare_pixel_scale());   /* a canvas has real pixels */
    if (w > 0 && h > 0 && (w != width || h != height)) {
        if (canvas) bare_image_free(canvas);
        canvas = bare_canvas(.width = w, .height = h);
        width = w, height = h;
    }
    struct { float size[4], color[4]; } params = { { (float)w, (float)h, (float)bare_time(), 0 }, { 0.3f, 0.6f, 1, 1 } };
    if (canvas) bare_pass(.target = canvas, .shader = sky, BARE_PARAMS(params));
    BareRect now = bare_box(.width = BARE_GROW, .height = BARE_GROW, .image = canvas).rect;
    bare_continuous(moves || !canvas || now.w != area.w || now.h != area.h);   /* or the app sleeps before the picture is there */
    area = now;
}
```
In the loop, with a text on top of it. `sky` is the shader from before the loop:
```c
bare_stack(.width = BARE_GROW, .height = BARE_GROW) {
    sky_box(sky, true);
    bare_column(.padding = 24) { bare_text("Good evening", .style = &bare_theme()->title); }
}
```
When you don't call `sky_box` any more, for example on another screen, call `bare_continuous(false);` once. Otherwise the app draws all the time.

**4. Keep `generated/my_shaders.h`** with your sources. With it the app also builds on a computer without the tools.

## Fields and values
| | |
|---|---|
| `.inputs = { a, b }` in `bare_pass` or `bare_draw` | pictures that the shader reads, at most 16. In GLSL: `layout(set = 2, binding = 0) uniform sampler2D u_a;`, the next one with `binding = 1`; `texture(u_a, v_uv)` |
| `BARE_PARAMS(p)` | sends the struct `p`, at most 4096 bytes. Use only `float name[4]` in C and `vec4 name` in GLSL: other types have gaps between them |
| `.blend` | `BARE_BLEND_NONE` replaces (default), `BARE_BLEND_ALPHA` lays over, `BARE_BLEND_ADD` adds light |
| `.format` of `bare_canvas` | `BARE_RGBA8` (default). For a simulation `BARE_RGBA16F`, which also keeps numbers below 0 and above 1 |
| `.nearest`, `.repeat`, `.mipmaps` of `bare_canvas` | no smoothing; the picture repeats beyond its edge; stays calm when it is shown small |
| `.depth` of `bare_draw` | for 3D: what is nearer hides the rest. A `bare_canvas` with `.format = BARE_DEPTH` and the same size |
| `bare_compute` | a shader that writes where it wants, for simulations. Its canvas needs `.storage = true` |

A simulation needs its last picture to make the next one, and a pass can't read the canvas that it writes. Before the loop, make two canvases, `now` and `next`, and the shader `step`. Change the roles of the canvases after each pass:
```c
bare_pass(.target = next, .shader = step, .inputs = { now });
BareImage old = now;
now = next, next = old;
```
To copy from: [examples/draw/](../../examples/draw/) has triangles, 300 dots and cubes with depth; [examples/compute/](../../examples/compute/) a simulation with `bare_compute`; [examples/fluid/](../../examples/fluid/) a liquid made of many passes. All fields are in [docs/GUIDE.md](../GUIDE.md#13-canvases-and-your-own-shaders).

## Testing
`bare test` doesn't run shaders: in the picture of `shot` each canvas is a gray checkerboard, and a `note` says so. The rest of the app is tested as always. With `--gpu` the shaders run, still without a window: `./build/bin/bare test --gpu build/bin/myapp app.test`. Then look at the picture. No command of a test checks the colors in it.

| | Windows | Linux | macOS |
|---|---|---|---|
| shaders in the app | works | checked only with a graphics driver that runs on the CPU | not checked |
| `bare test --gpu` | works | works with Vulkan, also checked only with that driver | not there: exit code 2 |

## Traps
| What you see | Repair |
|---|---|
| `compiling shaders needs glslc and SDL_shadercross` | the tools are missing: see the first table |
| the picture stands still | `bare_continuous(true)` while it moves, and give the shader `bare_time()`. In a test this gives the note `still animating after 5 seconds`: that is normal |
| colors or numbers are mixed up in the shader | the struct in C and `Params` in GLSL differ: only `vec4`, in the same order |
| the app needs more and more memory | `bare_canvas` or `bare_shader` is called in each frame: once before the loop, or only when the size changes, as in `sky_box` |
| the picture isn't sharp | the canvas is smaller than the box: size times `bare_pixel_scale()` |
| nothing is drawn, and a message with your line is in the output | read it: `.target` is also in `.inputs`, or the number of `.inputs` isn't what the shader reads |
| the picture is upside down after porting from WebGL | `bare_canvas(.bottom_up = true)` |
