# Bare roadmap

One milestone per session. Each one ends with: code written, headless tests written for everything testable without a
GPU, everything built, tests and the milestone's example run, failures fixed, `CLAUDE.md` "Current status" updated and
the milestone ticked here. Something visible works from M1.

Legend: `[ ]` not started, `[~]` in progress, `[x]` done.

---

## [x] M1: Window, SDL3 GPU, instanced SDF rounded rects

Done 2026-11-23. Not verified on this machine: DPI scales above 100% and live window resizing (see CLAUDE.md status).

**Goal:** the hello-world at the top of `bare.h` opens a window and draws a rounded box with a border and a soft shadow.

- CMake skeleton: `bare_core`, `bare`, `tests/`, `examples/`; options `BARE_BACKEND` (SDL3), `BARE_BUILD_TESTS`,
  `BARE_BUILD_EXAMPLES`; SDL3 via FetchContent at a pinned release tag, linked statically.
- Warnings: `-Wall -Wextra -Wpedantic` / `/W4`, as errors for `src/core`.
- `arena.c`, `id.c`, `tests/bare_test.h` (tiny test runner), first tests (arena, id hashing).
- `bare_backend.h` interfaces; `platform_sdl3.c` (window, events, time, DPI, blocking wait); `renderer_sdl3gpu.c`
  (device, swapchain, pipeline, instance buffer, batching, scissor, texture uploads even if unused yet).
- `shaders/bare.glsl`: SDF box with per-corner radius, border, Gaussian shadow, AA. Compile to SPIR-V with `glslc` and
  to DXIL/MSL with SDL_shadercross (installed in `tools/shadercross/`); commit blobs to `shaders/generated/`.
- `bare.c` + a stub layout: boxes with fixed sizes stack top to bottom from the window's top-left (real layout is M2).
- Emit `BARE_CMD_RECT` for boxes; clear colour; idle sleeping.

**Tests:** arena (alignment, growth, reset, high-water reuse), id (stable, distinct, index variants), emit of a fixed
box produces the expected `BareRectCmd` at 1× and 2× scale.
**Example:** `examples/hello.c` (the 8-line program) and `examples/shapes.c` (radii, borders, shadows side by side).
**Done when:** both examples render correctly on Windows; a window resize and a DPI change keep boxes sharp; idle CPU ~0%.

## [x] M1.5: Liquid glass (added by the user as Bare's first showcase)

Done 2026-11-23.

- `.glass` (`BareGlass`: refraction, depth, blur, dispersion, shine, merge, tint; `BARE_GLASS`, `BARE_GLASS_FROSTED`),
  `.offset` (unsnapped visual move, children included), `bare_stack` / `BARE_STACK` (layers).
- `BARE_CMD_GLASS` with up to 8 shapes; consecutive glass siblings with `.merge` melt into one surface (smooth min).
- Renderer draws into an offscreen scene; before each glass command it copies the scene to a mipmapped backdrop;
  `shaders/glass.glsl` bends it through a circular rim, with dispersion, frost, rim light and a merged shadow.
- `BARE_CAPTURE` / `BARE_CAPTURE_FRAMES` save a frame to .bmp for checking by eye.
- `BARE_RECORD=out.mp4` (+ `BARE_RECORD_SECONDS`, `BARE_RECORD_FPS`) records any Bare app to an H.264 MP4 on a fixed
  clock (Windows, Media Foundation; added 2026-11-25). Not yet: macOS / Linux encoders, audio.

**Example:** `examples/glass.c`. **Tests:** stack, offset, glass defaults/zero/merge/frost (in `test_emit.c`).

**Still to do to make it best in class** (fold into later milestones):
- Copy only the region behind each glass group (and share one copy between non-overlapping groups) instead of the
  whole frame; measure at 4K with many panels.
- ~~Springs from M4 for the motion~~ done after M4: glass settings animate, glass condenses and dissolves, `.zoom`
  (loupe) and `.light` (rim light direction); `examples/glass_motion/`. Still to do: glass that wobbles/stretches with
  velocity (liquid feel), rotation (M10) for tilted entrances.
- Light that responds to the content behind (adaptive tint and highlight), and optional pointer-driven light.
- ~~Glass inside clips and scroll containers (M6)~~ done: glass is scissored like everything else (`examples/scroll.c`). ~~Glass on text (M5)~~ done: text on glass and glass refracting
  text both work (`examples/text.c` loupe, labels in `glass_motion/` and the fluid panel).

## [x] M2: Flexbox layout and draw commands

Done 2026-11-23. Style resolution stayed in `tree.c` (no `style.c` yet); the fake text measurer moves to M5 with
text, and the clip push/pop pairing test to M6 with clips. Tests: `tests/test_layout.c` (23). Compared with HTML/CSS by
reasoning about the CSS algorithm, not side by side in a browser. One deliberate difference: pixel and percent sizes
never shrink.

**Goal:** real layout: rows, columns, padding, gap, grow/shrink, fit/fixed/percent, min/max, align, justify.

- `tree.c` (open/close/leaf, pre-order array, auto and explicit IDs, unclosed-container detection), `store.c`
  (retained node table with eviction), `style.c` (zero-means-default, `BARE_ZERO`, padding resolution), `layout.c`
  (the six passes in ARCHITECTURE §6), `bare_row` / `bare_column`.
- Text is not real yet: layout uses the `BareMeasureText` callback with a fake monospace measurer in tests and a
  placeholder (grey bar per character) in examples.
- `bare_core.h` headless context: `bare_ctx_create/begin/end/destroy`.

**Tests (headless):** fixed sizes; fit wraps children; grow splits by weight; shrink respects minimums; percent;
min/max clamps; padding forms; gap; every `align` and `justify`; nested rows in columns; `BARE_ZERO`; auto-ID
stability across frames and with loops; duplicate-ID detection; node eviction; draw-list order (pre-order, clip
push/pop pairing).
**Example:** `examples/layout.c`: a sidebar + header + content grid of cards that reflows on resize.
**Done when:** all layout tests pass, the example matches the same layout written in HTML/CSS (compare by eye).

## [x] M3: Basic interaction

Done 2026-11-23. Also pulled forward from M4: `.scale` as a real visual transform (about the centre, children
included, composed with `.offset`), drawn and hit-tested. Clicks follow the DOM rule (common ancestor of the down and up
targets, bubbling). An extra frame is drawn after a click or key press, and when the UI moves under a still mouse.
Checked in the real app by injecting SDL events from a scratch build (not committed) and capturing. Wheel offsets are
stored per scroll container, clamped only at 0 until M6.

**Goal:** elements know when they are hovered, pressed and clicked; the wheel produces scroll deltas.

- `input.c` (event application, key state, mouse state), `hit.c` (hit list, topmost-first search, clip and rounded
  corners, `.passthrough`), `BareState` for leaves and `bare_this()` for containers, `.hover` / `.press` looks applied
  instantly, `.cursor`, `bare_mouse`, `bare_key_down/pressed`, clipboard.
- Wheel events routed to the nearest scrollable ancestor (offsets stored, applied in M6).

**Tests (headless, synthetic events):** hover picks the topmost element; ancestors are hovered too; rounded corner
misses; passthrough; press→release inside clicks once; press inside, release outside doesn't click; drag out and back
in clicks; right click; key pressed is true for one frame only.
**Example:** `examples/buttons.c`: boxes that change colour on hover and press and count clicks.
**Done when:** tests pass and the example feels instant (no visible frame lag on click).

## [x] Canvas: your own GPU shaders (added by the user, with the Fluids port)

Done 2026-11-23. What `<canvas>` + WebGL are to a web page, as general features (nothing fluid-specific in Bare).

- `bare_canvas(.width, .height, .format, .nearest, .repeat)`: an image shaders draw into; RGBA8, RGBA16F, RG16F, R16F
  (narrow float formats fall back to wider ones where unsupported, as WebGL apps do). Starts transparent black.
- `bare_shader(&code)` / `bare_pass(.target, .shader, .inputs = {...}, BARE_PARAMS(p), .blend)`: a fragment shader
  over every pixel of the target (one fullscreen triangle, `shaders/pass.glsl`); up to 16 inputs (8 until 2026-11-26); params as a std140
  block; blend NONE / ADD / OVER. Passes run on the GPU in call order before the frame is drawn.
- `bare_add_shaders()` (CMake): GLSL 450 → SPIR-V + DXIL + MSL + reflection, into a header of `BareShaderCode`
  values; falls back to the committed header without the tools.
- `bare_draw(.target, .shader, BARE_VERTICES(v, n), BARE_INSTANCES(i, n), .strip, .clear, .blend)` (2026-11-25, for
  Screen+'s Koi Pond): WebGL's drawArrays / drawArraysInstanced with a program (a .glsl with a `BARE_VERTEX` half);
  vec4 attributes, the frame's vertex data in one buffer; `BARE_BLEND_ALPHA`; WebGL's clip space in bottom_up canvases
  (a second vertex half with y negated).
- Depth (2026-11-26, for `examples/ocean/`): `BARE_DEPTH` canvases (D32 float, falling back to D24 / D16; sampleable
  where the GPU allows), `bare_draw(.depth, .depth_test, .depth_read_only, .clear_depth, .depth_clear)`; a depth
  canvas can be a later pass's input (fog, depth of field).
- `bare_canvas(.mipmaps = true)` (2026-11-26): a mip chain rebuilt after every pass or draw into the canvas, sampled
  trilinear with 8x anisotropic filtering; `BARE_MAX_INPUTS` raised from 8 to 16 (SDL GPU's and WebGL2's limit).
- `.image` boxes (images and canvases) drawn over `.color`, rounded by `.radius`, under the border.
  `bare_image_size`, `bare_pixel_scale()` (devicePixelRatio).
- Core: GPU ops queued in call order (`src/core/gpu.c`), published with the frame's draw list; images and canvases
  share one id space; mistakes log file:line and are skipped.

**Example:** `examples/fluid/`: Pavel Dobryakov's WebGL fluid simulation (MIT) on canvases, 14 shaders, with a
frosted-glass settings panel built from Bare boxes; sleeps once the fluid settles.
**Tests:** `test_gpu.c` (op order, once-only delivery, no steady-state allocation, mistakes, id reuse, image box order).
**Benchmark:** `bench/` against the WebGL original in Edge: same GPU cost, ~3x less CPU, ~4-5x less memory, 0 when
idle; startup not yet a win. See bench/README.md.

**Still to do:** read a canvas back to the CPU; passes into a sub-rectangle (scissor) of a canvas; vertex input for meshes.

## [x] Ray tracing, opt-in (added by the user)

Done 2026-11-27. SDL's GPU API has no ray tracing, so `-DBARE_RT=ON` builds a second library, `bare_rt`: Bare on
Diligent Engine 2.5.6's Vulkan backend (`src/backend/diligent/`), pixel for pixel the same as the SDL renderer.
Nothing of it is downloaded or compiled unless the option is on, and only apps linking `bare_rt` carry it.

- `BareMesh`, `bare_scene`, `bare_scene_move`, `bare_scene_free`, `.scene` on passes and draws, `bare_ray_tracing()`.
- `shaders/bare_rt.glsl`: inline ray queries (`bare_trace`, `bare_occluded`) plus PCG random and cosine directions,
  so path tracing and ray traced shadows or reflections are ordinary pass shaders.
- A bottom-level structure per mesh, a top level rebuilt lazily after moves, triangle and mesh storage buffers.

**Example:** `examples/pathtrace/` (path traced or ray traced room, denoised by `bare_denoise`).
**Tests:** `test_scene.c`, `test_spirv.c`.
**Still to do:** `bare_rt` on MSVC (Diligent needs ATL), Linux, macOS (Diligent's Metal is commercial); textures and
UVs on hits; any-hit (alpha-tested) geometry.

## [x] Compute shaders and the denoiser, phases 1-2 (added by the user)

Done 2026-11-28. Design and measurements: [DENOISER.md](DENOISER.md).

- Compute: `bare_compute` (inputs, read-only and read-write buffers, storage canvases as outputs, groups defaulting
  to the first output), `BareBuffer` (`bare_buffer`, `bare_buffer_update`, `bare_buffer_free`), `.storage`
  canvases; SDL3 GPU (D3D12, Vulkan, Metal blobs) and Diligent. `examples/compute/`.
- `BARE_MAX_TARGETS` 8; `hit.prev_position` (each scene keeps last frame's transforms, binding 19).
- `bare_blue_noise()` (void-and-cluster, made at run time) and `shaders/bare_noise.glsl`.
- `bare_denoise` + `bare_denoise_guides` + `shaders/bare_denoise.glsl`: Bare's own denoiser (six passes in
  `shaders/denoise/`), state per call site, and `BareDenoiser` for plugging in another one.
- `examples/pathtrace/` moved onto it (the SVGF is gone), with `ref` / `ballt=` / `view=` for measuring;
  `bench/denoise_eval.py`.

**Tests:** `test_gpu.c` (compute, 8 targets), `test_spirv.c` (compute bindings), `test_noise.c`, `test_denoise.c`.
**Still to do:** ReSTIR GI / DI (phase 4), phase 5 (DLSS Ray Reconstruction through the `BareDenoiser` hook; our
own trained model).

## [x] The denoiser, phase 3 and upsampling (phase 4, half)

Done 2026-11-28. [DENOISER.md](DENOISER.md) §0 has the measurements.

- Seven guides: `specular` and `reflection_motion` added, metalness in `albedo.a`; `BARE_DENOISE_TARGETS(g)`;
  `bare_denoise_write` demodulates (diffuse by base × (1 − metal), specular by F0).
- Every pass handles diffuse and specular apart; specular follows its virtual motion on smooth surfaces and is
  weighted by roughness; `BARE_DENOISE_SPECULAR` view.
- Upsampling: `bare_denoise(.width, .height, .jitter)`, `bare_denoise_jitter()`.
- `examples/pathtrace/`: a glossy floor, specular written apart, virtual motion, mirrors seen through (ray traced),
  `merged` and `scale=` arguments.

**Tests:** `test_denoise.c` (seven guides, wiring of both signals, upsampling, the jitter, size mistakes).
**Not done:** ReSTIR; specular skipped where there is none (cost); sub-pixel detail through glass when upsampling.

## [ ] The denoiser, phase 5: learned (started)

Started 2026-11-30. [DENOISER.md](DENOISER.md) §9 has the plan and what's built.

- Done: `bare_canvas_read` (WebGL's `readPixels`, SDL GPU and Diligent); training data from
  `examples/pathtrace/` (`seed=`, `dump=`, `ref spp=`, `size=`; `dataset.c`) and `neural/` (`dataset.py` loads and
  checks dumps, `make_dataset.py` renders a set).
- To do: render the dataset, train the recurrent kernel-predicting network, run it with `bare_compute` behind
  `BareDenoiser`, measure against `bare_denoise`; DLSS Ray Reconstruction (5a) as the yardstick.

**Tests:** `test_gpu.c` (reads queued in order, mistakes).

## [x] Several windows, overlays and monitors (added by the user, for Foriel)

Done 2026-12-24. [ARCHITECTURE.md](ARCHITECTURE.md) §15 has the design.

- `bare_window_new` / `bare_use`: any number of windows (up to 64) on one GPU device, sharing images, fonts, shaders and
  the theme (`BareShared`, `bare_ctx_create_shared`); each draws only when it has something new; `bare_quit_loop` for
  apps without a main window.
- Overlay options: `.topmost`, `.no_focus`, `.no_taskbar`, `.click_through`, `.hidden`, `.square`, `.fixed`; lasting
  places with `.monitor`, `.anchor`, `.x`, `.y`, `.over_taskbar`; `bare_window_show` / `_focus` / `_resize` /
  `_anchor` / `_place` / `_rect` / `_native`.
- `bare_monitors`, `bare_monitors_changed`.
- `.transparent` works on Windows (frames read back, `UpdateLayeredWindow`); `.desktop_glass` bends the desktop behind a
  see-through window.
- `bare_files_over`: files are being dragged over the window.

**Example:** `examples/windows.c` (a bar, a popup, `--many N`, `--glass`; `--churn N`, `--wide` and `--time` for measuring).
**Tests:** `test_shared.c`, `test_place.c`.
**Still to do:** several windows in `bare_rt` (the Diligent renderer has one); a screen reader bridge per window on Linux
(`atspi_linux.c` serves one); see-through windows on Linux, and a check of them on a Mac; one desktop capture per
monitor instead of one per window.

## [~] Bare for other languages (added by the user)

`bindings/`: one shared library, raw modules generated from `bare.h`, a handwritten layer per language.
Design: `docs/superpowers/specs/2026-12-28-language-bindings-design.md`.

- [x] The shared library, the generator, the check of every struct against C, `widgets.c` as the parity test.
- [x] Python.
- [ ] C++.
- [ ] Rust.
- [ ] Go, and `docs/BINDINGS.md`: how to add a language.
- [ ] Packages for download (PyPI, crates.io, ...): the user hasn't asked for these yet.

## [~] Invisible testing: `bare test`, `bare tree`, `bare time` (added by the user)

Built 2026-12-27, checked on Windows. [TESTING.md](TESTING.md) is how to use it, [ARCHITECTURE.md](ARCHITECTURE.md) §14 how it works.

- [x] A whole app runs unchanged with nothing on the desktop: headless platform, virtual clock, CPU drawing.
- [x] `bare test`: scripts of plain commands, real mouse and key events, `expect`, file dialogs, drops, several windows, pictures.
- [x] `bare tree`, and `--all` with source lines and layout mistakes.
- [x] `--gpu`: the app's own shaders, without a window. `bare time`: startup to the first finished frame.
- [x] `.disabled` on boxes and fields.
- [x] The start of an app without a window passes in CI on Windows, Linux and macOS.
- [x] The commands, `bare tree`, `--gpu` (Mesa's software Vulkan) and `bare time` on Linux.
- [x] The same on macOS 26 (Intel), without `--gpu`. Not run yet on Apple silicon.
- [ ] `bare time --cold` with administrator rights: never run.
- [x] The trial with two weak local models, with the finished tool: `qwen3:14b` solves 5 of 6 tasks, `llama3.2:3b` 2 of 6 (TESTING.md).
- [ ] Next: agents that operate a running app.

**Tests:** `test_headless.c`, `test_inspect.c`, `test_script.c`, `test_suggest.c`, `test_report.c`, `test_time.c`; the tool itself on the
apps in `tests/apps/`; the examples of TESTING.md. `tests/models/trial.py` measures how weak models do (by hand, needs Ollama).

## [~] The guide for agents (added by the user)

Built 2026-12-28. [The guide](../agents%20please%20read%20this%20file%20and%20do%20what%20it%20tells.md) is one page that is enough to write a
Bare app; eight topics and more programs are in `docs/agents/`. Every program on these pages is built and tested by `ctest`.

- [x] The guide, the topic pages, `AGENTS.md`, and `starter/`: a whole small app to copy.
- [x] In Bare, beside what was there: `bare_fmt`, `bare_every`, whole numbers in `bare_slider`, `.label` on any box, a complaint about a
  file that is loaded in every frame.
- [x] `bare_add_app()` in CMake: strict about certain mistakes. `starter/` also builds the tool `bare` beside the app.
- [x] `bare test` says why: a control with no room, a key that a field took, an app that sleeps, numbers that don't change.
- [x] All tests on Windows (GCC, MSVC), Linux (Clang) and macOS 26 (Intel).
- [x] Messages that say what was meant: `bare cc` explains the compiler's errors and lists the names that exist, `bare test` hints at more causes.
- [x] The aim for weak models, 4 of 6 held-back apps: `gemma4:12b` solves 5.3 and `gpt-oss:20b` 5.0 (new held-back apps, three runs; TESTING.md).
- [ ] The same for `qwen3:14b`, which solves 3.0.
- [ ] Hosted models; Apple silicon.

**Tests:** `guide_*` (`tests/guide.cmake`), `app_*`, `starter`, `test_handy.c`. `tests/models/apps.py` measures models (by hand, needs Ollama).

## [x] M4: Animation system

Done 2026-11-23. `.scale` / `.offset` transforms had already arrived in M3. Channel sets are allocated only for
elements that ask for animation (a recycled pool), so static UI costs nothing. Beyond the plan: an element moved to
another parent glides from where it was; fading to or from transparent keeps the colour (as CSS's premultiplied
interpolation does); animating elements are drawn unsnapped; the first step after idle is one frame, not the whole
sleep. Tests: `tests/test_anim.c` (19). Checked by capturing frames mid-shuffle from a scratch build (not committed);
idle CPU measured at 0 after settling; the fluid benchmark is unchanged (8.1% of a core, 92 MB).

**Goal:** every animatable property moves toward its target with easing curves or springs, interruptibly.

- `easing.c` (cubic-bezier solve), `spring.c` (closed-form under/critical/over-damped step), `anim.c` (channels,
  retargeting, settle detection, active bits, relative-to-parent positions, `.animate` / `.animate_layout`),
  `.scale` / `.offset` visual transforms (emit and hit testing use them), idle detection feeds `bare_frame`'s sleep.

**Tests (headless, fixed dt):** bezier matches CSS reference values (ease, ease-in-out, custom); spring reaches target;
critical damping never overshoots; underdamped overshoots then settles; result independent of dt split (one 0.1 s step
≈ ten 0.01 s steps); retarget mid-flight keeps value (no jump) and, for springs, velocity; settling clears the active
bit; first appearance doesn't animate; a moving parent carries its children.
**Example:** `examples/cards.c`: the example from `bare.h` (cards + springy button), plus a "shuffle" button that
reorders cards with `BARE_IDI` ids so they glide to new places.
**Done when:** tests pass; hovering the button rapidly in and out never jumps; idle CPU returns to ~0% after settling.

## [x] M5: Text rendering

Done 2026-11-23. stb is fetched as a tarball of a pinned commit (SHA-256 checked). Inter 4.1 Regular is subset to
Latin plus common symbols with only its kerning kept (36 KB; `assets/fonts/README.md` has the recipe; its GPOS
extension lookups are unwrapped so stb_truetype reads the kerning). Glyphs are cached at three horizontal sub-pixel
positions, so still text is snapped to whole pixels without uneven spacing; moving or scaled text is drawn unsnapped.
New glyphs become one upload per frame (the bounding box of what changed); a full 2048² atlas starts over the next
frame and asks for that frame. Text elements size like CSS inline content in a flex item: as wide as the longest
line, at most the space they get (fit-content, which now applies to every content-sized cross-axis child), and a
row shrinks them down to their longest word. Default text colour is white (Bare's default background is dark).
Tests: `tests/test_text.c` (29, with a fake monospace font backend plus Inter itself). The fluid panel got real labels
on its frosted glass, `glass_motion` got "Play" and "Add". Not verified: 150%/200% on a real display (the 2x
glyph maths is tested; this display is 100%) and live window resizing (see Current status in CLAUDE.md); narrower
fixed-width captures rewrap as expected.

**Goal:** sharp, wrapped text with the embedded default font; images.

- FetchContent stb (pinned commit): `stb_truetype`, `stb_image`. Embed Inter (Latin subset) via a CMake
  file-to-header step. `font_stb.c` behind `BareFontBackend`; `text.c` (UTF-8, glyph cache, shelf-packed R8 atlas
  with growth, line breaking, `.align`, `.line_height`, `.nowrap`), `bare_text`, `bare_textf`, text colour
  inheritance, `bare_font_load/from_memory`, `BARE_CMD_TEXT` (glyph mode in the shader).
- Images: `bare_image_load/from_pixels/free`, `.image` on boxes, `BARE_CMD_IMAGE` with rounded mask.

**Tests (headless):** UTF-8 decoding incl. invalid bytes; line breaking (spaces, long words, empty lines); measured
widths match glyph advances; atlas packing never overlaps and reports uploads; a glyph is rasterized once.
**Example:** `examples/text.c`: paragraphs that rewrap on resize, sizes 10–48, alignment, an avatar image with
`.radius` = half its size.
**Done when:** text is crisp at 100% and 150%/200% DPI; resizing rewraps smoothly.

## [x] M6: Clipping and scroll containers

Done 2026-11-24. Scroll offsets are retained per node and stepped at the *start* of a frame (so `BareState.scroll`,
the visible-range helper and layout see the value drawn), and applied as a transform snapped to physical pixels,
not in layout pass 6: scrolled text stays sharp and `.animate_layout` children don't chase the scroll. A notch is
100 px (Chrome on Windows); SDL's fractional wheel values (touchpads) are followed directly. Hand-off follows browsers:
the first scroller in the chain that can move takes the whole delta. Shift + wheel scrolls sideways. Like CSS, a box
that clips or scrolls can be squeezed below its content. The scrollbar is two core-made elements (a draggable rail and
a bar that fades and widens via `.animate`), outside the flex flow; its fade-out uses a new core wake time
(`bare_ctx_wake_time`) instead of drawing frames while waiting. The helper is `bare_visible(i, count, size) { ... }`
(a loop; space for undeclared items is added by layout, so headers and footers work). Emit culls elements outside
their clip. Tests: `tests/test_scroll.c` (20). Checked by injecting SDL wheel, swipe and drag events from a scratch
build and capturing (D3D12 = Vulkan, GCC = MSVC). 10,000 rows: ~14 us of core time per frame while scrolling.
Not verified: a real touchpad and a real mouse wheel by hand. Clips are rectangles (rounded clipping stays later).

**Goal:** `.clip` and `.scroll` work, including nesting.

- Clip stack in emit and hit testing (rect intersection), `CLIP_PUSH/POP` as scissor, scroll offsets applied in layout
  pass 6, content size tracking, smooth scroll channel (spring), wheel and touchpad (`precise`) deltas, overscroll
  clamping, nested hand-off, a thin auto-hiding scrollbar drawn as a box (draggable).

**Tests (headless):** children outside a clip aren't hittable; clip intersection when nested; scroll clamps to content;
wheel goes to the inner container until it hits its end, then to the outer; scrolled elements' rects shift correctly.
**Example:** `examples/scroll.c`: a long list of 10,000 items in a scroll container (only visible ones declared, via a
helper computing the visible range) next to a nested horizontal scroller.
**Done when:** scrolling is smooth with mouse wheel and touchpad; 10,000-item list stays at frame rate.

## [x] M7: Style system

Done 2026-11-24. Resolution moved to `src/core/style.c`: the `.style` chain is laid from the base up, then the
element, then defaults, then hover/press looks. Fields are merged one by one from field tables (offsetof), except
groups taken whole from the most specific place that sets them (padding with pad, shadow, offset, glass, the two
animations); hover and press merge field by field. Chains go up to 8 deep (more than the one level planned); a
cycle is cut and logged once with the element's file:line. New deliberate nothings so an element can cancel a
style: `BARE_CLEAR`, `BARE_START` (alignment renumbered so 0 is "default"), `BARE_CURSOR_ARROW`, `BARE_INSTANT`.
`BareTextStyle` got `.style` and `.animate`. Themes: `BareTheme` (colours + panel, card, button, primary, row,
title, heading, body, caption), `bare_theme_dark()` (default) and `bare_theme_light()`; the current theme is copied
into the context so `&bare_theme()->card` stays valid across `bare_set_theme`, and theme styles animate their looks
(0.2 s ease-out), so a switch fades. The theme gives the clear colour (unless `bare_background` was called) and the
root text colour. Tests: `tests/test_style.c` (13). `examples/styles.c` checked by captures in both themes and
mid-fade; `cards.c` now declares a card in one line instead of five (91 → 84 lines while replacing its grey
stand-in bars with real text). GCC and MSVC build warning-free; all 10 test programs pass on both.

**Goal:** reusable styles like CSS classes.

- `.style` base resolution (style → element → defaults → hover/press), styles referencing styles (one level of
  `.style` inside a style, cycles detected), a default theme (colours, radii, font sizes) as a set of exported styles
  (`bare_theme()->card`, etc.), `bare_background` default from the theme.

**Tests (headless):** element field beats style; style beats default; `BARE_ZERO` in an element overrides a style's
non-zero value; hover look on a style applies to elements using it; chained styles; cycle detection.
**Example:** `examples/styles.c`: one settings page in a light and a dark theme, switched by a button.
**Done when:** the cards example shrinks noticeably by using styles.

## [x] M7.5: BareType: keyboard focus and text editing (added by the user)

**Goal:** text fields that feel native on Windows, macOS and Linux. Typing is a core feature of a GUI library, not
an app's job: no app should have to map undo, redo, word jumps, selection or the clipboard itself, so all of it is
built in (ScreenPlus's `textedit.c` is one user of it). Before M8 so the widget API is designed with editing and
focus in it.

**Done (2026-11-24):** focus and Tab order, the focus look, platform text input and IME composition, `bare_input`
(single-line, multi-line, password, read-only) with every shortcut in the table below, the binding table,
`bare_edit`, undo / redo, mouse selection, the blinking caret at 0% idle CPU, the text layout hooks,
`.position = BARE_ABSOLUTE`, every text option listed below (`.weight` / `.italic` from font families, text
`.shadow`, `bare_paragraph` / `bare_span` rich text), and the editor: `BareDoc` (`doc.c`, `doc_edit.c`) and
`bare_editor` (`doc_view.c`) with multiple carets, column selection, find / replace / go to line, line commands,
auto-indent and auto-close, bracket matching, soft wrap, highlighters and indenters. Built in: Inter in five faces
and JetBrains Mono (`BARE_MONO`) in two. Examples: `editor.c`, `code.c` (C highlighting, a 1M-line log) and
`write/` (a Markdown and plain text editor). How it differs from the plan below: documents are an array of lines
that point into the loaded file until edited (copy on write) rather than a piece table; it opens 1M lines at once
and edits are O(line length), which was enough. Deferred: regex find, Alt+Shift+arrow column selection,
drag-to-move text, middle-click paste, Ctrl+wheel zoom, change events / decorations / inline widgets / read-only
ranges / autosave, a minimap, animated carets. Not checked by hand yet: a real keyboard, mouse and the Windows
Japanese IME (the built-in fonts have no CJK glyphs, so composed Japanese shows as blanks until a fallback font
exists); everything was driven by injected events and captures.

- **Focus** (`src/core/focus.c`): click to focus, Tab / Shift+Tab in declaration order, Escape and clicking elsewhere
  blur it; `.focusable`, `BareState.focused`, `bare_focus(id)`; a theme focus-ring look (`.focus`, like `.hover`);
  keys go to the focused element first.
- **Platform text input:** `BARE_EVENT_TEXT` (UTF-8 from SDL3's text input events, so layouts and dead keys work),
  `start_text_input` / `stop_text_input` on `BarePlatform` while a field is focused; the IME composition string as
  an event too (shown inline, underlined); the IME window placed at the caret (`SDL_SetTextInputArea`).
- **Editing** (`src/core/edit.c`): `bare_input(buf, cap, .placeholder, .multiline, .password, .style)` editing the
  app's buffer in place, returns a state with `.changed` / `.submitted`; caret and selection retained per id;
  UTF-8-safe insert and delete; move by character, word, line, Home/End, PageUp/Down (multiline); Shift selects;
  mouse click / drag / double-click word / triple-click line; cut, copy, paste; undo / redo (grouped typing runs);
  the field scrolls to keep the caret visible (M6 scroll offsets); a blinking caret that uses the wake time, so a
  focused field idles at 0% CPU.
- **Text layout hooks** in `text.c`: point to byte offset and byte offset to caret rect (lines, kerning, wrapping),
  selection rects per line.
- **Every standard editing shortcut** (the user's request), built in, no app code. "Mod" is Ctrl on Windows / Linux
  and Cmd on macOS (`BARE_KEY_SHORTCUT`); adding Shift to any movement extends the selection instead:

  | Keys (Windows / Linux) | macOS | Does |
  |---|---|---|
  | ← → | ← → | character (collapses a selection to its edge) |
  | Ctrl+← → | Option+← → | word start / end |
  | Home / End | Cmd+← → | line start / end (smart Home: first non-space, then column 0) |
  | Ctrl+Home / End | Cmd+↑ ↓ | text start / end |
  | ↑ ↓, PageUp / PageDown | same | line / page (multiline), keeps the caret's column |
  | Shift + any of the above | same | select (e.g. Ctrl+Shift+→ selects to the next word) |
  | Ctrl+A | Cmd+A | select all |
  | Backspace / Delete | same | delete before / after the caret, or the selection |
  | Ctrl+Backspace / Delete | Option+Backspace / Delete | delete a word |
  | — | Cmd+Backspace | delete to line start |
  | Ctrl+X / C / V | Cmd+X / C / V | cut / copy / paste (also Shift+Delete, Ctrl+Insert, Shift+Insert) |
  | Ctrl+Z | Cmd+Z | undo |
  | Ctrl+Y, Ctrl+Shift+Z | Cmd+Shift+Z | redo |
  | Enter | Enter | submit (single-line) / new line (multiline; Shift+Enter always a new line) |
  | Tab / Shift+Tab | same | next / previous field (multiline: `.tabs = true` inserts a tab instead) |
  | Escape | Escape | blur (or cancel IME composition first) |
  | Insert | — | toggle overwrite mode |

  Word boundaries follow the platform (Windows stops at word starts, macOS at word ends for →). The table is data in
  `edit.c` (`BareKeyBinding`), so an app can add or remap bindings (`bare_edit_bind`), and every action is also
  callable directly (`bare_edit(id, BARE_EDIT_UNDO)`) for menus and toolbar buttons.
- **A full editor, not just fields** (the user's request: "very highly capable"): `bare_editor(&doc, ...)` on a
  `BareDoc` that Bare owns (`bare_doc_create`, `bare_doc_load` / `save`, `bare_doc_text`), for code editors, notes
  and logs:
  - **Big documents:** a piece table (O(1) inserts anywhere, cheap undo), a line index, and only visible lines laid
    out and drawn (the `bare_visible` idea, M6), so a 100 MB / 1M-line file opens instantly and scrolls at full rate.
  - **Multiple cursors and selections:** Alt+click adds a caret, Ctrl+D (Cmd+D) selects the next match, Alt+drag
    or Alt+Shift+arrows makes a column (box) selection; every edit applies to all carets, undone as one step.
  - **Find and replace:** `bare_doc_find` (plain, whole word, match case, regex), all matches highlighted, replace
    one / all, Ctrl+F / Ctrl+H / F3 / Shift+F3; Ctrl+G go to line.
  - **Line editing:** Alt+↑ ↓ move lines, Shift+Alt+↑ ↓ duplicate, Ctrl+Shift+K delete line, Ctrl+Enter insert line
    below, Ctrl+L select line, Tab / Shift+Tab indent / outdent a selection, Ctrl+/ toggle a comment (prefix given
    by the app), auto-indent and auto-closing brackets and quotes (`.auto_close`), bracket matching.
  - **Display:** line numbers gutter, current-line highlight, soft wrap on / off, visible whitespace, rulers, tab
    width, monospace or proportional fonts, a minimap (later), smooth scroll and caret animation (M4 springs).
  - **Colouring:** `BareHighlighter` callback (line in, coloured spans out, incremental per line with carried
    state) so apps plug in syntax highlighting; spans also carry underlines (squiggles for errors) and backgrounds.
  - **Mouse:** drag selected text to move it (Ctrl to copy), middle-click paste on Linux, wheel + Ctrl to zoom.
  - **Hooks:** change events with ranges (for autocompletion, linting, collaborative editing), decorations and
    inline widgets (Bare elements placed at a text position: completion popups, hints), read-only ranges.
  - **Safety:** undo history merged sensibly (typing runs, one step per paste / multi-caret edit), line endings
    kept (LF / CRLF), invalid UTF-8 shown, not destroyed; autosave hook.
  - Later: code folding, split views of one doc, collaborative cursors, LSP glue (examples, not core).
- **Text macros, full formatting** (the user's request): every text call takes the whole set of named options:
  `.size`, `.weight` (font family with weights: regular / medium / semibold / bold), `.italic`, `.underline`,
  `.strike`, `.letter_spacing`, `.line_height`, `.align`, `.nowrap`, `.ellipsis` / `.max_lines`, `.transform`
  (upper / lower), `.shadow`, `.color`, `.opacity`, `.animate`, `.style` (a `BareTextStyle`, chainable). Rich text:
  `bare_paragraph(...) { bare_span("Hello ", ...); bare_span("world", .weight = BARE_BOLD); }` wraps spans
  together as one flow; `bare_textf` keeps printf formatting. Editable fields take the same options.
- **Text anywhere:** `.position = BARE_ABSOLUTE` with `.x` / `.y` (or `.anchor` to an edge / corner of the parent)
  takes any element, text included, out of the flex flow: placed freely on the screen or pinned to a widget (a badge
  on a button, a label over a canvas) while it still inherits the widget's text colour, clip and animation. Plain
  text calls work inside any widget, so widgets bundle labels without a special API.
- Deferred: right-to-left and complex scripts (need HarfBuzz), spell check, accessibility of fields.

**Tests (headless, synthetic events):** typed UTF-8 lands at the caret; backspace removes a whole code point; word
and line movement; Shift selection then typing replaces it; cap respected without splitting a code point; undo /
redo restore text and caret; click maps to the right offset in wrapped text; double-click selects a word; Tab
order and blur; keys go to the focused field, not shortcuts underneath; IME composition replaced by the committed
text; caret blink asks for a wake time, not continuous frames.
**Example:** `examples/editor.c`: a sign-up form (name, email, password, multi-line bio) and a search field
filtering a `bare_visible` list, in the theme; `examples/code.c`: a code editor opening Bare's own sources
(C highlighting, line numbers, multi-cursor, find / replace) and a 1M-line generated log.
**Done when:** the form is usable by keyboard alone; typing, selecting and IME (Windows Japanese IME) work by hand
on Windows; headless tests pass in CI on Windows, Linux and macOS.

## [x] M8: Core widgets

**Goal:** one-call widgets built only from public elements: proves the API is enough.

**Done (2026-11-24):** `src/core/widgets.c` uses only `bare.h`; presses stay with the element that took them, so
sliders keep dragging outside their rect without a separate capture API. Also: `bare_file_dialog` /
`bare_file_chosen` (the system's open, save and folder dialogs, without blocking) and `bare_wake_in`.
`examples/widgets.c` is 45 lines; `tests/test_widgets.c` covers the list below.

- `bare_button`, `bare_checkbox` (animated check), `bare_slider` (drag with press capture; keyboard arrows when
  hovered), `bare_list_item` (hover/selected look); each themeable through `.style` and overridable per call.
- Pointer capture for sliders (keeps receiving moves while pressed) added to `input.c` if missing.

**Tests (headless):** button click returns true once; checkbox toggles; slider maps mouse x to value with clamping and
keeps dragging outside its rect; list selection.
**Example:** `examples/widgets.c`: a settings panel with every widget, under 60 lines.
**Done when:** the example looks polished with no custom styling.

## [ ] M9: sokol backend

**Goal:** prove portability; open the way to WebAssembly.

- `platform_sapp.c` (sokol_app, callback-driven: implements `BarePlatform.run`), `renderer_sgfx.c` (sokol_gfx, same
  instance layout and batching), `bare.shdc.glsl` wrapper compiled with sokol-shdc, `-DBARE_BACKEND=SOKOL`.
- Any core change needed is an interface fix, not a special case. Emscripten build of `examples/cards.c` using
  `bare_run`.

**Tests:** the whole headless suite unchanged; every example built against both backends; screenshots of `shapes.c`
and `text.c` compared between backends.
**Example:** all examples with `bare_run`; `cards.c` in a browser.
**Done when:** examples look the same on both backends on Windows, and `cards.c` runs in a browser.

## [ ] M10: Web parity (looks and layout the web has that Bare doesn't yet)

Comes from the checklist below. Cheap layout items (align-self, aspect-ratio, absolute) can move earlier if an example
needs them.

- Layout: `.self` (align-self), `.aspect` (aspect-ratio), `.wrap` (flex-wrap, rows of cards), `.margin`; absolute
  positioning came early in M7.5 (`.position = BARE_ABSOLUTE`, `.anchor`, `.x`, `.y`); CSS-style insets on all four
  sides (`.inset`, stretching between them) remain.
- Looks: per-corner radii (`.radii`; the draw command already has four), per-side border widths and colours, outline +
  outline offset, linear / radial / conic gradients (`.gradient`), several shadows and inset shadows, dashed borders.
- Transforms: `.rotate`, `.origin` (transform-origin); skew and 3D perspective later.
- Filters: blur, brightness, contrast, saturate, grayscale on an element (`.filter`), blend modes.
- Text extras: letter spacing, underline / strike, ellipsis, text shadow and weight / italic came in M7.5.

---

## Web parity checklist (HTML + CSS + JS → Bare)

Bare replaces the web stack for native UI, so every common thing the web can do needs an answer. Honest status,
2026-11-24. **done** = works today; **Mx** = scheduled in that milestone; **C** = plain C already does it, no API
needed; **beyond** = something the web can't do as easily.

| Web | Bare | Status |
|---|---|---|
| **Layout** | | |
| `display: flex`, `flex-direction` | `bare_row`, `bare_column` | done |
| `padding`, `gap` | `.padding`, `.pad = {t, r, b, l}`, `.gap` | done |
| `flex: 1` / `flex-grow` / `flex-shrink` | `BARE_GROW` + `.grow`, `.shrink` | done |
| `width/height` px, %, `fit-content` | `300`, `BARE_PERCENT(50)`, `BARE_FIT` | done |
| `min-/max-width/height` | `.min_width` ... | done |
| `align-items`, `justify-content` (all 6) | `.align`, `.justify` | done |
| `position: absolute`, overlapping layers | `.position = BARE_ABSOLUTE` + `.anchor`, `.x`, `.y`; `bare_stack`; four-side insets in M10 | done |
| `z-index` | later siblings draw on top; floating layers later | partial |
| `align-self`, `aspect-ratio`, `flex-wrap`, `margin` | `.self`, `.aspect`, `.wrap`, `.margin` | M10 |
| `display: grid` | grid layout | later |
| `overflow: hidden / auto` | `.clip`, `.scroll` (smooth, nested, chaining, draggable overlay scrollbar) | done |
| virtualized long lists (react-window) | `bare_visible(i, count, size)` | done, beyond |
| `scrollTo`, `scrollIntoView`, keyboard scrolling | | later |
| `display: none`, `order` | don't declare it / declare in that order (immediate mode) | C |
| `vw`, `vh`, `calc()`, media queries | `bare_window_size()` and arithmetic, `if (win.x < 700)` | C |
| **Looks** | | |
| `background-color`, `opacity` | `.color`, `.opacity` (multiplies into children) | done |
| `border`, `border-radius` | `.border`, `.border_color`, `.radius` | done |
| `box-shadow` (one, outer) | `.shadow` with blur and spread, Gaussian like CSS | done |
| `backdrop-filter: blur()` | `.glass = BARE_GLASS_FROSTED` | done |
| Apple liquid glass (refraction, dispersion, merging) | `.glass`, `.merge` | beyond |
| per-corner radius, per-side borders, outline | `.radii`, per-side borders, `.outline` | M10 |
| gradients (linear, radial, conic) | `.gradient` | M10 |
| several / inset shadows | | M10 |
| `filter`, `mix-blend-mode` | `.filter`, blend modes | M10 |
| `clip-path`, `mask`, rounded overflow clip | rounded clipping | later |
| `<img>`, `object-fit` | `.image`, `bare_image_load` (PNG, JPEG, BMP, GIF, TGA); object-fit in M10 | done |
| `<canvas>` + WebGL / WebGL2 fragment shaders, render to texture | `bare_canvas`, `bare_shader`, `bare_pass` | done |
| `drawArrays`, `drawArraysInstanced`, vertex buffers | `bare_draw`, `BARE_VERTICES`, `BARE_INSTANCES` | done |
| depth buffer, `DEPTH_TEST`, `depthFunc`, `depthMask`, depth textures | `BARE_DEPTH`, `.depth`, `.depth_test`, `.depth_read_only` | done |
| float textures (`RGBA16F`, `RG16F`, `R16F`), additive blending | `.format`, `.blend = BARE_BLEND_ADD` | done |
| `generateMipmap`, trilinear + anisotropic filtering | `bare_canvas(.mipmaps = true)` (rebuilt after each pass) | done |
| 16 texture units | `BARE_MAX_INPUTS` 16 | done |
| `devicePixelRatio` | `bare_pixel_scale()` | done |
| `texImage2D` updates every frame (video) | `bare_image_update`, `bare_video_pixels` | done |
| WebGPU compute passes, storage buffers and textures | `bare_compute`, `bare_buffer`, `.storage` | done |
| `readPixels` | `bare_canvas_read` (any canvas or image, at its point in the order, delivered at frame end) | done |
| **Transforms and animation** | | |
| `transform: translate()` | `.offset` (sub-pixel smooth, children included) | done |
| `transform: scale()` | `.scale` (drawn and hit-tested) | done |
| `rotate()`, `transform-origin` | `.rotate`, `.origin` | M10 |
| `transition` with `cubic-bezier` | `.animate = BARE_EASE(0.3, BARE_EASE_OUT)` | done |
| spring physics, interruptible without jumps | `BARE_SPRING(response, damping)` | done, beyond |
| animate layout changes (FLIP by hand on the web) | `.animate_layout`: moved elements glide, even to another parent | done, beyond |
| `@keyframes`, looping animation | any value computed from `bare_time()` | C |
| enter / exit transitions | | later |
| **Text** | | |
| text, wrapping, size, colour (inherited), line-height, align, nowrap | `bare_text("...", .size = 20)`, `.text_color` | done |
| `@font-face` | `bare_font_load("x.ttf")`, `bare_font_from_memory` | done |
| letter-spacing, underline / line-through, text-transform, ellipsis, line-clamp | `.letter_spacing`, `.underline`, `.strike`, `.transform`, `.ellipsis`, `.max_lines` | done |
| font-weight, italic, text-shadow, inline spans | `.weight`, `.italic`, `.shadow`, `bare_paragraph` / `bare_span` | done |
| complex scripts (Arabic, Indic), emoji | FreeType + HarfBuzz backend | later |
| `<input>`, `<textarea>`, password, placeholder, selection, focus / Tab, `:focus` | `bare_input(buf, cap, ...)`, `.focusable`, `.focus = {...}`, `bare_focus` | done |
| every editing shortcut, undo / redo, IME composition | built in; remappable with `bare_edit_bind`, callable with `bare_edit` | done, beyond |
| `contenteditable` code editors (CodeMirror, Monaco) | `bare_editor` on a `BareDoc` (multiple carets, find / replace, highlighters) | done |
| **Interaction (the JS part)** | | |
| `:hover`, `:active` | `.hover = {...}`, `.press = {...}` looks, animated by `.animate` | done |
| `onclick`, `oncontextmenu`, hover | `if (bare_box(...).clicked)`: the return value; clicks bubble | done |
| `cursor`, `pointer-events: none` | `.cursor`, `.passthrough` | done |
| keyboard events | `bare_key_down`, `bare_key_pressed` (layout-aware letters) | done |
| `dblclick`, drags | `BareState.double_clicked`; `.pressed` + `bare_mouse()` (the press stays with the element) | done |
| mouse buttons 4/5 | | later |
| clipboard | `bare_clipboard()`, `bare_set_clipboard()` | done (API) |
| state, `useState`, re-render | your C variables; every frame redraws from them | C |
| CSS classes, variables, themes | `.style = &card` (chains), `bare_theme()`, `bare_set_theme` (animated) | done |
| buttons, checkboxes, sliders, list items | `bare_button`, `bare_checkbox`, `bare_slider`, `bare_list_item` | done |
| `<input type=file>`, `showOpenFilePicker` | `bare_file_dialog` (open, save, folder; doesn't block) | done |
| dropping files on the window, `dragover` | `bare_file_dropped()`, `bare_files_over()` | done |
| `window.open`, `getScreenDetails` | `bare_window_new` + `bare_use`, `bare_monitors` | done |
| always-on-top, see-through, click-through windows (Electron's `BrowserWindow`) | `.topmost`, `.transparent`, `.click_through`, `.no_focus` | done (see-through and click-through: Windows) |
| `<audio>` (play, seek, `currentTime`), Web Audio's analyser | `bare_sound_load`, `bare_sound_play_at`, `bare_sound_stop`, `bare_sound_position`, `bare_sound_samples` | done (Windows decodes; elsewhere WAV) |
| `<video>` drawn into a canvas, `getImageData` | `bare_video_load`, `bare_video_pixels` (frames on a thread, kept just ahead) | done (Windows) |
| `<video>` as an element (shown on the GPU, controls) | | later |
| drag and drop inside the app, touch | | later |
| accessibility (screen readers) | platform a11y trees | later |
| runs in a browser | sokol backend + Emscripten | M9 |
| **Cost** | | |
| idle CPU and GPU | 0 (sleeps until input; a page's requestAnimationFrame loop never stops) | beyond |
| CPU and memory while animating | Fluids: ~3x less CPU, ~4-5x less memory than Edge (bench/README.md) | beyond |
| size | one ~4 MB exe with SDL3 static, no runtime | beyond |
| startup | ~0.6 s today, almost all GPU driver setup; target: first paint in tens of ms | not yet |

---

## Needed for the ScreenPlus port (`Wallpaper+\ScreenPlus`, ~9k lines of Direct2D/DirectWrite UI in `src/ui/`)

To be scheduled once M1–M9 land, after an inventory of ScreenPlus's screens (text input and editing for its
`textedit.c` is M7.5): flex-wrap or grid for the thumbnail library, textures updated every frame (GIF/video previews; canvases exist,
updating an image's pixels doesn't yet),
FreeType + HarfBuzz for DirectWrite-level text, Linux (SDL3 already covers it).

## Later (not scheduled)

Grid layout · right-to-left and complex-script editing · drag and drop · touch gestures ·
floating layers (`.layer`) for popups and tooltips · exit/appear
transitions · rounded clipping · OKLab colour interpolation · FreeType + HarfBuzz backend · accessibility (platform
a11y trees) · scripting.
