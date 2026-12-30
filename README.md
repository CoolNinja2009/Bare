<p align="center"><img src="assets/icon/bare-512.png" width="160" alt="Bare"></p>

# Bare

A UI framework in pure C11 for native apps that want what HTML + CSS + JS give you (flexible layout, rich styling,
smooth animation, interaction, your own GPU shaders) without a browser: one small exe, a fraction of the CPU and
memory, nothing at all when idle, GPU rendering.

<p align="center"><img src="docs/media/glass.gif" width="720" alt="Liquid glass shapes melting together and bending a colourful backdrop"></p>

```c
#include "bare.h"
int main(void) {
    bare_window(1920, 1080, "My App");
    while (bare_frame()) {
        bare_box(.width = 300, .height = 200, .radius = 16,
                 .color = BARE_RGB(40, 120, 255));
    }
    bare_quit();
}
```

It includes liquid glass with real refraction:

```c
bare_box(.width = 520, .height = 96, .radius = 48, .glass = BARE_GLASS);
```

And canvases for your own shaders, like `<canvas>` + WebGL: [examples/fluid](examples/fluid) is a GPU fluid
simulation, and a Screen+ live wallpaper.

And text editing built in, from a one-line field to a code editor with multiple carets and find / replace:
[examples/write](examples/write) is a Markdown and plain text editor on liquid glass, in under 1,000 lines of C.

## Showcase

Every picture below is a real frame of an example in [examples/](examples), saved by Bare itself
(`BARE_CAPTURE` for stills, `BARE_RECORD` for the clips, with clicks and drags played by `BARE_EVENTS`). Nothing was
mocked up or retouched; the GIFs are only scaled down.

### Liquid glass

Glass bends what's behind it through a curved rim, splits the colours at the edge, catches the light, frosts, and
melts into neighbouring glass. Every glass setting animates, so glass can condense out of the backdrop, morph and
dissolve.

The clip at the top is [glass.c](examples/glass.c): refraction, dispersion, frost and merging, following the mouse.

<table>
<tr>
<td width="26%"><img src="docs/media/glass_motion.gif" alt="A lens condensing, a capsule catching light, a loupe magnifying, a switch knob turning to glass"><br><sub><a href="examples/glass_motion">glass_motion</a>: glass in motion</sub></td>
<td width="74%"><img src="docs/media/write.png" alt="The Write editor: a Markdown source and its preview side by side on frosted glass"><br><sub><a href="examples/write">write</a>: a Markdown editor on liquid glass (Write / Split / Read, live preview, themes and accents)</sub></td>
</tr>
</table>

### A complete UI toolkit

Flexbox layout, styles and themes, springs and easing on every property, text that wraps and stays sharp, scrolling,
focus, text fields, a code editor and widgets: all from plain C calls.

<table>
<tr>
<td width="50%"><img src="docs/media/cards.gif" alt="Cards shuffling on springs and widening with a switch"><br><sub><a href="examples/cards.c">cards.c</a>: springs; cards glide to their new places and can be interrupted mid-flight</sub></td>
<td width="50%"><img src="docs/media/text.png" alt="Paragraphs, sizes, alignment, decorations and rich text"><br><sub><a href="examples/text.c">text.c</a>: wrapping, alignment, weights, decorations, rich text</sub></td>
</tr>
<tr>
<td><img src="docs/media/styles.png" alt="A settings page with toggles, a storage bar and plan card"><br><sub><a href="examples/styles.c">styles.c</a>: styles and themes (dark and light)</sub></td>
<td><img src="docs/media/widgets.png" alt="A room list, checkboxes and sliders"><br><sub><a href="examples/widgets.c">widgets.c</a>: buttons, checkboxes, sliders, list items in 45 lines</sub></td>
</tr>
<tr>
<td><img src="docs/media/editor.png" alt="A sign-up form and a search over 5,000 rows"><br><sub><a href="examples/editor.c">editor.c</a>: text fields with every shortcut, undo / redo, IME</sub></td>
<td><img src="docs/media/scroll.png" alt="A list of 10,000 rows and sideways strips of cards"><br><sub><a href="examples/scroll.c">scroll.c</a>: 10,000 rows (only the visible ones are declared), sideways strips</sub></td>
</tr>
</table>

<img src="docs/media/code.png" alt="A C file open in the code editor with highlighting and a gutter">
<sub><a href="examples/code.c">code.c</a>: the built-in code editor: highlighting, multiple carets, find / replace, and a 1,000,000-line log open at once</sub>

### Your own GPU shaders

Canvases and passes are Bare's `<canvas>` + WebGL: write GLSL, run it on the GPU, show the result in any box and put
the UI on top. Depth buffers, compute shaders, mipmaps and (opt-in) ray tracing are there too.

<table>
<tr>
<td width="50%"><img src="docs/media/fluid.gif" alt="Colourful fluid swirling where the mouse drags"><br><sub><a href="examples/fluid">fluid</a>: a GPU fluid simulation, stirred by the mouse</sub></td>
<td width="50%"><img src="docs/media/ocean.gif" alt="A stormy ocean seen from just above the waves"><br><sub><a href="examples/ocean">ocean</a>: an FFT ocean you can fly over and under</sub></td>
</tr>
<tr>
<td><img src="docs/media/draw.gif" alt="Lit cubes and a ribbon turning in a field of glowing dots"><br><sub><a href="examples/draw">draw</a>: your own meshes with depth testing</sub></td>
<td><img src="docs/media/compute.gif" alt="A ring growing into a flower-like reaction-diffusion pattern"><br><sub><a href="examples/compute">compute</a>: compute shaders (reaction-diffusion)</sub></td>
</tr>
<tr>
<td><img src="docs/media/singularity.jpg" alt="A black hole with a glowing accretion disk"><br><sub><a href="examples/singularity">singularity</a>: a black hole, ray traced in real time</sub></td>
<td><img src="docs/media/lasttrain.jpg" alt="An empty train car under fluorescent lights with a camcorder overlay"><br><sub><a href="examples/lasttrain">lasttrain</a>: a walkable scene with reflections, fog and a camcorder look</sub></td>
</tr>
</table>

<table>
<tr>
<td width="55%"><img src="docs/media/voice.gif" alt="A voice input card: particles fly from a waveform into each word"><br><sub><a href="examples/voice.c">voice.c</a>: about 1,000 plain boxes and text a frame, no shaders</sub></td>
<td width="45%"><img src="docs/media/ocean.jpg" alt="The ocean with its frosted glass settings panel"><br><sub>The ocean's settings: a glass panel of Bare widgets over the shader</sub></td>
</tr>
</table>

### Live wallpapers

Web wallpapers from [Screen+](examples/screenplus) (HTML, CSS, canvas and WebGL pages) ported to Bare and made to
match the originals. Each folder credits the original page and keeps its licence.

<table>
<tr>
<td width="33%"><img src="docs/media/koi.jpg" alt="Koi pond"><br><sub><a href="examples/koi">koi</a></sub></td>
<td width="33%"><img src="docs/media/rain.jpg" alt="Rain on a window over a mountain"><br><sub><a href="examples/rain">rain</a></sub></td>
<td width="33%"><img src="docs/media/parallax.jpg" alt="A paper-theatre sea with a lighthouse"><br><sub><a href="examples/parallax">parallax</a></sub></td>
</tr>
<tr>
<td><img src="docs/media/medusae.jpg" alt="A glowing soft-body jellyfish"><br><sub><a href="examples/medusae">medusae</a></sub></td>
<td><img src="docs/media/periodic.jpg" alt="Periodic table of glowing tiles"><br><sub><a href="examples/periodic">periodic</a></sub></td>
<td><img src="docs/media/livingroom.jpg" alt="An isometric living room"><br><sub><a href="examples/livingroom">livingroom</a></sub></td>
</tr>
<tr>
<td><img src="docs/media/aurora.jpg" alt="Aurora over a starry sky"><br><sub><a href="examples/aurora">aurora</a></sub></td>
<td><img src="docs/media/triangles.jpg" alt="Lit low-poly triangles"><br><sub><a href="examples/triangles">triangles</a></sub></td>
<td><img src="docs/media/hill.jpg" alt="Translucent hills under a clock"><br><sub><a href="examples/hill">hill</a></sub></td>
</tr>
<tr>
<td><img src="docs/media/system.jpg" alt="System charts over a motherboard"><br><sub><a href="examples/system">system</a></sub></td>
<td><img src="docs/media/tunnel.jpg" alt="An endless tunnel"><br><sub><a href="examples/tunnel">tunnel</a></sub></td>
<td></td>
</tr>
</table>

## Status

Early, but already used for real apps. Done:

- **Drawing:** GPU renderer (SDL3 GPU: Direct3D 12 and Vulkan match pixel for pixel; Metal on macOS), rounded boxes, borders, soft shadows, images,
  liquid glass.
- **Layout and interaction:** flexbox, absolute positioning, clipping and scrolling, hover / press / click / keys,
  keyboard focus.
- **Look and motion:** styles and themes (dark and light), animation of every property with easing or springs.
- **Text:** wrapped, kerned, sharp at any DPI; rich text in several weights; built-in sans and mono fonts.
- **Editing:** text fields with every usual shortcut, undo / redo and IME, and a full code editor (multiple carets,
  find / replace, highlighting, a million lines open at once).
- **Widgets and windows:** buttons, checkboxes, sliders, list items, the system's file dialogs, frameless windows,
  and glass that bends the live desktop behind the window (Windows).
- **GPU programming:** canvases and passes with your own GLSL, depth buffers, mipmaps, compute shaders, reading
  pixels back, a real-time denoiser, and opt-in hardware ray tracing (`-DBARE_RT=ON`, Vulkan).
- **Media:** sound, video frames, dropped files, and recording any Bare app to MP4 (`BARE_RECORD`, Windows).

Builds and tests run on Windows, Linux and macOS in CI. Windows is where everything is checked by hand; Linux has
been run in a VM, macOS only by a tester so far. Next: the sokol backend (WebAssembly) and web parity. See
[docs/ROADMAP.md](docs/ROADMAP.md).

Measured against the same fluid simulation running in Microsoft Edge, both at 200 fps
([bench/README.md](bench/README.md)): about 3x less CPU, 4-5x less memory, 1 process instead of 8-18, and 0% CPU and
GPU once the fluid settles (the browser never stops). GPU cost per frame is the same.

Startup: the window of `hello` appears in ~250-280 ms (Edge took 525-720 ms to show the same page), and from the
second launch on, Bare shows the app's last frame ~50 ms after launch while the GPU comes up, then hands over to the
live UI without a flash. These were timed by screen grabs; the benchmark's startup run hasn't been redone yet.

- How to use it: [docs/GUIDE.md](docs/GUIDE.md)
- For AI agents that write apps with Bare: [the guide for agents](agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md)
- From Python: [bindings/python](bindings/python/README.md). C++, Rust and Go come next.
- How it works: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

## Build (Windows)

Needs CMake 3.24+ and either MinGW-w64 GCC + Ninja or Visual Studio 2022. SDL3 is downloaded on the first configure.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
.\build\bin\glass.exe
```

## Credits

Bare is created by CoolN and [Claude](https://www.anthropic.com/news/introducing-claude)

`examples/fluid` is a port of [WebGL Fluid Simulation](https://github.com/PavelDoGreat/WebGL-Fluid-Simulation)
by Pavel Dobryakov (MIT licence, see [examples/fluid/LICENSE.txt](examples/fluid/LICENSE.txt)).

The built-in fonts are [Inter](https://github.com/rsms/inter) and [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono),
both under the SIL Open Font License (see [assets/fonts](assets/fonts)).

## Licence

Bare is released under the [MIT licence](LICENSE). The logo and icon are in [assets/icon](assets/icon).
