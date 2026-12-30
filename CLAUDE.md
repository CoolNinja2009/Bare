# Bare

Bare is a UI framework in pure C11 that gives native apps the flexibility and polish of HTML + CSS + JS (flexbox
layout, rich styling, smooth animation, interaction) with none of the browser's overhead: tiny binaries, millisecond
startup, GPU rendering. Design: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). Plan: [docs/ROADMAP.md](docs/ROADMAP.md).
Public API: [include/bare.h](include/bare.h).



## Simplicity is the #1 rule

Bare must be as easy as raylib. This must always compile and work:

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

- One window is current implicitly; no handles in the common case. More windows: `bare_window_new`, `bare_use`.
- Elements take named, optional parameters (macro + C11 designated initializers). **0 always means "default"**;
  `BARE_ZERO` (-0.0f) is a real zero for fields whose default isn't 0. Never pre-fill defaults inside a macro
  (GCC/Clang warn on overridden initializers, and `_Pragma` can't silence it inside an expression).
- Backend selection is build-time only, never in user code.
- Users never see draw commands, renderers, arenas or GPU types unless they include `bare/bare_core.h` or
  `bare/bare_backend.h`.
- Before adding API: can it be one call with good defaults? If an example needs more than ~10 lines to show a
  feature, simplify the API.
- Two loop styles: `while (bare_frame())` (default) and `bare_run(frame_fn, user)` (required on sokol_app and the
  web, works everywhere). Both go through `bare_ctx_begin` / `bare_ctx_end`.

## Decisions (don't change without asking the user)

- C11, no C++. Shaders are the only non-C code, and `bindings/`: each language's layer is written in that language.
- After a change to `include/bare.h`, run `python bindings/generate.py` (needs pycparser) and commit what it writes.
- Prefixes: `bare_` functions, `Bare` types, `BARE_` macros and enum values.
- Layers: **core** (layout, styles, animation, interaction → flat draw commands: rect, text, image, clip push/pop)
  never includes SDL/sokol/GPU headers; **renderer** (`BareRenderer`) turns draw commands into GPU calls;
  **platform** (`BarePlatform`) does window, input, time, clipboard.
- Backends: SDL3 with the SDL3 GPU API first; sokol (sokol_gfx + sokol_app) later. Interfaces stay backend-agnostic.
- Immediate-mode API with retained state keyed by stable element IDs (`BARE_ID("save")`, `BARE_IDI("row", i)`,
  automatic from parent + call site otherwise).
- Flexbox layout (direction, padding, gap, grow/shrink, fixed/fit/grow/percent, alignment). Grid later.
- Rounded rects, borders, soft shadows via an instanced SDF fragment shader. One shader source (`shaders/bare.glsl`),
  cross-compiled per backend (glslc + SDL_shadercross; sokol-shdc later). Compiled blobs committed.
- Animation: every animatable property (position, size, colour, opacity, radius, shadow, scale) transitions with easing
  (linear, ease-in/out, cubic-bezier) or springs (response + damping ratio); interruptible without jumps.
- Memory: per-frame arena; no malloc in the steady-state frame.
- Interaction: hit testing respecting clip and z-order, hover/press/click per ID, scroll wheel.
- Deferred: text input/editing, keyboard focus/tab, drag and drop, touch gestures, IME, scripting, grid.
- Dependencies via CMake FetchContent at pinned versions (SDL3, stb). Nothing vendored except the default font.
- Core logic (layout, easing, springs, arena, IDs, hit testing, emit) is unit-tested headlessly: no GPU, no window.
- If a backend needs something the core lacks, fix the abstraction; no backend-specific special cases in the core.

## Layout

```
include/bare.h            public API (most apps include only this)
include/bare/             advanced headers: bare_core.h (headless ctx, draw list), bare_backend.h (interfaces)
src/core/                 the core; no platform headers (see ARCHITECTURE §2 for the file list)
src/bare.c                simple API on top of the core + the build-time backend; beater.c = instant start (last frame shown at launch)
src/picture.c, video.c    background loaders (bare_picture, bare_video_load); thread.h has their lock/thread helpers
src/backend/              media_win32.c (system decoders), record_win32.c (BARE_RECORD encoder), backdrop_win32.c
src/backend/sdl3/         SDL3 platform + SDL3 GPU renderer
src/backend/sokol/        (M9)
src/backend/headless/     no window at all: the platform and renderer that `bare test` runs an app on
src/test/                 the app's side of `bare test`: script parser, targets, mouse and keys, expect, report
tools/bare/               the `bare` tool: test, tree, time (starts the app where no window can show), cc (hints after a failed build)
shaders/                  bare.glsl (boxes, glyphs, images), glass.glsl (liquid glass); generated/ = compiled blobs;
                          denoise/ = bare_denoise's passes; bare_rt / bare_noise / bare_denoise.glsl for apps' shaders
cmake/compile_shaders.cmake  the bare_shaders target's script (glslc + shadercross -> generated/bare_shaders.h)
cmake/BareShaders.cmake   bare_add_shaders(): apps' own GLSL -> a header of BareShaderCode (canvas passes)
assets/fonts/             default font (Inter Latin subset, OFL)
assets/icon/              the logo (logo.png master), bare.ico (every example exe embeds it on Windows), bare-512.png
agents please read … .md  the guide for agents that write apps (at most 600 lines, 32 KB); AGENTS.md points to it, docs/agents/ = its topics
starter/                  a whole small app to copy, built with bare_add_app() (cmake/BareApp.cmake)
bindings/                 Bare for other languages: generate.py + generator/ (bare.h -> raw modules, export lists, abi.c), shared.c
                          (the bare_shared library, -DBARE_BUILD_SHARED=ON), tests/ (parity with C), python/ (the layer)
tests/                    headless tests; bare_test.h is the runner; apps/ + scripts/ + cli.cmake test the bare tool;
                          models/trial.py, apps.py = weak local models writing scripts and apps (by hand, not in ctest);
                          guide.cmake builds and tests every program in the guide's pages
examples/                 one small program per feature; fluid/ = canvas showcase with its own shaders
bench/                    benchmarks vs the browser (bench.ps1; README.md has the method and results)
neural/                   the learned denoiser (Python, PyTorch): dataset.py loads / checks pathtrace dumps,
                          make_dataset.py renders a training set (docs/DENOISER.md §9)
docs/                     ARCHITECTURE.md, ROADMAP.md, GUIDE.md, TESTING.md (how to use `bare`; its examples run in ctest)
```

## Conventions

- 4-space indent, braces on the same line, `snake_case` functions and variables, `PascalCase` types.
- Public: `bare_name`. Internal across core files: `bare__name` (double underscore) declared in
  `src/core/internal.h`. File-local: `static`, no prefix needed. Macro internals: `BARE__NAME`.
- Public functions that macros expand to end in `_` (`bare_box_`) and are documented as not for direct use.
- No globals in `src/core/` except the current-context pointer in `context.c`; everything else hangs off
  `BareContext`. App state and the backend pair live in `src/bare.c`.
- Draw-command unions are named `as` (`cmd.as.rect`), not anonymous.
- Floats for geometry, in logical pixels; physical pixels only in the draw list and backends.
- No allocation in per-frame paths except from the frame arena. All heap use goes through `BareAllocator`.
- User mistakes (unclosed container, duplicate ID) log a clear message with file:line and recover; they don't crash.
  `BARE_ASSERT` is for Bare's own invariants.
- Keep files small and readable (aim under ~600 lines); comments explain *why*, not what.
- Every testable change gets a headless test in `tests/`.

## Build and test (Windows)

Toolchains present: MinGW-w64 GCC + Ninja (`J:\msys\mingw64\bin`) and MSVC Build Tools 2022 (CMake bundled).
Shader tools: `glslc` (GLSL → SPIR-V, on PATH) and SDL_shadercross 3.0.0 (SPIR-V → DXIL / MSL / reflection JSON) at
`tools\shadercross\SDL3_shadercross-3.0.0-windows-VC-x64\bin\shadercross.exe`. That build came from the official repo's
CI on 2026-09-03 (commit `1ff05bec57`, there are no releases), so `tools/` is local-only: never commit it. Only the
generated shader blobs are committed. Usage: `shadercross in.spv -s SPIRV -d DXIL -t fragment -o out.dxil`.

MinGW is not on PATH by default: prepend `J:\msys\mingw64\bin` for the build (in bash, do it in a subshell: it
shadows the Windows `python` that has PIL).

```powershell
$env:PATH = "J:\msys\mingw64\bin;$env:PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=gcc
cmake --build build
ctest --test-dir build --output-on-failure
.\build\bin\glass.exe
```

Executables land in `build\bin\` (MSVC: `build-msvc\bin\Debug\`). The first configure downloads SDL 3.4.20 (~2 min).

**Testing an app without a window** ([docs/TESTING.md](docs/TESTING.md)): prefer this to opening an example. Nothing shows on the desktop.

```powershell
.\build\bin\bare.exe tree build\bin\widgets              # the names of everything in it
.\build\bin\bare.exe test build\bin\widgets my.test      # my.test: lines like  click checkbox "Night mode"
.\build\bin\bare.exe time build\bin\widgets              # startup, a Release build for real numbers
```

**Checking rendering by eye:** `shot "a.png"` in a `bare test` script, or
`BARE_CAPTURE=C:\path\out.bmp` (+ `BARE_CAPTURE_FRAMES=N`), which saves frame N and quits;
convert with PIL and look at it. **Video:** `BARE_RECORD=C:\path\out.mp4` (+ `BARE_RECORD_SECONDS`, default 10;
`BARE_RECORD_FPS`, default 60) records every frame on a fixed clock to H.264 and quits (Windows; faster than real time
for light UIs); pull frames back out with `J:\msys\mingw64\bin\ffmpeg.exe` to check motion. `SDL_GPU_DRIVER=direct3d12|vulkan` forces a GPU driver (both must match pixel for
pixel). `BARE_GPU_DEBUG=1` enables the GPU validation layer.

MSVC (no developer prompt needed with the VS generator):

```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022"
cmake --build build-msvc --config Debug
ctest --test-dir build-msvc -C Debug --output-on-failure
```

Options: `-DBARE_BACKEND=SDL3|SOKOL`, `-DBARE_BUILD_TESTS=ON`, `-DBARE_BUILD_EXAMPLES=ON`,
`-DBARE_DEFAULT_FONT=ON`, `-DBARE_TESTABLE=ON` (OFF: no `bare test` in the library), `-DBARE_BUILD_BENCH=ON` (Release; see `bench/README.md`), `-DBARE_BUILD_SHARED=ON` (`bare_shared` and the bindings' tests). Regenerate shader blobs: `cmake --build build --target bare_shaders`.
CI: `.github/workflows/examples.yml` builds and tests on Windows (MSVC, static CRT), Linux (Ubuntu) and macOS (Apple
silicon) on every push to main that touches source (not README, licence or docs), then publishes every example as a
release `build-N`. Packaged builds set `-DBARE_EXAMPLE_ASSETS=assets/` (files beside the exe, relative to the working directory).
Both compilers must build warning-free; the API header is checked with `-Wall -Wextra -Wpedantic -Wshadow` and `/W4`.

## Session workflow

One roadmap milestone per session: write the code, write headless tests, build with both compilers when practical,
run tests and the milestone's example, fix failures, then update **Current status** below and tick the milestone in
`docs/ROADMAP.md`. After changes to the renderer, the frame loop or core hot paths, **ask the user** before running
`bench\bench.ps1` (its windows are pinned on top of everything, fullscreen apps included; or give them the command),
then update `bench/README.md` and the **Optimizations** list below. Keep `docs/GUIDE.md` (the user-facing tutorial) and the web parity checklist in the roadmap true.

**Commits:** author CoolN. Never add a `Co-Authored-By` trailer (the user's rule); the Claude credit lives in
`README.md` instead. Commit only when the user asks or a milestone is done.

## Audit notes (2026-11-24)

- Hardened arena/header allocation arithmetic and unsigned GPU handle validation; rejected gaps in extra render targets.
- Added regression coverage for overflowing allocations, UINT32_MAX handles, target gaps and NULL document text with a positive length.
- Glass backdrop allocation is deferred until glass is drawn; failed target allocations are retried. Runtime GPU validation and memory measurements remain outstanding.
- Failed file-dialog event delivery frees its payload. Concurrent dialogs and shutdown during a dialog still need lifecycle testing.
- GCC and MSVC Debug builds and headless suites passed before the final document regression; see current audit validation for the final run. MSVC reports existing CRT deprecation and Singularity C4701 warnings.

## Current status

**2026-12-30 (later): scrolling with the middle button (`src/core/scroll.c`, `pan_*`).** On by default in every scroll box, as in browsers:
hold and move, or click and move until the next press, the wheel or Escape. `bare_set_middle_scroll(false)` turns it off in every window. A click
on something that reacts to the mouse (`bare__reacts`) starts nothing, so `.middle_clicked` stays usable; so rows with a hover look scroll
only by holding. `BARE_EVENTS` has `mdown` / `mup`; `bare test` has no middle button. Not checked with a real mouse.

**2026-12-30: the guide for agents (branch `agent-guide`, ROADMAP).** One page teaches a model to write a Bare app; eight topic pages in
`docs/agents/`, `starter/` to copy. `ctest -R guide` builds and tests every program on them, so run it after changing a page (a change to a
page alone doesn't start CI). New beside the old API: `bare_fmt`, `bare_every`, `int` sliders, `.label` on any box, `bare_add_app()`. `bare cc`
(`tools/bare/cc.c`) runs the compiler and explains its errors, with the names that exist; `bare test` hints at causes that Bare knows
(`src/test/hints.c`): one hint per failure, and only when it is surely right. Weak models copy the programs and skip the text: change the
programs first. Measured (`tests/models/apps.py`, TESTING.md), held-back apps of 6: `gemma4:12b` 5.3 (the sweet spot), `gpt-oss:20b` 5.0,
`gemma4:e4b` and `qwen3:14b` 3.0 (aim 4), `llama3.2:3b` 0; with only the README 0 to 0.3. Whoever changes the guide
doesn't read `tests/models/held_back.py`. All tests pass on Windows (GCC 923, MSVC 903), Arch (Clang) and macOS 26 (Intel, 8 GPU tests skipped). Limits: not run on Apple silicon or Ubuntu; an app that
reads Enter in two ways can get a wrong hint about it.

**2026-12-28 (later): one hidden desktop for all `bare test` runs (branch `one-test-desktop`, Windows).** Each run made its own, and Windows'
compositor (`dwm.exe`) works for every new one. Measured from a fresh sign-in at 10 runs a second, in % of a core while a window moves: 15
before, 22 after 1,800 runs on one shared desktop, then 50-60 after 1,800 with one each, and still about 45 a few minutes later. The frame rate stayed at
200, so this is a likely cause of the user's lag, not a proven one. `spawn_win32.c` opens `bare-test`; `waitfor.exe` keeps it for 5 minutes
between runs. Test: `one_hidden_desktop`. All 515 tests pass with GCC and MSVC. Limits: the load with the fixed tool was measured only on a
busy PC, which says nothing; a run after one with administrator rights makes its own desktop (untested).

**2026-12-28: Bare for other languages, Python first (branch `language-bindings`, bindings/python/README.md).** One shared library,
`bare_shared`, that exports exactly `bare.h`; `bindings/generate.py` writes the raw module and export lists from the header, and a
handwritten layer per language sits on top. Python (ctypes, 3.10+): everything but the GPU programming calls, which stay raw.
`bare.h` gained `bare_free`. Automatic ids hash the *address* of the file name, so a layer keeps one C string per file for ever.
Tests (`python_*`, `bindings_*`): layout of every struct against the C compiler, apps driven by `bare test`, and `python_parity`: the
widgets example has the same `bare tree` in C and Python. 1,000 boxes: ~3.5 ms of Python. All 531
tests pass with GCC and MSVC, all 514 on Arch (Ctrl+C there on SDL's offscreen driver); on macOS 26 (Intel) the Python tests ran by hand
with its Python 3.9, as ctest wants 3.10, and Ctrl+C and the generator weren't checked. Not done: C++, Rust, Go, packages
for download, a run by hand with a real mouse and keyboard.

**2026-12-27: invisible testing (branch `invisible-testing`, TESTING.md, ARCHITECTURE §14).** `bare test APP script` runs an unchanged
app with nothing on the desktop: `BARE_TEST` makes `bare.c` take `src/backend/headless/` (no SDL video, virtual clock, `soft.c`
draws), `src/test/` runs the script's commands between frames as real mouse and key events, and `tools/bare/` starts the app on a
hidden desktop with an empty home folder and judges the report. `bare tree` (`--all`: source lines, layout mistakes), `--gpu`,
`bare time`. New for apps: `.disabled` on boxes and `bare_input`; one more frame after input that reached an element. Tests: `cli_*`,
`docs_*` (the examples of TESTING.md). Weak models (`tests/models/trial.py`, within three tries): `qwen3:14b`
solves 5 of 6 tasks, `llama3.2:3b` 2 of 6; most first misses are `visible` or `present` after a target. Linux (Arch VM, GCC and clang) and macOS 26
(Intel VM): all 497 tests pass, `--gpu` skipped on macOS. Limits: not run on Apple silicon (CI last ran on 1714da6); `--cold` never ran with administrator rights;
`bare_rt` apps can't be tested; see TESTING.md for what counts as visible.

**2026-12-26: a window that the CPU draws (branch `cpu-window`).** `bare_window_cpu(true)` draws with `soft.c` and closes the GPU
device, or makes none when it is called before the window opens. A canvas wakes the device for 4 seconds. Windows ignores GDI in a
window that had a flip swap chain, so after a live change the pictures go to a child window (`picture_pane` of the platform).
`bare_set_corner_limit` limits the corner radius. Limits: Windows only; the call does nothing on other systems.

**2026-12-26: fast start (branch `fast-start`, ARCHITECTURE §15).** `soft.c` draws the first frames on the CPU while a
thread makes the GPU device (`init_early`, `pending`), with the row work shared between threads. `bare_window_early`,
`.prepared` + `bare_window_start`, `.maximized` and `bare_window_set_size`. Tests: `test_soft.c`. `BARE_SOFT=0|only`.
Limits: Windows only; a device that fails is untested.

**2026-12-24: several windows (branch `multi-window`, ARCHITECTURE §15).** `bare_window_new` / `bare_use`, one window's
frame open at a time; `BareShared` (`src/core/internal.h`) holds images, shaders, buffers, fonts, atlas, GPU queue, theme
and key bindings for all contexts (`bare_ctx_create_shared`). `BarePlatform` and `BareRenderer` are per window (`self` =
the window; `add_window`, `BARE_RENDER_NO_WAIT` / `_RESOURCES`). Overlay options, lasting anchors (`src/place.c`),
`bare_monitors`, `bare_files_over`. `.transparent` works on Windows (`see_through_win32.c`: read back,
`UpdateLayeredWindow`), with `.desktop_glass` for glass over the real desktop. UI Automation has a bridge per window.
Tests: `test_shared.c`, `test_place.c`; example: `examples/windows.c`. Limits: `bare_rt` (Diligent) has one window;
`atspi_linux.c` serves one window (a second one overwrites its state: fix before several windows on Linux);
see-through is opaque on Linux and not run on a Mac. The main window has no `BareWindow` handle. Not recorded here yet:
the frame cost of see-through windows, idle CPU with 8 windows, handles and memory after `--churn 200`.

**2026-12-01: learned denoiser v1 trained (DENOISER.md §9).** Dataset of 64 shots (J:are_data, 40 GB). On 8 held-out
shots the small model (32k multiply-adds a pixel) scores 37.7 dB vs bare_denoise's 35.2 (frames 0-3: 37.2 vs 34.3),
relMSE halved, the same flicker; big (93k) is barely better. Not yet: real-time size (~3x over budget), the
bare_compute port, foliage / hair data, scenes other than the room. Runs in J:are_runs.

**2026-11-30 (later): learned denoiser started (DENOISER.md §9, phase 5b).** Its training data is done, the
network isn't. `bare_canvas_read` (WebGL's readPixels: queued in call order, `done` at frame end with the stored
format; SDL GPU and Diligent; `test_gpu.c`); D3D12 = Vulkan byte for byte. `examples/pathtrace`: `seed=` (seeded
room variations and camera paths, `dataset.c` + `pathtrace.h`), `dump=` / `frames=` / `size=`, `ref spp=` (each
frame's reference, 32 samples a presented frame: 7.6x faster, identical). `neural/dataset.py check` (noisy mean =
reference within 1 %, motion vectors verified by warping), `neural/make_dataset.py`. Found: Diligent windows have a
~6 ms per-frame floor whatever the size or vsync (Present(0) changed nothing); not investigated. Not done: rendering
the dataset (~43 GB for 64 x 32 frames at 640x400; where to keep it is the user's call), the network, inference.
22 suites pass on GCC, GCC + bare_rt and MSVC.

**2026-11-30: startup.** D3D12 device made once, early (`src/backend/sdl3/d3d12_warm.c`): `hello` shows its window
at ~250-280 ms instead of 480-610. Then **the Beater** (`src/beater.c`, the user's name for it): the last frame is
saved at quit (`BareRenderer.last_frame`, the scene texture read back) to the user's cache folder, one file per exe +
title, and shown at the next start through SDL's software window surface (`BarePlatform.show_picture`, GDI on
Windows) before the GPU device exists; the first GPU frame replaces it. Off for captures / recordings / scripts /
fixed clocks, transparent and parented windows, `.no_snapshot`, `BARE_BEATER=0`, `bare_rt` (no `last_frame` yet).
Checked by timed screen grabs of `cards`: picture at ~45-50 ms after launch (Python's launch and polling included),
identical to the live UI from then on, no flash at the hand-over; Windows' own open animation fades it in over
~150 ms. `tests/test_beater.c`. Not run on macOS / Linux (SDL's window surface is there; the hand-over to the GPU
isn't verified), `bench.ps1 start` not rerun.

**2026-11-29: fixes from Screen+'s first macOS tester.** Transparent windows: SDL's GPU API refuses to claim a
window made with `SDL_WINDOW_TRANSPARENT` (every driver), so `.transparent` never worked; the window is now made
opaque and turned see-through after the claim (`src/backend/sdl3/see_through_mac.c`, macOS only, through the
Objective-C runtime from C; elsewhere it logs and stays opaque). The wheel no longer undoes `SDL_MOUSEWHEEL_FLIPPED`,
so macOS natural scrolling is followed as in a browser. Not run on a Mac yet.

**2026-11-28 (later): denoiser phase 3 and upsampling (docs/DENOISER.md §0).** Seven guides (`specular`,
`reflection_motion` added; metalness in `albedo.a`; `BARE_DENOISE_TARGETS(g)`; `bare_denoise_write` demodulates by
base × (1 − metal) and F0). Every pass runs diffuse and specular side by side; specular follows the reflection's
virtual motion on smooth surfaces (the app writes it), falls back to the surface's motion with a short history, and is
blurred by roughness. `BARE_DENOISE_SPECULAR` view. Upsampling: `bare_denoise(.width, .height, .jitter)` (up to 4×,
only the resolve runs at the picture's size) and `bare_denoise_jitter()` (Halton). `examples/pathtrace/`: glossy
coated floor, metal written as specular, virtual motion by the mirror equation, the gold ball seen through as a
mirror when ray traced, `merged` (phase 2's single signal) and `scale=`. On the new scene, split vs merged: 34.1 vs
31.2 dB still at 64 frames, 33.4 vs 30.0 orbiting, 33.7 vs 33.4 ball moving; traced at 0.75: 33.3-34.0 dB, at 0.5:
31.1-33.0. Cost 1.8 ms native at 1280×800 (one signal was 1 ms), ~0.5 ms with 640×400 guides; D3D12 = Vulkan within
1/255 (scratch bench on plain `bare`). 21 suites on GCC and MSVC, warning-free. Not done: ReSTIR (phase 4's other
half), skipping specular where there is none, sub-pixel detail through glass when upsampling, the Arch VM, a real
mouse.

**2026-11-28: compute shaders and a real denoiser (docs/DENOISER.md, phases 1-2 of 5).** `bare_compute` /
`BareBuffer` / `.storage` canvases (`src/core/compute.c`; SDL3 GPU and Diligent; `examples/compute/`,
reaction-diffusion). `BARE_MAX_TARGETS` 8. `hit.prev_position` (scenes keep last frame's transforms, binding 19).
`bare_blue_noise()` (`src/core/bluenoise.c`, void-and-cluster at run time) + `shaders/bare_noise.glsl` (a random
shift per frame and per 4 dimensions: stepping all dimensions by the golden ratio put 2D samples on a line and the
reference never converged). `bare_denoise` (`src/core/denoise.c`, `shaders/denoise/`, `shaders/bare_denoise.glsl`):
five guides, six fragment passes (prepass with the 1/depth slope so no camera is needed; temporal with a fast history
for anti-lag; history fix; blur and recurrent post-blur sized by hit distance, history and roughness; resolve with
TAA), state per call site, `BareDenoiser` to plug in another (DLSS RR and our own trained model are phase 5).
`examples/pathtrace/` uses it (SVGF removed; glass seen through by primary surface replacement; `ref`, `ballt=`,
`view=`); `bench/denoise_eval.py`. Against the old SVGF it wins every scene measured (PSNR 33.0 vs 26.3 dB after 4
frames still, 32.7 vs 30.6 orbiting, 32.9 vs 30.9 with the ball moving); ~1 ms at 1280×800, D3D12 = Vulkan within
1/255. Tests: `test_denoise.c`, `test_noise.c`, compute in `test_gpu.c` / `test_spirv.c`; 21 suites pass on GCC and
MSVC, warning-free. Not done then: phase 3 (done later the same day), residual flicker ~2.5/255, bright box edges under jitter; the Arch VM not run; not checked by hand with a
real mouse.

**2026-11-27 (later): ray tracing, opt-in.** `-DBARE_RT=ON` builds a second library, `bare_rt`: Bare on Diligent
Engine 2.5.6 (Vulkan, FetchContent, MinGW only so far: MSVC needs ATL) instead of SDL's GPU API; plain `bare` is
unchanged and downloads nothing. `src/backend/diligent/renderer_diligent.c` matches the SDL renderer pixel for pixel
(hello, shapes, glass, text, cards, fluid, draw, ocean); `dg_defaults.cpp` is the one C++ file (Diligent's struct
defaults); `src/backend/spirv_names.c` names SPIR-V bindings for Diligent. API: `BareMesh`, `bare_scene` /
`bare_scene_move` / `bare_scene_free` (`src/core/scene.c`, ops `BARE_GPU_SCENE_*`), `.scene` on passes and draws,
`bare_ray_tracing()`, `BareRenderer.ray_tracing`; `shaders/bare_rt.glsl` (`bare_trace`, `bare_occluded`, PCG
random, cosine directions; inline ray queries, so path tracing is an ordinary pass); `bare_add_shaders` compiles
shaders that include it for Vulkan 1.2 only. `scene_diligent.c`: a BLAS per mesh, a TLAS rebuilt lazily after
moves, triangle / mesh storage buffers. `examples/pathtrace/` (Cornell-style room, glass and metal, progressive path
tracing or real-time ray traced) with an SVGF-style denoiser made of passes (reprojected history, luminance moments,
five edge-avoiding a-trous blurs; ~0.3 ms at 1280x800). Tests: `test_scene.c`, `test_spirv.c` (a ray-query shader).
Not done: glass stays grainy while moving (filtered lightly to keep refraction sharp), MSVC / Linux / macOS for `bare_rt`
(Metal is commercial-only in Diligent), Vulkan validation (no layer installed here), Release size of `bare_rt` exes
(Debug: ~108 MB vs 19 MB). `C:\dil-msvc` is a leftover clone to delete by hand.

**2026-11-27:** `examples/lasttrain/`: a walkable J-horror scene after a three.js short the user showed ("Last Train ·
01:17 AM"), in its MiniDV look but not a copy: a train car (48 fluorescent tubes as line lights, some flickering or
dead), a door display that glitches from "???" to 東京, the doors opening onto a flooded platform with a rusty sign, a
huge flooded hall with a car hanging in a skylight beam (its shadow cut from the beam), rain, falling water, mist; a
camcorder HUD, lens, grain and tape tears. Deferred-ish: instanced shapes into colour + normals + depth, SSR (only on
near-mirror surfaces: wet patches, glass, chrome), AO pass, analytic lamp in-scatter, bloom. Signs are painted at
startup with `bare_text_pixels` (Yu Gothic). WASD / drag / E (doors) / F (fly) / H (HUD) / wheel (zoom); drop a sound
file or pass `sound=`. ~10 ms a frame at 1600×900 whatever the render scale (the `draw` example measures 7.6 ms
the same way, so this looks like a pacing floor, not GPU load; not investigated). GCC = MSVC pixel for pixel; D3D12 vs
Vulkan differ by 0.3/255 on average. Found: on D3D12, a no-UV `bare_pass` whose shader `texelFetch`es a depth canvas at
`gl_FragCoord` fails pipeline creation (Vulkan is fine); the example samples by UV instead. Bare itself not fixed yet.
Lesson: per-instance ids (material numbers) passed as varyings must be `flat`, or interpolation lands a hair off and
`==` picks the wrong branch on scattered pixels. Not checked: a real mouse / keyboard, the sound by ear.

**2026-11-26, Linux:** built and run on Arch Linux (the user's VirtualBox VM, `ssh -p 2222 coolninja@localhost`,
repo in `~/src/Bare`): GCC builds warning-free, all 14 test suites pass, and 17 examples render correctly when captured
with `SDL_VIDEO_DRIVER=offscreen` on Mesa's software Vulkan (lavapipe; the VM has no GPU Vulkan). One fix: generated
shader headers wrote `NULL`, which `bare.h` doesn't define off Windows; they write `0` now. Not checked: a real X11 /
Wayland window, input, or a hardware GPU on Linux; `bare_picture` and backdrops have no Linux backend.

**2026-11-26:** depth buffers for `bare_draw` (`BARE_DEPTH` canvases: D32F, falling back to D24 / D16, sampleable
where possible; `.depth`, `.depth_test`, `.depth_read_only`, `.clear_depth`, `.depth_clear`; a depth canvas can be a
later pass's input), tested in `tests/test_gpu.c`, shown by the cubes in `examples/draw/`. `examples/ocean/`: a
Tessendorf FFT ocean (JONSWAP, three cascades 450 / 53 / 7.3 m in one atlas, Jacobian foam that builds and fades) on
a polar ring mesh around the camera, sky and coast, glints, crest light, spray, Snell's window and murky water with
light shafts from below, a lens that can straddle the waterline (meniscus), a camera that rides and leans with the
swell (a 1×1 probe canvas), depth of field, motes and bubbles, bloom, ACES, a cool grade, grain and a 2.39 letterbox;
WASD / Space / Shift to fly anywhere, above or under; a frosted glass panel of sliders. Tuned against a UE5 water
clip the user gave (overcast, low camera): the water's mean colour matches it closely, the sky and foam less so.
~5-8 ms a frame at 1600×900. D3D12 and Vulkan agree to within 2/255 on 99.75% of pixels: foam and spray flecks
differ where float drift tips a threshold over many frames (the FFT's sin/cos differ per driver), so not pixel-identical.
Later the same day: `bare_canvas(.mipmaps = true)` (chain rebuilt after each pass or draw, trilinear + 8x anisotropic)
and `BARE_MAX_INPUTS` 16, both tested in `tests/test_gpu.c`. The ocean bakes a 4 m detail tile at startup
(`detail.glsl`: 160 ripples 3-30 cm long that tile seamlessly, bubbly foam pitted with holes of three sizes, foam
lace); two drifting layers of it roughen the surface, varying with gusts (cat's paws), calm slicks and which wave
faces meet the wind; the cascades' derivatives are mipmapped too, and the lens focuses on the middle of the picture
(never beyond 4.5 m). D3D12 vs Vulkan now differ on ~5% of pixels at more than 2/255 (0.5% at more than 20/255):
foam and ripples, from per-driver float maths in the simulation (1.4% with mipmaps off) and SDL's mip generation.
Then the look again, measured against the clip: an overcast sky brightest overhead (CIE overcast), a cloud deck
whose thin parts glow and thick parts darken, breaking up towards the sun, a dark low deck with a pale strip at the
horizon; a contrast S-curve and teal split tone in `final.glsl`; less saturated water; a young wind sea (17 m/s over
10 km of fetch, chop 1.45, foam 0.8). Sky colour now within ~10/255 of the clip; the water is still a little bluer.
Then a lens shade in `final.glsl` with Cinema on (light falls off around a point up and right of centre: the left
side and bottom go dark, as measured off the clip), and whitecaps gathered into wave groups (non-repeating noise moving
at the group speed, the long waves' crests and gusts) instead of repeating with the 53 m and 7.3 m tiles; the
displacement maps are mipmapped and far foam shows as its coverage, not a threshold.

**2026-11-25 (latest):** media for apps. `bare_sound_load` (Media Foundation: any audio, or a video's soundtrack, to
float samples; WAV via SDL elsewhere), `bare_sound_play_at` / `bare_sound_stop` / `bare_sound_position` /
`bare_sound_length` / `bare_sound_samples` (voices now stream from the samples by SDL's get callback and know their
position; on a fixed clock plays are virtual, following `bare_time`, so recordings stay in sync).
`bare_video_load` / `bare_video_pixels` / `bare_video_info` / `bare_video_free` (`src/video.c`: a thread a video,
`bare__media_reader_*` in `media_win32.c`, a ring of frames just ahead of the asked time, seeks on jumps).
`bare_file_dropped()` (SDL drop events; `BARE_EVENTS` gained `N:drop:path`). `src/thread.h` (shared by picture.c and
video.c). `tests/test_media.c` (WAV and MP4 written then decoded, read in order, seeked). `examples/ascii.c`: drop a
video or song; Picture view (frame to characters, auto levels, white / green / amber / true colour) and Sound view
(2048-point FFT, log bands, mirrored spectrum); checked by scripted drops + `BARE_RECORD`, real time on SDL's dummy
audio driver, GCC and MSVC. Not verified: audio heard through speakers, a real drag from Explorer, long films (memory
of a decoded soundtrack is ~23 MB a minute), non-Windows (video fails, sound reads WAV only). Cost: ~5 ms of CPU a
frame for ~12k characters of text (Bare's text layout), ~3.5 ms more with video decoding.

**2026-11-25 (later):** `BARE_RECORD` (any Bare app to an MP4: `BareRenderer.read_frames` hands each presented frame
to a `BareFrameSink`; `src/backend/record_win32.c` encodes H.264 with Media Foundation's sink writer; `tests/test_record.c`).
`examples/voice.c`: a voice-input card shown two ways (A: ASCII hill, B: glowing dot grid; particles fly from the hill
into each word, which condenses out of a blur; listening → thinking → done, a 14 s loop; `--at T` holds the clock), all
plain boxes and text, ~1000 elements a frame. Recorded to `examples/voice.mp4` (840 frames in 5.6 s). Not done: macOS /
Linux encoders, audio; the voice example's button only restarts the script (no microphone).

**2026-11-25:** frameless windows (`bare_window_with`, `.window_drag`, `bare_window_minimize/maximize/close`) and
`bare_window_backdrop()` (Windows: the live desktop behind the window by DXGI Desktop Duplication on a worker thread,
the window excluded from capture with `WDA_EXCLUDEFROMCAPTURE` only while it moves, capturable at rest; `src/backend/backdrop_win32.c`), so glass bends what's
really behind the window. `bare_image_update`. `bare_picture` (src/picture.c: up to 4 worker threads in two passes (small files, then big
ones and video), early pictures (shell thumbnail cache, first frame), GIFs streamed a frame at a time; Windows shell cache,
WIC and Media Foundation (D3D11 DXVA, scaled on the GPU, CPU fallback) in src/backend/media_win32.c, nothing on other
systems yet) and `.image_fit = BARE_FIT_COVER`. Glass now copies only the region it bends (`blit_region`). Screen+'s
Bare window (`Wallpaper+/ScreenPlus/src/ui_bare`) is the first user. Not done: macOS/Linux backdrops (they return 0).

**2026-11-24: M1, M1.5 (liquid glass), M2 (flexbox layout), M3 (interaction), Canvas (custom GPU shaders), M4
(animation), M5 (text and images), M6 (clipping and scrolling), M7 (style system), M7.5 (BareType: focus, fields,
rich text, the editor) and M8 (widgets) done, plus `examples/write/` (a Markdown / txt editor on liquid glass).**
The user put M9 (sokol) and M10 (web parity) on hold. Open: the hand checks below, the optimizations below.

- Works: window (hidden until the first frame), SDL3 GPU renderer (D3D12 and Vulkan give pixel-identical output),
  instanced SDF boxes with radius, border, Gaussian shadow, opacity; idle CPU 0 after startup; clean close.
  Examples: `hello.c` (the 8-line program), `shapes.c`, `glass.c`, `layout.c`, `buttons.c`, `cards.c`, `text.c`,
  `scroll.c`, `styles.c`, `editor.c`, `widgets.c`, `code.c`, `write/`, `glass_motion/`, `fluid/`, `draw/`, `ocean/`. 14 test programs
  pass on GCC and MSVC; everything builds warning-free on both. Bare also builds as a subproject
  (`add_subdirectory`), with tests and examples off by default there.
- Layout (M2): rows, columns, stacks; fit / fixed / grow (CSS flex: 1 with freezing at min/max) / percent / BARE_ZERO;
  min/max; shrink down to min-content (fixed and percent never shrink); padding, gap, all align and justify modes.
  Retained node store with eviction; automatic IDs from parent + call site + per-site counter; duplicate IDs logged
  once with both call sites. `BareState.rect` is last frame's drawn rect. `layout.c` example checked by capture.
- Liquid glass: `.glass` refraction through a curved rim, dispersion, frost, rim light, merging of `.merge` siblings;
  `.offset` (unsnapped) and `bare_stack` added for it. Checked by eye via captures, including 3x zooms of edges.
- Interaction (M3): hit list from the last drawn frame, hover/press/click/right-click chains (DOM bubbling), `.hover` /
  `.press` looks applied the same frame, `.cursor`, `.passthrough`, rounded-corner and clip-aware hits, keys
  (layout-aware), focus loss releases everything, wheel offsets stored per scroll container. `.scale` works
  (visual transform about the centre, composed with `.offset`, drawn and hit-tested).
- Animation (M4): `.animate` / `.animate_layout` with `BARE_EASE` (cubic-bezier, CSS values) or `BARE_SPRING`
  (closed-form, dt-independent); every look and the layout rect animate; retargeting keeps value (and spring velocity);
  positions are relative to the parent (children ride along), and an id moved to another parent glides from where it
  was; transparent ends keep the colour; animating elements are drawn unsnapped; first appearance never animates.
  Channel sets (30 floats each) come from a pool only for elements that animate (`src/core/anim.c`). `cards.c`
  (springy shuffle button, cards gliding between columns, widen switch) checked by mid-flight captures from a scratch
  build; idle CPU is 0 after settling.
- Glass in motion (after M4): glass settings are animation channels (amount, refraction, depth, blur, dispersion,
  shine, zoom, light, tint); turning glass on/off condenses/dissolves it; new `BareGlass.zoom` (loupe magnification)
  and `.light` (rim light angle) in `shaders/glass.glsl` (blobs regenerated). `examples/glass_motion/` (own shaders:
  dunes, petals, colour wheel, icons) loops five glass moments timed against a reference video the user gave (sampled
  frame by frame in the browser): lens condense/dissolve, capsule light sweep, loupe lift + magnify + glide, loupe →
  red capsule morph with a checkerboard opening behind, switch knob turning to glass while held. Gaps: no text (M5),
  no rotation (the reference's tilted entrance), backdrops are look-alikes, not the reference's footage.
- Text and images (M5): `bare_text` / `bare_textf` with `.size`, `.line_height`, `.align`, `.nowrap`, `.font`,
  `.color`, colour inherited from `.text_color` (white by default); `bare_font_load` / `from_memory`;
  `bare_image_load` (stb_image: PNG, JPEG, BMP, GIF, TGA). Font backend interface in `bare_core.h`
  (`BareConfig.fonts`), stb_truetype by default (`src/core/font_stb.c`); `src/core/text.c` has UTF-8, line breaking,
  the glyph cache (three sub-pixel phases) and the shelf-packed R8 atlas (1024² growing to 2048², one upload per
  frame). Inter 4.1 Regular, Latin subset with kerning (36 KB, `assets/fonts/`, embedded by `cmake/embed_file.cmake`).
  stb comes from FetchContent as a tarball of a pinned commit. Layout: content-sized cross-axis children now get CSS
  fit-content, so text wraps at its parent's width. `examples/text.c` (paragraph, sizes 10-48, alignment, avatar, a
  glass loupe over the text); captures identical on D3D12, Vulkan and MSVC. Text on glass and glass refracting text
  both work: the fluid panel has real labels on frosted glass, `glass_motion` has "Play" and "Add".
- Canvas: `bare_canvas` (RGBA8 / RGBA16F / RG16F / R16F, nearest, repeat), `bare_shader`, `bare_pass` (up to 16
  inputs, std140 params, blend none/add/over), `bare_add_shaders()` in CMake, `.image` boxes, `bare_image_size`,
  `bare_image_from_pixels`, `bare_pixel_scale()`. GPU ops are queued in `src/core/gpu.c` and run by the renderer
  before the frame. `examples/fluid/` ports Pavel Dobryakov's WebGL fluid sim (MIT; Lively defaults) with a frosted
  settings panel made of Bare boxes (colour dots stand in for labels until M5); it sleeps once the fluid settles.
  Its dither is applied after gamma (the original's grain was a bug). Stirring, sliders and toggles were checked by
  injecting SDL events from a scratch build; captures checked on D3D12, Vulkan and an MSVC build.
- Benchmark (`bench/README.md`, 2026-11-23, RTX 5070, 200 Hz): Fluids in Bare vs the WebGL original in Edge, both at
  200 fps: CPU 7.4-8.2% of a core vs 22-37%; GPU equal (~6%); working set 90-153 MB vs 461-626 MB; 1 process vs
  8-18; idle 0% vs never idle; startup ~650 ms vs Edge 525-720 ms (Edge was faster in the post-M5 run); one
  4.3 MB exe. Unchanged after M5.
- Clipping and scrolling (M6, `src/core/scroll.c`): `.clip` / `.scroll` push scissor clips (inside the border,
  intersected, whole pixels) and cull what's outside; hits respect them. Offsets live on the node, glide on a critically
  damped spring stepped at frame *begin* (the app sees this frame's value), are applied as a pixel-snapped transform
  (sharp text, `.animate_layout` children don't lag), clamp to the content; the wheel chains from inner to outer
  scrollers at their ends, Shift turns it sideways, touchpad fractions are followed directly (`precise`), a notch is
  100 px. Clip/scroll boxes can be squeezed below their content (CSS min-size 0); scroll axes never shrink children.
  Overlay scrollbar = two core-made elements outside the flex flow (draggable rail + bar fading/widening via
  `.animate`); its fade-out uses the new `bare_ctx_wake_time` (bare.c sleeps until then). `bare_visible(i, count,
  size)` declares only visible items; layout reserves the rest (`lead` / `tail`), so headers/footers and the scrollbar
  are right: ~14 us core time per frame for 10,000 rows (~8.5 ms if all declared). `scroll.c` example (10,000 rows,
  a page of sideways strips, glass in a strip) checked by injected SDL wheel/swipe/drag events and captures; D3D12 =
  Vulkan and GCC = MSVC pixel for pixel. Fluid bench after M6: 8.8-9.3% of a core vs 7.6-8.0% for the previous
  commit measured the same hour; the core frame is ~14 us, so this is likely noise but wasn't confirmed (the user
  asked to stop running the bench). Not verified by hand: a real mouse wheel and touchpad.
- Styles and themes (M7, `src/core/style.c`): `.style` chains (base up, then the element, defaults, looks), field
  tables merged one by one; padding/pad, shadow, offset, glass and the animations taken whole; hover/press merged
  field by field; cycles cut and logged once. Deliberate nothings `BARE_CLEAR`, `BARE_START` (alignment renumbered,
  0 = default), `BARE_CURSOR_ARROW`, `BARE_INSTANT`. `BareTextStyle.style` / `.animate`. `BareTheme` dark (default)
  and light, copied into the context (`&bare_theme()->card` is stable), theme styles fade on `bare_set_theme`; the
  theme gives the clear colour (unless `bare_background`) and root text colour. `styles.c` (settings page, theme
  button) checked by captures in both themes and mid-fade; `cards.c` rewritten with styles and real text.
- Focus and text editing (M7.5, `src/core/focus.c`, `edit.c` + `edit.h`, `field.c`, `caret.c`): typing is built
  in, apps map nothing (the user's point: a GUI library must do undo, redo and every shortcut itself).
  `.focusable`, `.focus` look, `bare_focus` / `bare_focused`, Tab / Shift+Tab in declaration order (from the hit
  list), Escape blurs; one ordered queue of keys, text, IME composition and `bare_edit` actions, taken by the
  focused field (a Tab mid-queue hands the rest to the next field). `bare_input(buf, cap, ...)`: single-line,
  `.multiline`, `.password` (dots), `.read_only`, `.tabs`, `.placeholder`, theme `input` style with a focus glow;
  returns `.focused` / `.changed` / `.submitted`. Every shortcut in the roadmap table, PC and macOS variants, as a
  data table (`bare_edit_bind` remaps, `bare_ctx_set_mac_keys` switches); undo / redo with merged typing runs;
  click / drag / double / triple click; overwrite mode; smart Home; paste normalises line breaks; cap never splits
  a code point. Caret blinks by wake times and stops after 10 s: idle CPU stays 0. SDL3: `SDL_EVENT_TEXT_INPUT` /
  `TEXT_EDITING`, `SDL_StartTextInputWithProperties`, `SDL_SetTextInputArea` at the caret, the IME composition
  drawn inline. `examples/editor.c` (sign-up form + search over 5,000 rows) checked by injected events and
  captures; D3D12 = Vulkan. 31 tests in `tests/test_edit.c`.
- Absolute positioning (M7.5): `.position = BARE_ABSOLUTE` + `.anchor` (9 points) + `.x` / `.y`, on boxes and
  text; out of the sibling chain like scrollbar rails, sized from the parent inside its border. Text formatting:
  `.underline`, `.strike`, `.letter_spacing`, `.max_lines` + `.ellipsis` (also `.nowrap` + `.ellipsis`, which
  lets text shrink), `.transform` (ASCII + Latin-1 case), `.opacity`. `text.c` example shows them and a "NEW"
  badge (capture checked).
- Rich text (M7.5, `src/core/font.c`, runs in `text.c`): seven built-in faces (Inter regular / semibold / bold /
  italic / bold italic, JetBrains Mono regular / bold as `BARE_MONO`, Latin subsets, ~220 KB); `.weight` picks the
  nearest face as CSS does, `.italic`; `bare_font_add_face` for loaded families; text `.shadow` (blurred glyphs
  drawn first); `bare_paragraph` + `bare_span` (runs with their own font, size, colour, decorations, background).
  `BARE_SANS` names font 0 where 0 means another default (the editor).
- The editor (M7.5, `src/core/doc.c` + `doc.h`, `doc_edit.c`, `doc_view.c`): `BareDoc` = array of lines pointing
  into the loaded file until edited (not a piece table; 1M lines open at once), BOM and CRLF kept, selections
  shifted by every edit, undo groups with typing-run merging and undo-aware `bare_doc_modified`, find (case / whole
  word). `bare_editor(doc, ...)`: only visible lines laid out (prefix sums of wrapped rows), multiple carets
  (Ctrl+D, Ctrl+Shift+L, Alt+click, Ctrl+Alt+Up/Down), Alt+drag column selection, line moves / copies / deletes,
  indent / outdent, comment toggle, auto-indent with an app indenter, auto-close pairs, bracket matching, soft wrap,
  gutter, current line, ruler, visible whitespace, find / replace / go-to bar, highlighters with per-line end
  states (re-run only from an edit down, budgeted per frame). Editor keys are a scope in the binding table
  (`BareKeyBinding.editor`). The style's padding insets the text (CSS textarea). `examples/code.c` (C, 1M-line log).
  Deferred: regex find, Alt+Shift+arrow columns, drag-to-move, change hooks / decorations / read-only ranges.
- Widgets (M8, `src/core/widgets.c`, only `bare.h`): `bare_button`, `bare_checkbox`, `bare_slider`,
  `bare_list_item`; `tests/test_widgets.c`; `examples/widgets.c` (45 lines). File dialogs: `bare_file_dialog` /
  `bare_file_chosen` (async; `BarePlatform.file_dialog` -> `BARE_EVENT_FILE_CHOSEN`; SDL3's dialogs), and
  `bare_wake_in(seconds)`.
- Write (`examples/write/`: `write.c` app, `md.c` Markdown highlighter / indenter / preview made of Bare elements):
  Write / Split / Read modes with a sliding glass knob, panels gliding on springs, accent-coloured orbs behind
  frosted glass, eight accents, dark / light, sans / mono, a sidebar of open documents, clickable task boxes in the
  preview, Ctrl+B / I / K, zoom, toasts, open / save dialogs. Checked by captures (dark, light, each mode, popover)
  and an injected-event scratch harness (tick a task, type, Ctrl+B, switch mode); GCC = MSVC pixel for pixel.
  Idle: 0 ms of CPU over 6 s once the caret's 10 s of blinking ends (~94 MB working set). Not verified: the file
  dialogs (never opened in a test), a real mouse and keyboard.
- Stand-ins: `layout.c` and `buttons.c` still use grey bars where labels would go.
- Not verified by hand (M7.5): a real keyboard and mouse in `editor.c`, `code.c` and `write/` (everything was
  driven by injected SDL events), the Windows Japanese IME (composition draws, but Inter has no CJK glyphs: composed text shows blank
  until there's a fallback font), macOS keys on a Mac (unit-tested only).
- Not verified: hovering `cards.c` in and out quickly with a real mouse (retargeting without jumps is unit-tested
  and the motion was checked in captures); DPI scale above 100%, including text sharpness at 150%/200% (this display
  is 100%; the core's 1.5x/2x maths and glyph sizes are unit-tested); live window resizing on Windows (SDL's modal
  resize loop may pause drawing while dragging: render from an event watch if so), so reflow and text rewrapping
  were checked only with fixed window sizes; the loupe in `text.c` with a real mouse (captured with a fixed
  position); canvases on Metal (MSL is generated, untested).
- User decisions: both loop styles (`bare_frame` loop + `bare_run`); dependencies via FetchContent; liquid glass was
  the first showcase; ScreenPlus (`..\Wallpaper+\ScreenPlus`) is the first real app to port later; Bare must reach
  full HTML/CSS/JS parity and beyond (tracked in the roadmap's web parity checklist and M10); Bare changes must be
  general features, never shaped around one app; example UIs are built with Bare only; the benchmarks drive
  optimization (rerun them, keep `bench/README.md` current).

## Optimizations (measured, not yet done)

Ordered by impact on the "beats the browser" claim. Numbers from `bench/` on the machine above.

1. **Startup (~250-280 ms in `hello` since 2026-11-30, was ~480-610; Edge measured 525-720 ms).** SDL made the
   D3D12 device twice (~150-230 ms each, the driver's own cost); `d3d12_warm.c` now makes it once on a thread before
   `SDL_Init` (bench/README.md). The floor is that one creation. Ideas left: show the window at once (~30 ms) with
   the background colour or the last session's frame painted while the device comes up; create Bare's pipelines
   lazily (glass only on first use). `bench.ps1 start` not rerun yet.
2. **CPU per canvas pass.** 7.8% of a core at 200 fps with ~55 passes a frame is ~7 us per pass (render pass begin,
   pipeline, samplers, uniforms, draw, SDL's barriers). Profile it; skip redundant binds. Also measure Bare's own
   per-frame cost with a continuous `hello`.
3. **Memory (90-153 MB working set, 158-214 MB private; varies run to run).** Measure `hello`'s baseline; the
   offscreen scene + backdrop mip chain exist even without glass (allocate on first glass use); SDL's D3D12 staging
   and descriptor heaps; the fluid's own textures are ~40 MB.
4. **Binary size (4.3 MB stripped).** Mostly static SDL3 with every subsystem: build it without audio, joystick,
   haptic, camera, sensor, hidapi and SDL_Renderer; `-Os`, LTO, `--gc-sections`. Target: under 1.5 MB.
5. **Glass:** each glass command copies the whole frame and builds its mipmaps; copy only the region behind it and
   share one copy between non-overlapping groups.
6. **Showing a canvas** costs an extra full-screen draw (pass into a canvas, then the box samples it). Later: let a
   pass draw straight into a box's area of the frame.
7. **Canvas API gaps found by the port:** passes into a sub-rectangle (image updates, reading back and compute
   shaders are done).
8. **Text layout per frame:** `examples/ascii.c` spends ~5 ms of CPU a frame laying out ~12k monospace characters
   (70 rows of spans). Profile `bare__text_runs` / emit; cache a paragraph's layout when its text and spans are
   unchanged; a fast path for monospace (no kerning, fixed advance).
