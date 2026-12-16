# Bare's denoiser: architecture

Status: phases 1-3 built and phase 4 half built (2026-11-28): compute shaders, blue noise, `bare_denoise` (Bare's
own denoiser plus a hook for others) with separate diffuse and specular signals, virtual motion for reflections,
primary surface replacement through mirrors, and upsampling (TAAU); `examples/pathtrace/` runs on it. Sections 2-4
are the design; **section 0 says where the build differs from it** and what it measured. ReSTIR (phase 4) is still
design. Phase 5 (learned) has started (2026-11-30): its training data is built, the network isn't (section 9).

## 0. What's built, and how it measures

### Decisions taken along the way (with the user)

- **Compute shaders are in Bare** (`bare_compute`, `BareBuffer`, `.storage` canvases), done in phase 1. Bare's own
  denoiser doesn't need them (fragment passes run everywhere), but the neural phase does, and so do apps.
- **Denoisers are pluggable.** `bare_denoise(.denoiser = &mine)` hands the same guides to any `BareDenoiser`: an
  app's own, a vendor's, or a future `bare_denoiser_nvidia()` (DLSS Ray Reconstruction through Streamline; closed
  DLLs are acceptable to the user, opt-in like `bare_rt`). NULL means Bare's own.
- **We train our own ray reconstruction model** (phase 5): a recurrent kernel-predicting network that plugs in
  through the same hook, trained on the `ref` mode's reference frames.

### Where the build differs from the design

| Design | Built | Why |
|---|---|---|
| Six guides, with a separate specular signal | Seven (`diffuse`, `specular`, `surface`, `depth_motion`, `albedo`, `emission`, `reflection_motion`); `bare_denoise_guides` makes them | Phase 3. The surface model is metal / roughness: `albedo.a` is metalness, diffuse light is divided by base × (1 − metal), specular by F0 = mix(0.04, base, metal) in `bare_denoise_write`, and the resolve multiplies them back. |
| Virtual motion computed by the denoiser from the hit distance and a camera | The trace writes `reflection_motion` (the reflected point's image behind the mirror, projected into last frame) | The denoiser still needs no camera. The example finds the image at the mirror-equation distance (as far behind as in front for flat surfaces, within R/2 for its balls) and moves it with the surface. |
| Specular history by virtual motion, blended to surface motion by roughness | As designed (surface motion fully from roughness 0.65 down to 0.25, virtual below), with no depth test on the virtual tap (only same surface and normals within ~18°); if that finds nothing, the surface's own spot with a 4-frame history; a moving reflection keeps at most 16-64 frames by roughness | The anti-lag does the rest. |
| Roughness weights in every pass | Specular normal weights sharpen from 32 to 256 as roughness falls; the specular blur radius is × gloss (≈ roughness²); the specular blur also stops at roughness differences | Diffuse has no roughness terms at all now (phase 2 capped diffuse histories by roughness while moving; gone). |
| Upsampling as TAAU in the resolve | `.width / .height` larger than the guides (up to 4×) and `.jitter` (the frame's offset, the same for every pixel; `bare_denoise_jitter(n)` is Halton 2, 3 over 16 frames). Every pass but the resolve runs at the guides' size; the resolve weights the 3 × 3 nearest samples by a Gaussian of their rays' distance to the picture pixel and blends at 0.04-0.2 by the nearest one's weight | |
| Plane tests in view space (needs the camera) | The prepass stores the screen-space slope of 1/depth. 1/depth is linear across a plane on screen, so a neighbour is on the plane if its 1/depth is where the slope predicts. | The denoiser needs no camera or projection at all. The app writes depth, last frame's depth and motion. |
| Firefly clamp in the prepass (3×3 mean + 3σ) | None in the prepass. The temporal pass bounds a sample at 10σ above the pixel's own last ~10 frames. | At 1 spp the glass ball's caustic and the gold ball's highlight *are* fireflies. The clamp removed them (measured: tighter bounds scored worse on every scene). |
| History fix from a mip pyramid | Two rings of 12 Poisson taps (up to 30 px × hit distance × gloss), weighted by each tap's history length | Simpler, no mips, and good enough at this size. Bounding the taps against each other was tried and measured worse (it darkens). |
| Anti-lag removes the noise it explains | Slow vs fast (4-frame) history; beyond 1.5σ + 5 %, the slow length scales down by the ratio and the slow value moves towards the fast one | Tighter (1σ, squared ratio) kept cutting histories on the gold ball and in shadows, and the history fix then smeared them. |
| Stabilization and TAA as two passes | One resolve pass: ×albedo + emission, then Catmull-Rom history clamped to the 3×3 YCoCg neighbourhood, blended at 0.1 in tone-mapped space | One pass fewer; nothing measured worse. |
| Blue noise: 32 slices, stepped by the golden ratio | One 64×64 texture, 4 independent channels, read at a fresh random shift per frame and per group of 4 dimensions | Stepping every dimension by the same golden-ratio amount put a pixel's 2D samples on a line: the reference never converged. |
| Hit distance of the first bounce | min(first bounce, distance to the light) in the example | Direct light changes over about the distance to the light. Without it the ceiling beside the lamp got a bright halo. |
| Primary surface replacement through glass | The trace follows the dominant branch (through, or reflected at grazing angles and inside), traces the other once as emission, and shoots the camera ray through the pixel centre when it meets glass first | Jittered rays through a curved ball land somewhere new every frame and never built a history. |

Not built yet from phase 2's design: Catmull-Rom in the temporal pass (it reads bilinear), the world-space kernel
(the disk is on screen), and the debug view of the blur radius.

### Phase 2, measured (RTX 5070, 1280×800, path traced, 1 sample a pixel)

`bench/denoise_eval.py` against the `ref` mode's mean of 4096 frames, as displayed, panel masked. relMSE: lower is
better; PSNR: higher; "blotch" is the RMS of the error blurred over 8 px (low-frequency error).

| Scene | Old SVGF relMSE / PSNR / blotch | bare_denoise relMSE / PSNR / blotch |
|---|---|---|
| Still, frame 4 | 0.0118 / 26.3 dB / 0.040 | **0.0038 / 33.0 dB / 0.014** |
| Still, frame 64 | 0.0048 / 30.7 dB / 0.025 | **0.0037 / 33.2 dB / 0.016** |
| Orbiting (`spin`, frame 314) | 0.0058 / 30.6 dB / 0.024 | **0.0049 / 32.7 dB / 0.016** |
| Ball moving (frame 300) | 0.0053 / 30.9 dB / 0.023 | **0.0039 / 32.9 dB / 0.017** |

It is ahead in every column. The biggest gain is early: after 4 frames it beats the old SVGF after 64. Frame-to-frame
change while still (frames 63 → 64, RMS) is 0.010; the reference's is 0.

**Cost:** about 1 ms a frame at 1280×800 (Vulkan: 0.94 ms, measured as the frame time added by 10 more denoisers;
D3D12 is close, but vsync quantises it), against the design's 1.7 ms budget. D3D12 and Vulkan agree within 1/255. It
runs on plain `bare` (SDL GPU) and `bare_rt` (Diligent) alike. Memory: 15 canvases of its own, about 140 MB at 1280×800 (the five guides are 48 MB more).

### Phase 3 and upsampling (same machine, a new scene)

The floor now has a glossy coat (roughness 0.12, F0 0.04), so it reflects the room; references re-rendered. `merged`
writes all light into `diffuse` as phase 2 did, through the same build:

| Scene | `merged` relMSE / PSNR / blotch | Split signals | Split, traced at 0.75 | Split, traced at 0.5 |
|---|---|---|---|---|
| Still, frame 4 | 0.0071 / 32.4 / 0.014 | **0.0031 / 33.7 / 0.010** | 0.0039 / 33.1 / 0.013 | 0.0068 / 31.1 / 0.017 |
| Still, frame 64 | 0.0138 / 31.2 / 0.020 | **0.0027 / 34.1 / 0.012** | 0.0040 / 33.3 / 0.015 | 0.0067 / 31.2 / 0.019 |
| Orbiting, frame 314 | 0.0207 / 30.0 / 0.024 | 0.0042 / 33.4 / 0.013 | **0.0043 / 33.5 / 0.013** | 0.0061 / 32.4 / 0.014 |
| Ball moving, frame 300 | 0.0042 / 33.4 / 0.015 | 0.0028 / 33.7 / 0.015 | **0.0030 / 34.0 / 0.014** | 0.0047 / 33.0 / 0.016 |

Merged, the floor's reflections were averaged with its diffuse light and smeared (worse at 64 frames than at 4).
The gold ball's reflection now moves with the ball instead of trailing it; ray traced, the ball is a mirror seen
through (PSR), sharp while it moves. Frame-to-frame change while still: 0.010 (native), 0.006 (0.75). Traced at
half the resolution (a quarter of the rays) it still beats the old SVGF at full resolution everywhere.

**Cost** (scratch bench on plain `bare`, two signals, 1280×800): 1.8 ms native (Vulkan 1.82, D3D12 1.9; one signal
was 1 ms), 0.46 ms (Vulkan) to 0.6 ms (D3D12) with 640×400 guides upsampled to 1280×800. D3D12 and Vulkan agree
within 1/255. 25 canvases of its own (the picture's two at the output size).

**Left for later phases**, visible in the error maps: a residual flicker of about 2.5/255; edges of the
box a little bright (the surface id flips under jitter, so edge pixels restart their history); the caustic under the
glass ball and what's seen through the ball's rim, which are the hardest light paths; speckle along a moving
ball's silhouette (just-uncovered specular gets a narrow fix on smooth surfaces); upsampling: steps along the glass
ball's rim (rays that meet glass go through the pixel centre, so they bring no sub-pixel detail) and 1.8 ms native
is above the design's 1.7 ms budget (skipping specular where a pixel has none is the obvious saving).

### Reproducing

```sh
# BARE_FIXED_DT makes every run identical; BARE_CAPTURE saves frame N.
BARE_FIXED_DT=0.0166666667 BARE_CAPTURE=ref.bmp  BARE_CAPTURE_FRAMES=4096 pathtrace ref
BARE_FIXED_DT=0.0166666667 BARE_CAPTURE=s4.bmp   BARE_CAPTURE_FRAMES=4    pathtrace
BARE_FIXED_DT=0.0166666667 BARE_CAPTURE=spin.bmp BARE_CAPTURE_FRAMES=314  pathtrace spin
BARE_FIXED_DT=0.0166666667 BARE_CAPTURE=refb.bmp BARE_CAPTURE_FRAMES=4096 pathtrace ref ballt=4.9833333
BARE_FIXED_DT=0.0166666667 BARE_CAPTURE=ball.bmp BARE_CAPTURE_FRAMES=300  pathtrace ball
python bench/denoise_eval.py ref.bmp s4.bmp spin.bmp     # and refb.bmp against ball.bmp
```

The old SVGF was measured the same way, from its own build, before it was removed (the example had never been
committed, so its source is gone).

Goal: one or two samples a pixel in, a picture that holds up next to a converged reference out, in real time
(about 2-3 ms at 1280x800 on the RTX 5070), while the camera and objects move. Contact shadows and corners stay
crisp, reflections and what's seen through glass are clean, edges are antialiased, a moving shadow follows its object
without a trail.

## 1. Why the old SVGF smudged

Read against the screenshot of 2026-11-28 (raw on the left, SVGF on the right):

| What shows | Cause in the code |
|---|---|
| Blotchy walls and ceiling | With "Move the ball" on, **every** pixel's history is capped at 24 frames (`pathtrace.c:256`), not just the ball's. White 1-spp noise through five à-trous blurs turns into low-frequency blotches, and 24 frames can't average them away. |
| Corners, the box's foot and contact shadows washed out | The blur radius doesn't depend on anything in the scene. It is 1-16 px everywhere. Near a contact the indirect light comes from a few cm away and varies fast, but the filter only knows normals, planes and luminance. |
| The glass sphere is a field of sparkles | Glass and mirrors get id < 0: a history of 4 frames while moving and only the two finest blur steps. What you see *through* the glass is a diffuse surface, but the denoiser never learns which one. |
| Jagged silhouettes (box top, the light, room edges) with white specks | The G-buffer is one jittered ray per pixel with nearest canvases and nothing resolves it. Edge pixels find no neighbours on their surface, so they keep their raw noise. |
| The glass ball's shadow smears behind it | No motion for moving meshes and no test for "the lighting here changed", only the history cap. |
| Fireflies, a darker picture overall | `min(c, 4.0)` in `trace.glsl` throws energy away instead of handling outliers in the filter. |
| A noisy input to begin with | White-noise random numbers (PCG): the error has energy at every frequency, the worst case for any filter. |

None of this is fixed by tuning SVGF. The design below follows what production real-time path tracers do
(NVIDIA's ReBLUR / ReLAX, A-SVGF, DLSS Ray Reconstruction's inputs, primary surface replacement in Portal RTX).

## 2. Shape

Two halves. The **input** half is GLSL helpers the app's trace shader includes. They make the noise smaller and
better behaved and write a fixed set of guides. The **denoiser** half is Bare's own passes behind one call.

```
app's trace pass (bare_rt.glsl + bare_denoise.glsl)
  │  blue-noise samples · primary surface replacement through mirrors/glass · split diffuse/specular
  │  writes: diffuse+hitdist, specular+hitdist, normal/roughness/id, depth/motion, albedo/F0, emission
  ▼
bare_denoise(...)                                      Bare's shaders (shaders/denoise/*.glsl), plain passes
  1 prepass      fireflies clamped, a small pre-blur sized by hit distance
  2 temporal     reproject (surface motion for diffuse, virtual motion for specular), history length,
                 a fast history beside the slow one: anti-lag
  3 history fix  pixels with < 4 frames (disocclusions) filled from a mip pyramid of their own surface
  4 blur         Poisson disk, radius from history length × hit distance × roughness, rotated per frame
  5 post-blur    smaller and rotated again; its result is the next frame's history (recurrent)
  6 stabilize    temporal again, clamped to the neighbourhood's spread (YCoCg): kills the last flicker
  7 resolve      × albedo, + specular × its reflectance, + emission; TAA / upscale to the output size
  ▼
an RGBA16F canvas, linear HDR (the app tone maps it)
```

The denoiser traces no rays, so it is in plain `bare` and works on any noisy signal: AO in `lasttrain`, stochastic
effects in the ocean, a rasterised renderer with ray-traced shadows.

## 3. Input half (`shaders/bare_denoise.glsl`, `bare_rt.glsl`)

### 3.1 Samples with blue-noise error

`bare_sample1/2(pixel, frame, dimension)`: a spatiotemporal blue-noise texture (64×64, 32 slices, scalar and
vec2) offset per dimension and advanced along the golden ratio per frame. Each pixel's error ends up
high-frequency, which the blur removes almost completely, and the error isn't correlated across frames, which the
temporal passes remove. Measured elsewhere, this is worth about 2-4× the samples at the same quality before any
filter runs. The texture is made by our own void-and-cluster generator (`tools/bluenoise.c`, run at build time like
the shader blobs, result committed in `src/generated/`), so nothing is vendored. `bare_random` stays for the deeper
bounces where it doesn't matter.

### 3.2 Primary surface replacement (PSR)

When the camera ray hits a perfect mirror or smooth glass, the trace shader keeps going along the specular chain
(up to 4 delta bounces) and writes the guides of the **first rough surface** it reaches, not of the glass:

- normal, roughness, albedo and id: that surface's;
- depth: the distance travelled along the chain (the "virtual" depth);
- motion: where that virtual point was last frame (for a flat mirror this is exact; for the curved glass ball it
  is close, and the history tests reject the rest);
- the chain's throughput (glass tint × Fresnel) goes into the albedo, so it's put back at the end.

The red wall seen through the glass ball becomes a red wall to the denoiser, with its own long history and full
blur. The ball's own surface (its reflection, the rim highlight) goes into the specular signal. `bare_psr(...)` in
`bare_denoise.glsl` does the bookkeeping; the app supplies its material test.

### 3.3 Split signals, with hit distance

The trace writes, per pixel, at the primary (or replaced) surface:

| Target | Format | Contents |
|---|---|---|
| 0 diffuse | RGBA16F | diffuse radiance ÷ albedo (demodulated); a = distance to the first bounce's hit |
| 1 specular | RGBA16F | specular radiance ÷ reflectance; a = distance to the specular bounce's hit |
| 2 surface | RGBA16F | normal (octahedral, 2), roughness, material id |
| 3 depth / motion | RGBA32F | view-space depth, motion in pixels to last frame (2), spare |
| 4 albedo | RGBA8 | diffuse albedo (rgb), metalness |
| 5 emission | RGBA16F | light emitted at the surface (never filtered) |

Six outputs, so `BARE_MAX_TARGETS` goes from 4 to 8 (D3D12, Vulkan and Metal all guarantee 8 colour
attachments). `bare_denoise_write(BareDenoiseOut)` fills them all, so the app sets fields of a struct and never
learns the layout.

The hit distances are the key to sharp contact shadows. A bounce that hit something 2 cm away sampled light that
changes over centimetres, so the blur there must be centimetres wide. One that hit the far wall can be blurred
widely. ReBLUR's rule: blur radius ∝ hit distance / (hit distance + view depth), scaled by roughness for specular.

### 3.4 Motion for moving meshes

`bare_scene_move` keeps each mesh's previous transform (one more storage binding, 19). `BareHit` gains
`prev_position` (the hit point carried through last frame's transform). `bare_motion(hit.prev_position,
prev_view_proj, size)` gives the motion vector. Camera motion needs nothing extra: it's the same projection with
last frame's camera.

### 3.5 Optional, later: ReSTIR

Phase 4. ReSTIR GI (reusing good indirect paths across pixels and frames) cuts indirect noise by around an
order of magnitude in scenes like this. ReSTIR DI matters once there are many lights. Both need the app's material
evaluation inside the reuse passes, so they come as `bare_restir.glsl` with reservoirs and reuse loops, plus
callbacks the app defines (`BARE_RESTIR_EVAL`), not as part of `bare_denoise`.

## 4. Denoiser half

All passes are fragment-shader `bare_pass`es on Bare's canvases. Nothing needs compute shaders. Diffuse and
specular go through the same passes side by side (MRT), with their own weights.

### 4.1 Prepass

- **Fireflies:** a sample whose luminance is more than k·σ above its 3×3 neighbourhood (k ≈ 3, without the centre)
  is clamped to that bound. This is local and keeps the energy of real bright features, unlike a global `min`.
- **Pre-blur:** 8 Poisson taps, radius from hit distance (§3.3), plane-distance and normal weights only. It takes
  the worst of the 1-spp variance off before anything is reprojected, so the history starts cleaner.

### 4.2 Temporal accumulation

- Reprojection by the motion vector. History is read with a **Catmull-Rom** filter when all 4×4 taps are on the
  same surface and **bilinear** with per-tap rejection otherwise. Tests: id, plane distance (relative to depth),
  normal.
- Diffuse follows the surface. Specular blends between surface motion (rough) and **virtual motion**, the motion of
  the reflected point found from the specular hit distance, which a smooth reflection follows. The blend is weighted by
  roughness, as in ReBLUR. This is what stops the gold ball's reflections smearing.
- **History length** per pixel, up to 64 frames (diffuse) and 32 × f(roughness) (specular). It's stored with the
  signal and drives everything after it.
- **Anti-lag:** a second history with a 4-frame window runs alongside the slow one. Where the slow and fast
  histories disagree by more than the noise explains, the slow history's length drops at that pixel. The moving
  ball's shadow and toggled lights then update in a few frames while the rest of the room keeps 64. No global cap
  and no `forget`, except on `.reset` (camera cuts).
- Luminance moments (mean, mean of squares) for the variance, as now.

### 4.3 History fix

Pixels with fewer than 4 frames of history (just disoccluded) are filled from a mip pyramid of the accumulated
signal (`.mipmaps` canvases already exist). The fill walks up the levels until it finds enough samples on the same
surface (id + plane test), so a strip of wall uncovered behind the moving box isn't raw noise for a few frames.

### 4.4 Blur and post-blur (replace the five à-trous steps)

- 8-16 Poisson-disk taps per pass, the disk rotated per pixel and per frame. The leftover error is uncorrelated
  across frames, so the next frame's temporal pass averages it out instead of freezing it into blotches.
- **Radius** = base × f(history length) × hit-distance factor × roughness factor. Young histories blur wide, old
  ones narrow (at 64 frames the blur is almost off and the picture converges to the true one). Near contacts the
  radius is small whatever the age.
- **Weights:** plane distance (geometry), normal (power falls with roughness), roughness similarity (specular),
  hit-distance similarity (keeps contact shadows), id. There is **no luminance edge-stopping at wide radii**: it's
  what turns noise into blotches in SVGF. A mild one stays at the smallest radius.
- The taps lie on the surface's tangent plane, not in screen space, so they don't stretch on walls seen at grazing
  angles (ReBLUR's "kernel in world space").
- The post-blur's output becomes the **next frame's history** (recurrent, as ReBLUR does): each frame adds a few
  taps to an already-filtered history, which is why 8-16 taps are enough.

### 4.5 Stabilization

A last temporal pass on the blurred result. Its history is clamped to the 3×3 neighbourhood's mean ± γσ in YCoCg
(γ from history length and anti-lag). It removes the residual shimmer of the rotated kernels without ghosting.
This history is separate from the one in §4.2 and isn't fed back into the blur.

### 4.6 Resolve and antialiasing

Recompose: diffuse × albedo + specular × reflectance (F0 and roughness through a split-sum approximation, or the
app's own value if it writes one) + emission. Then a **TAA / TAAU resolve**:
the trace jitters its primary ray in a Halton(2,3) pattern, Bare un-jitters and resolves with a Catmull-Rom history
and variance clipping. Silhouettes become antialiased, and with `.scale < 1` the path tracer runs at lower
resolution (0.5 is 4× fewer rays) and is upscaled here.

## 5. API (as built)

```c
BareDenoiseGuides g = { 0 };
bare_denoise_guides(&g, w, h);   /* the seven guides */
bare_pass(BARE_DENOISE_TARGETS(g), .shader = trace, .scene = scene, BARE_PARAMS(p));
BareImage clean = bare_denoise(.guides = g);   /* .id, .reset, .strength, .view, .denoiser, .width/.height, .jitter */
```

`shaders/bare_denoise.glsl` declares the seven outputs and `bare_denoise_write(BareDenoiseOut)` fills them, so the
trace sets fields of a struct and never learns the layout. A `BareDenoiser` is `{ name, user, run, free_state }`:
`run(user, &state, &input)` queues whatever it likes and returns a canvas; `free_state` is called when its call site
goes a frame unused or the context ends. Bare's own is one of these (`src/core/denoise.c`), so a vendor's or a
trained one replaces it without the app changing anything else.

Core / backend split as designed: `src/core/denoise.c` queues passes and is tested headlessly (`test_denoise.c`:
passes and their wiring, state kept and ping-ponged, resize, eviction, a custom denoiser, mistakes). The shaders are
`shaders/denoise/*.glsl`, compiled into `shaders/generated/denoise_shaders.h` by `bare_add_shaders(bare_core ...)`.

## 6. Measuring

`examples/pathtrace` has `ref` (the running mean of every raw sample since the camera last moved), `ballt=T` (the
ball held still where it is at T seconds, for a reference of the moving-ball scene), `view=N` and `nopanel`.
`bench/denoise_eval.py` gives relMSE, PSNR and the low-frequency error. Section 0 lists the commands and the
results. Not built yet: FLIP, scenes for contact shadows close up and a disocclusion sweep, and a reference per frame
of a moving camera path (the moving scenes are compared at one frame).

## 7. Phases

1. **Foundations.** Done: `BARE_MAX_TARGETS` 8, `hit.prev_position`, blue noise, compute shaders, the harness.
2. **The denoiser, diffuse.** Done: prepass, temporal with anti-lag, history fix, hit-distance blur + recurrent
   post-blur, resolve with TAA; the pluggable `BareDenoiser`; `pathtrace.c` on it, the SVGF gone.
3. **Specular and glass.** Done: a separate specular signal, virtual motion for reflections, roughness weights in
   every pass; primary surface replacement through mirrors as well as glass (the example, ray traced).
4. **Input boost.** Done: upsampling (TAAU) to `.width / .height`, measured at 0.5 and 0.75. Not done: ReSTIR GI
   (and DI) helpers.
5. **Learned.** (a) `bare_denoiser_nvidia()`: DLSS Ray Reconstruction via Streamline behind the `BareDenoiser`
   hook (a C++ shim; NVIDIA's closed DLLs, opt-in). (b) Our own model: a small recurrent U-Net predicting
   per-pixel kernels, trained offline on `ref` frames and run with `bare_compute` (cooperative matrices / fp16 where
   the GPU has them), also behind the hook. Started: the training data (section 9).

## 8. Limits to expect

- Caustics (the bright spot the glass ball focuses onto the floor) are paths a path tracer finds rarely. At 1 spp
  they stay blurred or dim until the camera stops. Fixing that is a sampling problem (path guiding, photons), not a
  filtering one.
- Curved glass reprojects approximately. A fast pan across the glass ball will briefly look softer than the walls.
- Very glossy surfaces with low roughness keep the shortest histories and show the most residual noise in motion.

## 9. The learned denoiser (phase 5b)

Goal: a network that takes the same seven guides and, at about 2-3 ms at 1280x800, beats `bare_denoise` on every
scene of section 0 and holds up against DLSS Ray Reconstruction. We can only claim the second once RR runs on the
same scenes (phase 5a). RR is trained on far more varied content, so the realistic win is "better than RR on
scenes like Bare's, cheaper, on any GPU".

Plan:

1. **Data** (done 2026-11-30, below).
2. **Model** (`neural/`, PyTorch 2.11 + CUDA 12.8 on the RTX 5070): a small recurrent U-Net predicting per-pixel
   kernels at a few scales plus a temporal blend weight, on demodulated diffuse and specular, the guides, last
   frame's output and its own hidden state warped by the motion vectors. Trained on 256x256 crops of 8-frame
   sequences with a per-pixel loss (relative / tone-mapped) plus a temporal one.
3. **Inference in Bare**: weights in a generated header, fp16 `bare_compute` passes behind the `BareDenoiser` hook.
   Full-resolution layers few and thin (a 3x3 conv with 32 channels in and out at 1280x800 is ~18 GFLOP, ~0.6 ms at
   best), most of the work at half and quarter size. Whether SDL GPU or Diligent can reach tensor cores
   (cooperative matrices) isn't known yet.
4. **Measure** with `bench/denoise_eval.py` and the dataset's own held-out shots, against `bare_denoise`.

### Data, as built

- **`bare_canvas_read(canvas, done, user)`** (bare.h): WebGL's `readPixels`. Queued in call order like a pass
  (`BARE_GPU_READ`); both renderers copy the canvas at that point (SDL GPU: a download transfer buffer per read;
  Diligent: a staging texture, reused across frames by size and format), wait for the GPU at the end of the frame
  and call `done` with the pixels in the stored format. Checked on SDL GPU (D3D12 and Vulkan agree byte for byte:
  call order, RGBA8 / RGBA16F / RGBA32F) and Diligent (through the dumps); `test_gpu.c` covers the queue and the
  mistakes.
- **`pathtrace seed=S`** (`examples/pathtrace/dataset.c`): a seeded variation of the room (wall colours, the
  floor matte or coated, the light's colour and power, the box matte / coated / metal, the sphere glass / metal /
  coated / matte, the ball metal or coated, where the box and the sphere stand) on a scripted camera path: an
  orbit plus a pan, still in a quarter of the shots, otherwise log-uniform rates from a slow drift to about
  20 px a frame at 640 wide; the ball moves in 60 %. Everything is a function of the shot's clock, frame / 60.
- **`dump=DIR frames=N size=WxH`**: every frame's seven guides and `bare_denoise`'s picture, as
  `<name>_<frame>.raw` (rows top first, no padding), `meta.json` (formats, sizes) and `frames.jsonl` (cameras).
  With **`ref spp=N`** it writes each frame's reference instead: the mean of N samples with the clock held at that
  frame, 32 samples a presented frame (presenting has a ~6 ms floor here whether vsync is on or not, so one sample
  a frame was 7.6x slower; the result is bit-identical).
- **`neural/dataset.py`** loads a dump; `check NOISY REF` verifies a pair: the noisy frames average to the
  reference (ratio 0.99-1.005 on every frame checked), and warping the last reference by the motion vectors
  brings it closer to this one (0.0074 -> 0.0054 mean error on a moving shot at 1024 spp; the rest is reference
  noise and disocclusion). Convention: a point was last frame at its pixel + motion.
- **`neural/make_dataset.py --out DIR --seeds 0-63 --frames 32 --spp 1024`** renders noisy + reference for each
  seed, checks the pair, and skips seeds already done. Cost: ~0.7 ms a reference sample at 640x400, ~4 s for an
  8-frame shot at 512 spp; about 21 MB a frame at 640x400 (85 MB at 1280x800), so 64 shots of 32 frames is ~43 GB
  at 640x400.

The set (2026-11-30): 64 shots x 32 frames at 640x400, 1024 spp references, in `J:are_data` (40 GB),
every pair checked. Seeds 56-63 are held out.

### v1 trained (2026-12-01)

`neural/model.py`: a 4-level U-Net predicting 5x5 kernels at full, 1/2 and 1/4 resolution for diffuse and
specular, coarse-to-fine blend weights, a temporal blend with last frame's output (warped by motion, specular by
reflection motion, rejected where the warped depth disagrees by > 3 %) and 8 recurrent hidden channels.
`neural/train.py`: 256x256 crops of 8-frame windows, L1 on log(1 + light) plus the same on frame-to-frame change,
AdamW, bf16, cosine schedule; data kept as half floats until the GPU (loading was 8x slower in float32).
`neural/evaluate.py`: whole 32-frame sequences from frame 0, as an app runs them.

Held-out seeds 56-63 (never trained on; frames 4-31 unless noted):

| Method | PSNR (frames 0-3) | PSNR | relMSE | flicker | multiply-adds / pixel |
|---|---|---|---|---|---|
| noisy (1 spp) | 23.66 | 23.76 | 2.13 | 0.0386 | |
| bare_denoise | 34.29 | 35.17 | 0.0119 | 0.0052 | |
| v1 small (19.5k steps, 3.5 h) | 37.21 | **37.72** | **0.0062** | 0.0051 | 32k |
| v1 big (11k steps so far) | 37.39 | 37.88 | 0.0062 | 0.0051 | 93k |

The small model beats bare_denoise on all 8 held-out shots (+0.9 to +4.1 dB), most early (+2.9 dB in frames 0-3:
no history yet) and least on the moving-camera shot 57 (+0.85 dB); flicker is the same. The big one is barely
better: capacity isn't the limit, data is. Caveats: the held-out shots are the same room in other colours, only
two of eight have a moving camera, and the references (1024 spp) still have grain, which caps every PSNR.

Next: the small model is ~2.5-3x the real-time budget (33 GMAC at 1280x800; ~12 GMAC fits 2-3 ms): shrink it
(fewer full-resolution channels, half-resolution features) and distil from big; port to `bare_compute` behind
`BareDenoiser`; dataset v2 with foliage and hair (the user's requirement), more moving-camera shots, ray traced
shots, other scenes.

### Real-time size and dataset v2 (2026-12-01, in progress)

- **`--size rt`** (`model.py` `SIZES`): channels 12/24/32/48, one convolution per block except two at 1/4:
  15.6k multiply-adds a pixel, 16 GMAC at 1280x800. In PyTorch (fp16, 1280x800) big, small and rt all take
  26-33 ms: many small ops and the `unfold` kernel application dominate, not the arithmetic, so the real cost
  will come from the `bare_compute` port, where the multiply-adds are the guide.
- **The scene, v2** (`examples/pathtrace/props.c`, `dataset.c`; 13 meshes, `MESHES` in `trace.glsl` and
  `pathtrace.h`; meshes a shot doesn't use wait at y = -1000, so the default room is unchanged):
  - **Foliage**: up to two plants per shot, swaying about the base with gusts. A seed picks the kind: a tuft of
    blades, a leafy bush, or a trailing plant (stems as tubes, folded drooping leaves around them by the golden
    angle). Material kind 4, a leaf: diffuse on both sides, `shape.w` of the light let through (sampled on both
    sides, the side of a bounce picked by its share), a tint per leaf.
  - **Hair**: a head on the box in half the shots, turning and nodding. 12-22k strands as three-sided tubes
    0.4-0.8 mm wide (under a pixel at most distances), grown in clumps from a scalp with a parting, combed down
    and back, draped over the head and settling on what it stands on; short to long, straight or curly, a tint
    per strand, a glossy coat (kind 3) in natural or dyed colours. Real geometry, so this is the case where game
    path tracers smear hair in motion; Capcom-style exact strands with denoised lighting are for later.
  - **Variety**: the ceiling light's size (0.3-1 m a side) and place; world-space patterns (checks, stripes,
    blotches) on walls, the box and an opaque sphere, which only the albedo carries; the ball a lamp in 12 % of
    shots (not sampled directly: fireflies to learn); close-ups of the hair or a plant in ~40 % of shots; camera
    paths redrawn until they stay inside the room and out of every object for two seconds.
- **The set**: 48 shots in `J:\bare_data_v2`, seeds 1000-1047 (1040-1047 held out), same format; `train.py
  --data` takes several folders.
