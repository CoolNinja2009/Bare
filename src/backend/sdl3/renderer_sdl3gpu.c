/* renderer_sdl3gpu.c: BareRenderer on the SDL3 GPU API (ARCHITECTURE §10).
 *
 * Every rect, glyph and image becomes one instance of a quad drawn by
 * shaders/bare.glsl; consecutive instances that share a texture and scissor are
 * one draw call.
 *
 * Frames are drawn into an offscreen "scene" texture and then copied to the
 * window. Liquid glass needs that: before each glass command the scene so far
 * is copied into a mipmapped "backdrop" texture, which shaders/glass.glsl
 * samples and bends.
 *
 * Capture: if the environment variable BARE_CAPTURE names a .bmp file, every
 * frame is also saved there. Used to check rendering without screenshots (and,
 * in M9, to compare backends). */
#include "bare/bare_backend.h"
#include "bare_shaders.h"
#include "backend/dxbc.h"
#include "backend/headless/headless.h"
#include <SDL3/SDL.h>
#include "see_through.h"
#include "soft.h"
#include <string.h>

void bare__d3d12_warm_start(bool low_power);     /* d3d12_warm.c */
void bare__d3d12_warm_wait(void);
void bare__d3d12_warm_release(void);

typedef struct Instance {
    float rect[4], radii[4], fill[4], border_color[4], shadow_color[4], shadow[4], uv[4], params[4];
} Instance;

typedef struct Batch {
    Uint32   first, count;
    Uint32   texture;          /* 0 = the white texture */
    int      glass;            /* >= 0: a glass draw (index into gpu.glass) instead of instances */
    SDL_Rect scissor;
} Batch;

/* Uniforms for one glass draw; layouts match shaders/glass.glsl (std140). */
typedef struct GlassVert { float viewport[4], bounds[4]; } GlassVert;
typedef struct GlassFrag {
    float shapes[8][4], radii[8], p0[4], p1[4], tint[4], shadow[4], shadow_color[4], target[4], p2[4], p3[4], liquid[4];
} GlassFrag;
typedef struct GlassDraw { GlassVert vert; GlassFrag frag; } GlassDraw;

typedef struct Texture {
    SDL_GPUTexture      *tex;
    int                  w, h;
    BareTexFormat        format;        /* glyph atlas uploads */
    SDL_GPUTextureFormat gpu_format;    /* images and canvases */
    SDL_GPUSampler      *sampler;       /* NULL = the default (bilinear, clamped) */
    Uint32               levels;        /* mip levels: > 1 for canvases with .mipmaps */
    bool                 image;         /* made by the app: desc is how */
    BareGpuImage         desc;
} Texture;

/* An app shader for canvas passes and draws, with a pipeline per (target
 * formats, blend, and for draws the vertex layout, strip and flip). */
typedef struct PassPipeline {
    SDL_GPUTextureFormat     formats[BARE_MAX_TARGETS];
    int                      targets;
    BareBlend                blend;
    int                      vertex_size, instance_size;
    bool                     strip, flip;
    SDL_GPUTextureFormat     depth_format;      /* INVALID: no depth buffer */
    BareDepthTest            depth_test;
    bool                     depth_write;
    SDL_GPUGraphicsPipeline *pipeline;
} PassPipeline;

#define MAX_PASS_PIPELINES 12

typedef struct UserShader {
    SDL_GPUShader *fs;
    SDL_GPUShader *vs[2];     /* a program's vertex half: as written, with y flipped (bottom_up targets) */
    int            vert_samplers;
    bool           no_uv;     /* drawn with the pass vertex shader without v_uv */
    bool           dxbc;      /* made from DXBC: its vertex half must be DXBC too */
    PassPipeline   pipes[MAX_PASS_PIPELINES];
    int            pipe_count;
    SDL_GPUComputePipeline *cs;   /* a compute shader (bare_compute) */
    const BareShaderCode *code;
} UserShader;

typedef struct StorageBuffer { SDL_GPUBuffer *buf; Uint32 size; } StorageBuffer;

/* A bare_canvas_read recorded this frame: its copy lands in its own transfer buffer. */
typedef struct PendingRead {
    BareGpuRead            read;
    SDL_GPUTransferBuffer *xfer;     /* NULL: couldn't be read */
    BarePixels             pixels;
} PendingRead;

#define MAX_CLIP_DEPTH 64

/* One window's part. */
typedef struct GpuTarget {
    SDL_Window              *window;
    bool                     claimed;            /* the device has the window (not while the CPU draws) */
    BareLayered             *layered;            /* see-through on Windows: no swap chain, frames are read back */
    SDL_GPUTexture          *scene, *backdrop;
    Uint32                   scene_w, scene_h;
    SDL_GPUTransferBuffer   *read_xfer;          /* layered */
    Uint32                   read_cap;
    BareFrameSink            sink;               /* read_frames: every frame goes here too */
    void                    *sink_user;
    /* .desktop_glass: the scene over the desktop, only ever seen through glass */
    SDL_GPUTexture          *desktop, *under;
    Uint32                   desktop_w, desktop_h;
    struct GpuTarget        *next;
} GpuTarget;

typedef struct GpuRenderer {
    SDL_GPUDevice           *device;
    GpuTarget               *targets, *t;        /* t: the one being drawn */
    SDL_GPUGraphicsPipeline *pipeline, *glass_pipeline;
    SDL_GPUTextureFormat     format;
    SDL_GPUSampler          *sampler, *mip_sampler;
    SDL_GPUSampler          *samplers[4];        /* [nearest][repeat]; [0][0] = sampler */
    SDL_GPUSampler          *mip_samplers[2];    /* [repeat]: trilinear, anisotropic, for .mipmaps canvases */
    SDL_GPUShader           *pass_vs[2][2];      /* shaders/pass.glsl, [without v_uv][as DXBC] */
    SDL_GPUTexture          *white;

    SDL_GPUBuffer           *instance_buf;
    SDL_GPUTransferBuffer   *instance_xfer;
    Uint32                   instance_cap;       /* in instances */

    SDL_GPUTransferBuffer   *upload_xfer;
    Uint32                   upload_cap;         /* bytes */
    SDL_GPUTransferBuffer   *image_xfer;         /* the frame's image uploads */
    Uint32                   image_cap;          /* bytes */
    SDL_GPUBuffer           *draw_buf;           /* the frame's vertex and instance data (bare_draw) */
    SDL_GPUTransferBuffer   *draw_xfer;
    Uint32                   draw_cap;           /* bytes */
    Uint32                  *draw_offsets;       /* per draw: its vertices' and instances' offsets */
    Uint32                   draw_offset_cap;

    Instance  *instances; Uint32 instance_count, instances_alloc;
    Batch     *batches;   Uint32 batch_count, batches_alloc;
    GlassDraw *glass;     Uint32 glass_count, glass_alloc;
    Texture   *textures;  Uint32 texture_cap;
    UserShader *shaders;  Uint32 shader_cap;
    StorageBuffer *buffers; Uint32 buffer_cap;   /* bare_buffer, by id */
    PendingRead *reads;   Uint32 read_count, read_alloc;

    const char              *capture_path;
    GpuTarget               *capture_target;     /* the window BARE_CAPTURE saves */
    SDL_GPUTransferBuffer   *capture_xfer;
    Uint32                   capture_cap;
} GpuRenderer;

static GpuRenderer gpu;

/* ---- setup -------------------------------------------------------------- */

typedef struct ShaderCode {
    const unsigned char *spirv, *dxil, *msl;
    size_t spirv_size, dxil_size, msl_size;
    Uint32 uniforms, samplers;
    const unsigned char *dxbc;   /* optional: preferred on D3D12 */
    size_t dxbc_size;
} ShaderCode;

#define CODE(name, u, smp) { name##_spirv, name##_dxil, name##_msl, \
                             sizeof name##_spirv, sizeof name##_dxil, sizeof name##_msl, u, smp, NULL, 0 }
#define CODE_DXBC(name, u, smp) { name##_spirv, name##_dxil, name##_msl, \
                                  sizeof name##_spirv, sizeof name##_dxil, sizeof name##_msl, u, smp, \
                                  name##_dxbc, sizeof name##_dxbc }

/* On D3D12, code that has DXBC is made from it, made strict (see dxbc.h):
 * FXC's output run as written is how browsers' WebGL comes out on Windows, so
 * ported WebGL shaders give the same bits (DXC reassociates float maths, and
 * so does the driver when allowed). *dxbc says whether it was used. */
static SDL_GPUShader *make_shader_ex(SDL_GPUShaderStage stage, ShaderCode c, bool *dxbc) {
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(gpu.device);
    SDL_GPUShaderCreateInfo info;
    SDL_zero(info);
    info.stage = stage;
    info.num_uniform_buffers = c.uniforms;
    info.num_samplers = c.samplers;
    unsigned char *strict = NULL;
    if (dxbc) *dxbc = false;
    if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
        info.code = c.spirv;
        info.code_size = c.spirv_size;
        info.entrypoint = "main";
    } else if (c.dxbc && (formats & SDL_GPU_SHADERFORMAT_DXBC)) {
        strict = SDL_malloc(c.dxbc_size);
        if (!strict) return NULL;
        memcpy(strict, c.dxbc, c.dxbc_size);
        if (!bare_dxbc_make_strict(strict, c.dxbc_size)) SDL_Log("bare: unrecognised DXBC, used as it is");
        info.format = SDL_GPU_SHADERFORMAT_DXBC;
        info.code = strict;
        info.code_size = c.dxbc_size;
        info.entrypoint = "main";
        if (dxbc) *dxbc = true;
    } else if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
        info.format = SDL_GPU_SHADERFORMAT_DXIL;
        info.code = c.dxil;
        info.code_size = c.dxil_size;
        info.entrypoint = "main";
    } else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
        info.format = SDL_GPU_SHADERFORMAT_MSL;
        info.code = c.msl;
        info.code_size = c.msl_size;
        info.entrypoint = "main0";
    } else {
        SDL_Log("bare: no supported shader format");
        return NULL;
    }
    SDL_GPUShader *sh = SDL_CreateGPUShader(gpu.device, &info);
    if (!sh) SDL_Log("bare: SDL_CreateGPUShader failed: %s", SDL_GetError());
    SDL_free(strict);
    return sh;
}

static SDL_GPUShader *make_shader(SDL_GPUShaderStage stage, ShaderCode c) { return make_shader_ex(stage, c, NULL); }

static SDL_GPUGraphicsPipeline *make_pipeline(ShaderCode vcode, ShaderCode fcode, bool instanced) {
    SDL_GPUShader *vs = make_shader(SDL_GPU_SHADERSTAGE_VERTEX, vcode);
    SDL_GPUShader *fs = make_shader(SDL_GPU_SHADERSTAGE_FRAGMENT, fcode);
    if (!vs || !fs) return NULL;

    SDL_GPUVertexBufferDescription vb;
    SDL_zero(vb);
    vb.slot = 0;
    vb.pitch = sizeof(Instance);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

    SDL_GPUVertexAttribute attrs[8];
    for (Uint32 i = 0; i < 8; i++) {
        attrs[i].location = i;
        attrs[i].buffer_slot = 0;
        attrs[i].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
        attrs[i].offset = i * 16;
    }

    SDL_GPUColorTargetDescription target;
    SDL_zero(target);
    target.format = gpu.format;
    target.blend_state.enable_blend = true;     /* premultiplied alpha */
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(info);
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    if (instanced) {
        info.vertex_input_state.vertex_buffer_descriptions = &vb;
        info.vertex_input_state.num_vertex_buffers = 1;
        info.vertex_input_state.vertex_attributes = attrs;
        info.vertex_input_state.num_vertex_attributes = 8;
    }
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    SDL_GPUGraphicsPipeline *pipeline = SDL_CreateGPUGraphicsPipeline(gpu.device, &info);
    SDL_ReleaseGPUShader(gpu.device, vs);
    SDL_ReleaseGPUShader(gpu.device, fs);
    if (!pipeline) SDL_Log("bare: pipeline creation failed: %s", SDL_GetError());
    return pipeline;
}

static SDL_GPUTexture *make_texture(int w, int h, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags usage,
                                    Uint32 levels) {
    SDL_GPUTextureCreateInfo info;
    SDL_zero(info);
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = (Uint32)w;
    info.height = (Uint32)h;
    info.layer_count_or_depth = 1;
    info.num_levels = levels;
    return SDL_CreateGPUTexture(gpu.device, &info);
}

/* Grows a transfer buffer to hold `need` bytes. */
static bool ensure_xfer(SDL_GPUTransferBuffer **buf, Uint32 *cap, Uint32 need, SDL_GPUTransferBufferUsage usage) {
    if (*buf && *cap >= need) return true;
    Uint32 size = *cap ? *cap : 64 * 1024;
    while (size < need) size *= 2;
    if (*buf) SDL_ReleaseGPUTransferBuffer(gpu.device, *buf);
    SDL_GPUTransferBufferCreateInfo info = { .usage = usage, .size = size };
    *buf = SDL_CreateGPUTransferBuffer(gpu.device, &info);
    *cap = *buf ? size : 0;
    return *buf != NULL;
}

/* The first frames can come from the CPU (soft.c, see init_early). */
static struct {
    BareSoft           *soft;       /* not NULL: frames come from the CPU */
    BarePlatform        platform;
    GpuTarget          *target;     /* the window that it draws: the first one */
    SDL_Thread         *thread;
    SDL_AtomicInt       done;       /* the thread has the device, or it failed */
    bool                ok, never;  /* never: no GPU comes, soft stays */
    GpuTarget          *pane;       /* the window with BarePlatform.picture_pane on. The GPU can have the window before its first frame shows */
    const uint32_t     *pixels;     /* the last frame */
    int                 w, h;
    Uint64              shown;
} early;

/* bare_window_cpu: the CPU draws the window for as long as no canvas needs the GPU, so the graphics driver, which can take more
 * memory than the rest of the program, is not in the process. The device is made when a frame has a pass, a draw or a read (the CPU
 * draws on until it is ready, as at a start), and goes after REST_NS without one. Windows only. */
#define REST_NS 4000000000ull

static struct {
    bool   want;
    Uint64 used;        /* the last frame that needed the GPU */
    bool   stuck;       /* the way back to the CPU failed: not again */
} cpu;

/* bare_window_low_power: the GPU that saves power, on a PC with two. */
static bool low_power;

void bare__sdl3gpu_low_power(bool on) { low_power = on; }

static bool wants_low_power(void) {
    const char *gpu_env = SDL_getenv("BARE_GPU");
    if (gpu_env && !SDL_strcasecmp(gpu_env, "low")) return true;
    if (gpu_env && !SDL_strcasecmp(gpu_env, "high")) return false;
    return low_power;
}

static bool resting(void) { return early.soft && !early.never && !early.thread; }

static void early_change(void);
static int SDLCALL early_thread(void *arg);

/* The CPU draws on, and the GPU gets ready. */
static void start_device(void) {
    bare__soft_rest(early.soft, false);
    SDL_SetAtomicInt(&early.done, 0);
    early.ok = false;
    bare__d3d12_warm_start(wants_low_power());
    early.thread = SDL_CreateThread(early_thread, "bare gpu", NULL);
    if (!early.thread) early_thread(NULL);
}

/* What needs the GPU waits for it: another window, or the end of the first one. */
static void early_end(void) {
    if (!early.soft || early.never) return;
    if (resting()) start_device();
    early_change();
}

/* `bare test --gpu` (backend/headless/): the window is SDL's offscreen driver's. It has no swap chain, and a frame ends in its scene
 * texture, where last_frame finds it. */
static bool offscreen(void) { return bare__headless(); }

/* Its last frame couldn't be drawn. Kept at once, as later calls can change SDL's own text. */
static char failure[256];
static void failed(void) { if (offscreen() && !*failure) SDL_snprintf(failure, sizeof failure, "%s", *SDL_GetError() ? SDL_GetError() : "SDL gives no reason"); }
const char *bare__sdl3gpu_failure(void) { return *failure ? failure : NULL; }

static void release_target(GpuTarget *t) {
    if (!t->claimed) return;    /* only the CPU drew into it */
    SDL_WaitForGPUIdle(gpu.device);
    SDL_GPUTexture *textures[] = { t->scene, t->backdrop, t->desktop, t->under };
    for (int i = 0; i < 4; i++) if (textures[i]) SDL_ReleaseGPUTexture(gpu.device, textures[i]);
    if (t->read_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, t->read_xfer);
    if (t->layered) bare__layered_close(t->layered);
    else if (!offscreen()) SDL_ReleaseWindowFromGPUDevice(gpu.device, t->window);
    *t = (GpuTarget){ .window = t->window, .sink = t->sink, .sink_user = t->sink_user, .next = t->next };
}

static void remove_window(void *self) {
    GpuTarget *t = self;
    if (resting() && early.target == t) {   /* it never needed the GPU */
        bare__soft_free(early.soft);
        early.soft = NULL;
    }
    early_end();
    release_target(t);
    for (GpuTarget **at = &gpu.targets; *at; at = &(*at)->next)
        if (*at == t) { *at = t->next; break; }
    if (early.target == t) early.target = NULL;
    if (early.pane == t) early.pane = NULL;
    if (gpu.t == t) gpu.t = NULL;
    if (gpu.capture_target == t) gpu.capture_target = NULL;
    SDL_free(t);
}

static GpuTarget *new_target(const BarePlatform *platform) {
    SDL_Window *window = platform->native(platform->self, BARE_NATIVE_SDL_WINDOW);
    GpuTarget *t = window ? SDL_calloc(1, sizeof *t) : NULL;
    if (!t) return NULL;
    t->window = window;
    t->next = gpu.targets;
    gpu.targets = t;
    return t;
}

/* Gives the window to the device. */
static bool claim(GpuTarget *t) {
    if (offscreen()) return t->claimed = true;
    bool transparent = SDL_GetBooleanProperty(SDL_GetWindowProperties(t->window), BARE__SDL3_TRANSPARENT, false);
    if (transparent) t->layered = bare__layered_open(t->window);
    if (!t->layered) {
        if (!SDL_ClaimWindowForGPUDevice(gpu.device, t->window)) {
            SDL_Log("bare: SDL_ClaimWindowForGPUDevice failed: %s", SDL_GetError());
            return false;
        }
        if (transparent && !bare__sdl3_see_through(t->window))
            SDL_Log("bare: transparent windows aren't supported here; the window is opaque");
    }
    t->claimed = true;
    return true;
}

static void *add_window(const BarePlatform *platform) {
    early_end();
    if (early.soft) return NULL;    /* no GPU: the CPU draws one window only */
    GpuTarget *t = new_target(platform);
    if (t && !claim(t)) { remove_window(t); return NULL; }
    return t;
}

/* The device. It needs no window, so it can be made on a thread (init_early). */
static bool init_device(void) {
    bool debug = SDL_getenv("BARE_GPU_DEBUG") != NULL;
    bare__d3d12_warm_wait();   /* the device SDL is about to create is alive already (d3d12_warm.c) */
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXBC_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, debug);
    SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, wants_low_power());
    gpu.device = SDL_CreateGPUDeviceWithProperties(props);
    SDL_DestroyProperties(props);
    bare__d3d12_warm_release();
    if (!gpu.device) {
        SDL_Log("bare: SDL_CreateGPUDeviceWithProperties failed: %s", SDL_GetError());
        return false;
    }
    return true;
}

static bool init_window_pipelines(void) {
    ShaderCode bare_v = CODE(bare_vert, 1, 0), bare_f = CODE(bare_frag, 0, 1);
    ShaderCode glass_v = CODE(glass_vert, 1, 0), glass_f = CODE(glass_frag, 1, 1);
    gpu.pipeline = make_pipeline(bare_v, bare_f, true);
    gpu.glass_pipeline = make_pipeline(glass_v, glass_f, false);
    return gpu.pipeline && gpu.glass_pipeline;
}

/* All that needs the device and gpu.format. */
static bool init_rest(void) {
    if (!init_window_pipelines()) return false;
    SDL_GPUSamplerCreateInfo si;
    SDL_zero(si);
    si.min_filter = SDL_GPU_FILTER_LINEAR;
    si.mag_filter = SDL_GPU_FILTER_LINEAR;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    si.address_mode_u = si.address_mode_v = si.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    gpu.sampler = SDL_CreateGPUSampler(gpu.device, &si);
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;   /* trilinear for the frosted backdrop */
    si.max_lod = 16.0f;
    gpu.mip_sampler = SDL_CreateGPUSampler(gpu.device, &si);
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    si.max_lod = 0;
    for (int k = 0; k < 4; k++) {   /* for images and canvases: [nearest][repeat] */
        bool nearest = k & 2, repeat = k & 1;
        si.min_filter = si.mag_filter = nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
        si.address_mode_u = si.address_mode_v = si.address_mode_w =
            repeat ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        gpu.samplers[k] = k == 0 ? gpu.sampler : SDL_CreateGPUSampler(gpu.device, &si);
        if (!gpu.samplers[k]) return false;
    }
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
    si.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    si.max_lod = 16.0f;
    si.enable_anisotropy = true;
    si.max_anisotropy = 8.0f;
    for (int k = 0; k < 2; k++) {
        si.address_mode_u = si.address_mode_v = si.address_mode_w =
            k ? SDL_GPU_SAMPLERADDRESSMODE_REPEAT : SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        gpu.mip_samplers[k] = SDL_CreateGPUSampler(gpu.device, &si);
        if (!gpu.mip_samplers[k]) return false;
    }
    /* The pass vertex shader with and without v_uv, each also as DXBC (on
     * D3D12) for fragment shaders made from DXBC: a pipeline can't mix them. */
    ShaderCode pass_v[2] = { CODE_DXBC(pass_vert, 0, 0), CODE_DXBC(pass_nouv_vert, 0, 0) };
    for (int k = 0; k < 2; k++) {
        ShaderCode plain = pass_v[k];
        plain.dxbc = NULL;
        gpu.pass_vs[k][0] = make_shader(SDL_GPU_SHADERSTAGE_VERTEX, plain);
        gpu.pass_vs[k][1] = make_shader(SDL_GPU_SHADERSTAGE_VERTEX, pass_v[k]);
        if (!gpu.pass_vs[k][0] || !gpu.pass_vs[k][1]) return false;
    }

    /* A 1x1 white texture so the sampler binding is always valid. */
    gpu.white = make_texture(1, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    if (!gpu.sampler || !gpu.mip_sampler || !gpu.white) return false;
    if (!ensure_xfer(&gpu.upload_xfer, &gpu.upload_cap, 4, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD)) return false;
    Uint8 *p = SDL_MapGPUTransferBuffer(gpu.device, gpu.upload_xfer, false);
    p[0] = p[1] = p[2] = p[3] = 255;
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.upload_xfer);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(gpu.device);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src = { .transfer_buffer = gpu.upload_xfer };
    SDL_GPUTextureRegion dst = { .texture = gpu.white, .w = 1, .h = 1, .d = 1 };
    SDL_UploadToGPUTexture(copy, &src, &dst, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);

    const char *capture = SDL_getenv("BARE_CAPTURE");
    /* a copy: the text moves when the app changes its environment */
    gpu.capture_path = capture && *capture ? SDL_strdup(capture) : NULL;
    return true;
}

static void *init(const BarePlatform *platform) {
    early.platform = *platform;
    GpuTarget *first = init_device() ? new_target(platform) : NULL;
    if (!first || !claim(first)) return NULL;
    /* Every window's scene is in this format; the copy to a swap chain converts if one differs. */
    gpu.format = first->layered || offscreen() ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
                                               : SDL_GetGPUSwapchainTextureFormat(gpu.device, first->window);
    return init_rest() ? first : NULL;
}

/* ---- the first frames on the CPU (soft.c) --------------------------------- */


static int SDLCALL early_thread(void *arg) {
    (void)arg;
    gpu.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;   /* what a window has on Windows. The copy to another format converts */
    early.ok = init_device() && init_rest();
    SDL_SetAtomicInt(&early.done, 1);
    early.platform.wake(NULL);
    return 0;
}

static void *init_early(const BarePlatform *platform) {
#ifdef _WIN32
    const char *soft = SDL_getenv("BARE_SOFT");
    memset(&early, 0, sizeof early);
    early.never = soft && !SDL_strcmp(soft, "only");
    const char *capture = cpu.want ? SDL_getenv("BARE_CAPTURE") : NULL;
    if (capture) gpu.capture_path = SDL_strdup(capture);
    early.platform = *platform;
    early.target = new_target(platform);
    early.soft = early.target ? bare__soft_new() : NULL;
    if (early.soft && early.never) return early.target;
    if (early.soft && cpu.want) { bare__soft_rest(early.soft, true); return early.target; }
    if (early.soft) early.thread = SDL_CreateThread(early_thread, "bare gpu", NULL);
    if (early.thread) return early.target;
    bare__soft_free(early.soft);
    early.soft = NULL;
    if (early.target) remove_window(early.target);
#endif
    return init(platform);
}

static bool pending(void) { return early.soft && !early.never && SDL_GetAtomicInt(&early.done); }

static void run_ops(SDL_GPUCommandBuffer *cmd, const BareDrawList *list);
static void apply_uploads(SDL_GPUCopyPass *copy, const BareDrawList *list);

/* From the CPU to the GPU: the window, and all resources of the frames so far. Waits when the device is not ready. */
static void early_change(void) {
    SDL_WaitThread(early.thread, NULL);
    early.thread = NULL;
    bool ok = early.ok && claim(early.target);
    SDL_GPUCommandBuffer *cmd = ok ? SDL_AcquireGPUCommandBuffer(gpu.device) : NULL;
    if (!cmd) {
        SDL_Log("bare: no GPU; the window stays on the CPU, without canvases");
        early.never = true;
        bare__soft_forget(early.soft);
        return;
    }
    BareDrawList all = bare__soft_replay(early.soft);
    run_ops(cmd, &all);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    apply_uploads(copy, &all);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    bare__soft_free(early.soft);
    early.soft = NULL;
    early.pixels = NULL;
    early.target = NULL;
    cpu.used = SDL_GetTicksNS();
}

static void early_render(const BareDrawList *list, bool show) {
    Uint64 now = SDL_GetTicksNS(), frame = 16000000;
    const SDL_DisplayMode *mode = resting() && early.target ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(early.target->window)) : NULL;
    if (mode && mode->refresh_rate > 60) frame = (Uint64)(1e9f / mode->refresh_rate);
    if (early.shown && now - early.shown < frame) SDL_DelayNS(frame - (now - early.shown));   /* no vsync here */
    early.shown = SDL_GetTicksNS();
    early.pixels = bare__soft_frame(early.soft, list);
    early.w = list->width, early.h = list->height;
    if (!early.pixels) return;
    if (show) early.platform.show_picture(early.platform.self, early.pixels, early.w, early.h, early.w * 4, true);
    const char *capture = early.never || cpu.want ? SDL_getenv("BARE_CAPTURE") : NULL;
    SDL_Surface *s = capture && *capture ? SDL_CreateSurfaceFrom(early.w, early.h, SDL_PIXELFORMAT_BGRX32, (void *)early.pixels, early.w * 4) : NULL;
    if (s) SDL_SaveBMP(s, capture);
    SDL_DestroySurface(s);
    if (early.never) {
        bare__soft_forget(early.soft);
        for (int i = 0; i < list->op_count; i++)
            if (list->ops[i].kind == BARE_GPU_READ) list->ops[i].as.read.done(list->ops[i].as.read.user, &(BarePixels){ 0 });
    }
}

static void destroy_shader(Uint32 id);

/* All that belongs to the device, and the device. The windows stay in the list. */
static void close_device(void) {
    SDL_WaitForGPUIdle(gpu.device);
    for (Uint32 i = 0; i < gpu.texture_cap; i++) {
        if (gpu.textures[i].tex) SDL_ReleaseGPUTexture(gpu.device, gpu.textures[i].tex);
    }
    SDL_free(gpu.textures);
    for (Uint32 i = 0; i < gpu.shader_cap; i++) destroy_shader(i);
    SDL_free(gpu.shaders);
    for (Uint32 i = 0; i < gpu.buffer_cap; i++)
        if (gpu.buffers[i].buf) SDL_ReleaseGPUBuffer(gpu.device, gpu.buffers[i].buf);
    SDL_free(gpu.buffers);
    for (int k = 1; k < 4; k++) SDL_ReleaseGPUSampler(gpu.device, gpu.samplers[k]);
    for (int k = 0; k < 2; k++) SDL_ReleaseGPUSampler(gpu.device, gpu.mip_samplers[k]);
    for (int k = 0; k < 4; k++)
        if (gpu.pass_vs[k / 2][k % 2]) SDL_ReleaseGPUShader(gpu.device, gpu.pass_vs[k / 2][k % 2]);
    SDL_free(gpu.instances);
    SDL_free(gpu.batches);
    SDL_free(gpu.glass);
    for (GpuTarget *t = gpu.targets; t; t = t->next) release_target(t);
    if (gpu.capture_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.capture_xfer);
    if (gpu.instance_buf) SDL_ReleaseGPUBuffer(gpu.device, gpu.instance_buf);
    if (gpu.instance_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.instance_xfer);
    if (gpu.upload_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.upload_xfer);
    if (gpu.image_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.image_xfer);
    if (gpu.draw_buf) SDL_ReleaseGPUBuffer(gpu.device, gpu.draw_buf);
    if (gpu.draw_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.draw_xfer);
    SDL_free(gpu.draw_offsets);
    SDL_free(gpu.reads);
    SDL_ReleaseGPUTexture(gpu.device, gpu.white);
    SDL_ReleaseGPUSampler(gpu.device, gpu.sampler);
    SDL_ReleaseGPUSampler(gpu.device, gpu.mip_sampler);
    SDL_ReleaseGPUGraphicsPipeline(gpu.device, gpu.pipeline);
    SDL_ReleaseGPUGraphicsPipeline(gpu.device, gpu.glass_pipeline);
    SDL_DestroyGPUDevice(gpu.device);
    GpuTarget *windows = gpu.targets, *captured = gpu.capture_target;
    const char *path = gpu.capture_path;
    memset(&gpu, 0, sizeof gpu);
    gpu.targets = windows, gpu.capture_target = captured, gpu.capture_path = path;
}

static void shutdown_renderer(void *self) {
    (void)self;
    if (early.thread) SDL_WaitThread(early.thread, NULL);
    bare__soft_free(early.soft);
    memset(&early, 0, sizeof early);
    if (gpu.device) close_device();
    while (gpu.targets) remove_window(gpu.targets);
    memset(&gpu, 0, sizeof gpu);
    cpu.used = 0;
}

/* From the GPU to the CPU: the pictures, the letters and the shaders, then the device goes. A canvas keeps what it shows when it is
 * RGBA8. Other canvases are empty when the GPU comes back, and the next draw into them fills them. */
static bool to_cpu(void) {
    GpuTarget *t = gpu.targets;
    if (!t || t->next || t->layered || t->sink || t->desktop || !early.platform.show_picture || cpu.stuck) return false;
    for (Uint32 i = 0; i < gpu.buffer_cap; i++) if (gpu.buffers[i].buf) return false;
    Uint32 total = 0;
    for (Uint32 i = 0; i < gpu.texture_cap; i++) {
        const Texture *x = &gpu.textures[i];
        if (x->tex && (!x->image || x->desc.format == BARE_RGBA8)) total += (Uint32)x->w * (Uint32)x->h * 4 + 1024;
        if (total > 1u << 30) return false;
    }
    cpu.stuck = true;       /* until all of it worked */
    BareSoft *soft = bare__soft_new();
    SDL_GPUTransferBufferCreateInfo info = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = total ? total : 4 };
    SDL_GPUTransferBuffer *xfer = soft ? SDL_CreateGPUTransferBuffer(gpu.device, &info) : NULL;
    SDL_GPUCommandBuffer *cmd = xfer ? SDL_AcquireGPUCommandBuffer(gpu.device) : NULL;
    Uint32 *at = SDL_calloc(gpu.texture_cap ? gpu.texture_cap : 1, sizeof *at), next = 0;
    if (!cmd || !at) {
        if (cmd) SDL_CancelGPUCommandBuffer(cmd);
        if (xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, xfer);
        SDL_free(at);
        bare__soft_free(soft);
        return false;
    }
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    for (Uint32 i = 0; i < gpu.texture_cap; i++) {
        const Texture *x = &gpu.textures[i];
        if (!x->tex || (x->image && x->desc.format != BARE_RGBA8)) continue;
        SDL_GPUTextureRegion src = { .texture = x->tex, .w = (Uint32)x->w, .h = (Uint32)x->h, .d = 1 };
        SDL_GPUTextureTransferInfo dst = { .transfer_buffer = xfer, .offset = at[i] = next, .pixels_per_row = (Uint32)x->w, .rows_per_layer = (Uint32)x->h };
        SDL_DownloadFromGPUTexture(copy, &src, &dst);
        next = (next + (Uint32)x->w * (Uint32)x->h * (!x->image && x->format == BARE_TEX_R8 ? 1 : 4) + 511) & ~511u;
    }
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) SDL_WaitForGPUFences(gpu.device, true, &fence, 1), SDL_ReleaseGPUFence(gpu.device, fence);
    const Uint8 *all = fence ? SDL_MapGPUTransferBuffer(gpu.device, xfer, false) : NULL;
    bool ok = all != NULL;
    for (Uint32 i = 0; ok && i < gpu.texture_cap; i++) {
        const Texture *x = &gpu.textures[i];
        if (!x->tex) continue;
        int bpp = !x->image && x->format == BARE_TEX_R8 ? 1 : 4;
        size_t n = (size_t)x->w * (size_t)x->h * (size_t)bpp;
        void *px = x->image && x->desc.format != BARE_RGBA8 ? NULL : SDL_malloc(n);
        if (px) memcpy(px, all + at[i], n);
        ok = bare__soft_adopt(soft, i, x->image ? &x->desc : NULL, x->w, x->h, bpp, px);
    }
    for (Uint32 i = 0; ok && i < gpu.shader_cap; i++)
        if (gpu.shaders[i].code) ok = bare__soft_adopt_shader(soft, i, gpu.shaders[i].code);
    if (all) SDL_UnmapGPUTransferBuffer(gpu.device, xfer);
    SDL_ReleaseGPUTransferBuffer(gpu.device, xfer);
    SDL_free(at);
    if (!ok) { bare__soft_free(soft); return false; }
    bare__soft_rest(soft, true);
    close_device();
    early.soft = soft;
    early.target = t;
    early.never = false;
    early.thread = NULL;
    early.pixels = NULL;
    SDL_SetAtomicInt(&early.done, 0);
    cpu.stuck = false;
    if (early.platform.picture_pane) early.platform.picture_pane(early.platform.self, true), early.pane = t;
    return true;
}

void bare__sdl3gpu_cpu(bool on) {
#ifdef _WIN32
    if (on && !cpu.want) cpu.used = 0, cpu.stuck = false;
    cpu.want = on;
#else
    (void)on;
#endif
}
bool bare__sdl3gpu_cpu_wanted(void) { return cpu.want; }

/* The seconds until the GPU can go. 0: the next frame does it. Below 0: there is nothing to do. */
static double rests_in(void) {
    if (early.soft) return !cpu.want && resting() ? 0 : -1;
    if (!cpu.want || !gpu.device || cpu.stuck) return -1;
    Uint64 now = SDL_GetTicksNS(), end = cpu.used ? cpu.used + REST_NS : 0;
    return now >= end ? 0 : (double)(end - now) / 1e9;
}

/* ---- building instances and batches ------------------------------------- */

static bool grow(void **items, Uint32 *cap, Uint32 need, size_t size) {
    if (need <= *cap) return true;
    Uint32 n = *cap ? *cap : 256;
    while (n < need) {
        if (n > UINT32_MAX / 2) { n = need; break; }
        n *= 2;
    }
    if (size && (size_t)n > SIZE_MAX / size) return false;
    void *p = SDL_realloc(*items, (size_t)n * size);
    if (!p) return false;
    /* New slots must read as empty: textures and shaders are looked up by id. */
    memset((char *)p + (size_t)*cap * size, 0, (size_t)(n - *cap) * size);
    *items = p;
    *cap = n;
    return true;
}

static void set4(float *dst, float a, float b, float c, float d) { dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d; }
static void color4(float *dst, BareColorF c) { set4(dst, c.r, c.g, c.b, c.a); }

static Instance *add_instance(Uint32 texture, const SDL_Rect *scissor) {
    if (!grow((void **)&gpu.instances, &gpu.instances_alloc, gpu.instance_count + 1, sizeof(Instance))) return NULL;
    Batch *b = gpu.batch_count ? &gpu.batches[gpu.batch_count - 1] : NULL;
    bool joinable = b && b->glass < 0 && memcmp(&b->scissor, scissor, sizeof *scissor) == 0;
    /* Untextured boxes (texture 0) join any batch with the same scissor. */
    if (joinable && texture == 0) {
        b->count++;
    } else if (joinable && (b->texture == texture || b->texture == 0)) {
        b->texture = texture;
        b->count++;
    } else {
        if (!grow((void **)&gpu.batches, &gpu.batches_alloc, gpu.batch_count + 1, sizeof(Batch))) return NULL;
        b = &gpu.batches[gpu.batch_count++];
        b->first = gpu.instance_count;
        b->count = 1;
        b->texture = texture;
        b->glass = -1;
        b->scissor = *scissor;
    }
    Instance *in = &gpu.instances[gpu.instance_count++];
    memset(in, 0, sizeof *in);
    return in;
}

static void add_glass(const BareGlassCmd *g, const SDL_Rect *scissor, const BareDrawList *list) {
    if (g->count <= 0) return;
    if (!grow((void **)&gpu.glass, &gpu.glass_alloc, gpu.glass_count + 1, sizeof(GlassDraw))) return;
    if (!grow((void **)&gpu.batches, &gpu.batches_alloc, gpu.batch_count + 1, sizeof(Batch))) return;
    GlassDraw *d = &gpu.glass[gpu.glass_count];
    memset(d, 0, sizeof *d);

    /* The quad covers every shape, the merge bulge and the shadow. */
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    int n = SDL_min(g->count, 8);
    for (int i = 0; i < n; i++) {
        BareRect r = g->shapes[i].rect;
        x0 = SDL_min(x0, r.x);
        y0 = SDL_min(y0, r.y);
        x1 = SDL_max(x1, r.x + r.w);
        y1 = SDL_max(y1, r.y + r.h);
        set4(d->frag.shapes[i], r.x, r.y, r.w, r.h);
        d->frag.radii[i] = g->shapes[i].radius;
    }
    float margin = 2.0f + g->merge * 0.5f;
    if (g->shadow_color.a > 0) {
        margin += g->shadow[3] + g->shadow[2] * 1.5f + SDL_max(SDL_fabsf(g->shadow[0]), SDL_fabsf(g->shadow[1]));
    }
    set4(d->vert.viewport, (float)list->width, (float)list->height, 0, 0);
    set4(d->vert.bounds, x0 - margin, y0 - margin, x1 - x0 + 2 * margin, y1 - y0 + 2 * margin);
    set4(d->frag.p0, (float)n, g->merge, g->depth, g->refraction);
    set4(d->frag.p1, g->blur, g->dispersion, g->shine, g->opacity);
    color4(d->frag.tint, g->tint);
    set4(d->frag.shadow, g->shadow[0], g->shadow[1], g->shadow[2], g->shadow[3]);
    color4(d->frag.shadow_color, g->shadow_color);
    set4(d->frag.target, (float)list->width, (float)list->height, 0, 0);
    set4(d->frag.p2, g->amount, g->zoom > 0 ? g->zoom : 1.0f, g->light, g->fade);
    set4(d->frag.p3, g->level, g->slosh, g->ripple, 0);
    color4(d->frag.liquid, g->liquid);

    Batch *b = &gpu.batches[gpu.batch_count++];
    b->first = b->count = 0;
    b->texture = 0;
    b->glass = (int)gpu.glass_count++;
    b->scissor = *scissor;
}

static SDL_Rect clip_rect(BareRect r, int w, int h) {
    int x0 = SDL_max((int)r.x, 0), y0 = SDL_max((int)r.y, 0);
    int x1 = SDL_min((int)(r.x + r.w), w), y1 = SDL_min((int)(r.y + r.h), h);
    SDL_Rect s = { x0, y0, SDL_max(x1 - x0, 0), SDL_max(y1 - y0, 0) };
    return s;
}

static void build(const BareDrawList *list) {
    gpu.instance_count = 0;
    gpu.batch_count = 0;
    gpu.glass_count = 0;
    SDL_Rect clips[MAX_CLIP_DEPTH];
    int depth = 0;
    clips[0] = (SDL_Rect){ 0, 0, list->width, list->height };

    for (int i = 0; i < list->cmd_count; i++) {
        const BareDrawCmd *c = &list->cmds[i];
        switch (c->kind) {
        case BARE_CMD_RECT: {
            const BareRectCmd *r = &c->as.rect;
            Instance *in = add_instance(0, &clips[depth]);
            if (!in) return;
            set4(in->rect, r->rect.x, r->rect.y, r->rect.w, r->rect.h);
            set4(in->radii, r->radius[0], r->radius[1], r->radius[2], r->radius[3]);
            color4(in->fill, r->fill);
            color4(in->border_color, r->border_color);
            color4(in->shadow_color, r->shadow_color);
            set4(in->shadow, r->shadow[0], r->shadow[1], r->shadow[2], r->shadow[3]);
            set4(in->params, r->border, 0, 0, 0);
            break;
        }
        case BARE_CMD_TEXT: {
            const BareTextCmd *t = &c->as.text;
            for (int g = 0; g < t->count; g++) {
                const BareGlyph *gl = &t->glyphs[g];
                Instance *in = add_instance(t->atlas, &clips[depth]);
                if (!in) return;
                set4(in->rect, gl->dst.x, gl->dst.y, gl->dst.w, gl->dst.h);
                set4(in->uv, gl->uv.x, gl->uv.y, gl->uv.x + gl->uv.w, gl->uv.y + gl->uv.h);
                color4(in->fill, t->color);
                set4(in->params, 0, 1, t->blur, 0);
            }
            break;
        }
        case BARE_CMD_IMAGE: {
            const BareImageCmd *im = &c->as.image;
            Instance *in = add_instance(im->texture, &clips[depth]);
            if (!in) return;
            set4(in->rect, im->rect.x, im->rect.y, im->rect.w, im->rect.h);
            set4(in->radii, im->radius[0], im->radius[1], im->radius[2], im->radius[3]);
            set4(in->uv, im->uv.x, im->uv.y, im->uv.x + im->uv.w, im->uv.y + im->uv.h);
            color4(in->fill, im->tint);
            set4(in->params, 0, 2, 0, 0);
            break;
        }
        case BARE_CMD_GLASS:
            add_glass(&c->as.glass, &clips[depth], list);
            break;
        case BARE_CMD_CLIP_PUSH:
            if (depth + 1 < MAX_CLIP_DEPTH) {
                depth++;
                clips[depth] = clip_rect(c->as.clip.rect, list->width, list->height);
            }
            break;
        case BARE_CMD_CLIP_POP:
            if (depth > 0) depth--;
            break;
        }
    }
}

/* ---- per-frame GPU work ------------------------------------------------- */

static Texture *texture_slot(Uint32 id) {
    if (!grow((void **)&gpu.textures, &gpu.texture_cap, id + 1, sizeof(Texture))) return NULL;
    return &gpu.textures[id];
}

/* Creates, resizes, fills or frees textures as the core asked. */
static void apply_uploads(SDL_GPUCopyPass *copy, const BareDrawList *list) {
    Uint32 total = 0;
    for (int i = 0; i < list->upload_count; i++) {
        const BareTextureUpload *u = &list->uploads[i];
        if (!u->destroy) total += (Uint32)(u->w * u->h * (u->format == BARE_TEX_R8 ? 1 : 4));
    }
    if (total && !ensure_xfer(&gpu.upload_xfer, &gpu.upload_cap, total, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD)) return;
    Uint8 *base = total ? SDL_MapGPUTransferBuffer(gpu.device, gpu.upload_xfer, true) : NULL;
    Uint32 offset = 0;
    for (int i = 0; i < list->upload_count; i++) {
        const BareTextureUpload *u = &list->uploads[i];
        Texture *t = texture_slot(u->texture);
        if (!t) continue;
        if (u->destroy) {
            if (t->tex) SDL_ReleaseGPUTexture(gpu.device, t->tex);
            memset(t, 0, sizeof *t);
            continue;
        }
        if (!t->tex || t->w != u->width || t->h != u->height || t->format != u->format) {
            if (t->tex) SDL_ReleaseGPUTexture(gpu.device, t->tex);
            SDL_GPUTextureFormat f = u->format == BARE_TEX_R8 ? SDL_GPU_TEXTUREFORMAT_R8_UNORM
                                                              : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
            t->tex = make_texture(u->width, u->height, f, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
            t->w = u->width;
            t->h = u->height;
            t->format = u->format;
        }
        int bpp = u->format == BARE_TEX_R8 ? 1 : 4;
        Uint32 row = (Uint32)(u->w * bpp);
        if (!base || !t->tex || !u->pixels || row == 0) continue;
        for (int y = 0; y < u->h; y++) {
            memcpy(base + offset + (Uint32)y * row, (const Uint8 *)u->pixels + (size_t)y * (size_t)u->stride, row);
        }
        SDL_GPUTextureTransferInfo src = { .transfer_buffer = gpu.upload_xfer, .offset = offset,
                                           .pixels_per_row = (Uint32)u->w, .rows_per_layer = (Uint32)u->h };
        SDL_GPUTextureRegion dst = { .texture = t->tex, .x = (Uint32)u->x, .y = (Uint32)u->y,
                                     .w = (Uint32)u->w, .h = (Uint32)u->h, .d = 1 };
        offset += row * (Uint32)u->h;
        SDL_UploadToGPUTexture(copy, &src, &dst, false);
    }
    if (base) SDL_UnmapGPUTransferBuffer(gpu.device, gpu.upload_xfer);
}

static bool upload_instances(SDL_GPUCopyPass *copy) {
    if (!gpu.instance_count) return true;
    if (gpu.instance_count > gpu.instance_cap) {
        Uint32 cap = gpu.instance_cap ? gpu.instance_cap : 1024;
        while (cap < gpu.instance_count) cap *= 2;
        if (gpu.instance_buf) SDL_ReleaseGPUBuffer(gpu.device, gpu.instance_buf);
        if (gpu.instance_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.instance_xfer);
        SDL_GPUBufferCreateInfo bi = { .usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = cap * (Uint32)sizeof(Instance) };
        SDL_GPUTransferBufferCreateInfo ti = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bi.size };
        gpu.instance_buf = SDL_CreateGPUBuffer(gpu.device, &bi);
        gpu.instance_xfer = SDL_CreateGPUTransferBuffer(gpu.device, &ti);
        gpu.instance_cap = (gpu.instance_buf && gpu.instance_xfer) ? cap : 0;
        if (!gpu.instance_cap) return false;
    }
    Uint32 bytes = gpu.instance_count * (Uint32)sizeof(Instance);
    void *dst = SDL_MapGPUTransferBuffer(gpu.device, gpu.instance_xfer, true);
    if (!dst) return false;
    memcpy(dst, gpu.instances, bytes);
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.instance_xfer);
    SDL_GPUTransferBufferLocation src = { .transfer_buffer = gpu.instance_xfer, .offset = 0 };
    SDL_GPUBufferRegion region = { .buffer = gpu.instance_buf, .offset = 0, .size = bytes };
    SDL_UploadToGPUBuffer(copy, &src, &region, true);
    return true;
}

/* The backdrop is only needed by glass, and is retained until resize. */
static bool ensure_targets(Uint32 w, Uint32 h) {
    GpuTarget *t = gpu.t;
    if (t->under && (t->scene_w != w || t->scene_h != h || !t->desktop)) {
        SDL_ReleaseGPUTexture(gpu.device, t->under);
        t->under = NULL;
    }
    if (t->desktop && gpu.glass_count && !t->under)
        t->under = make_texture((int)w, (int)h, gpu.format,
                                SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    if (!gpu.t->scene || gpu.t->scene_w != w || gpu.t->scene_h != h) {
        if (gpu.t->scene) SDL_ReleaseGPUTexture(gpu.device, gpu.t->scene);
        if (gpu.t->backdrop) SDL_ReleaseGPUTexture(gpu.device, gpu.t->backdrop);
        gpu.t->backdrop = NULL;
        gpu.t->scene = make_texture((int)w, (int)h, gpu.format,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
        gpu.t->scene_w = w;
        gpu.t->scene_h = h;
    }
    if (gpu.glass_count && !gpu.t->backdrop) {
        Uint32 levels = 1;
        while ((SDL_max(w, h) >> levels) > 0) levels++;
        gpu.t->backdrop = make_texture((int)w, (int)h, gpu.format,
            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, levels);
    }
    bool ok = gpu.t->scene && (!gpu.glass_count || gpu.t->backdrop);
    if (!ok) SDL_Log("bare: offscreen targets failed: %s", SDL_GetError());
    return ok;
}

static void blit(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *from, SDL_GPUTexture *to, Uint32 w, Uint32 h) {
    SDL_GPUBlitInfo info;
    SDL_zero(info);
    info.source.texture = from;
    info.source.w = w;
    info.source.h = h;
    info.destination.texture = to;
    info.destination.w = w;
    info.destination.h = h;
    info.load_op = SDL_GPU_LOADOP_DONT_CARE;
    info.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd, &info);
}

/* Copies only the part of the scene a glass draw can sample: its quad, grown by
 * how far refraction, zoom and frost reach. The rest of the backdrop keeps the
 * previous snapshot, which this glass never reads. */
static void blit_region(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *from, const GlassDraw *g, Uint32 w, Uint32 h) {
    const float *b = g->vert.bounds;
    float reach = g->frag.p0[2] * 2.0f * SDL_max(g->frag.p0[3], 1.0f) + g->frag.p1[0] * 8.0f + 48.0f;
    float zoom = g->frag.p2[1] > 1.0f ? g->frag.p2[1] : 1.0f;
    reach += (zoom - 1.0f) * SDL_max(b[2], b[3]);
    int x0 = SDL_max((int)(b[0] - reach), 0), y0 = SDL_max((int)(b[1] - reach), 0);
    int x1 = SDL_min((int)(b[0] + b[2] + reach) + 1, (int)w), y1 = SDL_min((int)(b[1] + b[3] + reach) + 1, (int)h);
    if (x1 <= x0 || y1 <= y0) return;
    SDL_GPUBlitInfo info;
    SDL_zero(info);
    info.source.texture = from;
    info.source.x = info.destination.x = (Uint32)x0;
    info.source.y = info.destination.y = (Uint32)y0;
    info.source.w = info.destination.w = (Uint32)(x1 - x0);
    info.source.h = info.destination.h = (Uint32)(y1 - y0);
    info.destination.texture = gpu.t->backdrop;
    info.load_op = SDL_GPU_LOADOP_LOAD;
    info.filter = SDL_GPU_FILTER_NEAREST;
    SDL_BlitGPUTexture(cmd, &info);
}

static SDL_GPURenderPass *begin_scene_pass(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *into, bool clear, BareColorF c) {
    SDL_GPUColorTargetInfo ct;
    SDL_zero(ct);
    ct.texture = into;
    ct.clear_color = (SDL_FColor){ c.r, c.g, c.b, c.a };
    ct.load_op = clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    return SDL_BeginGPURenderPass(cmd, &ct, 1, NULL);
}

static void save_capture(Uint32 w, Uint32 h) {
    void *pixels = SDL_MapGPUTransferBuffer(gpu.device, gpu.capture_xfer, false);
    if (!pixels) return;
    bool bgra = gpu.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    if (gpu.capture_path && gpu.t == gpu.capture_target) {
        SDL_Surface *s = SDL_CreateSurfaceFrom((int)w, (int)h, bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32,
                                               pixels, (int)w * 4);
        if (s) {
            if (!SDL_SaveBMP(s, gpu.capture_path)) SDL_Log("bare: capture failed: %s", SDL_GetError());
            SDL_DestroySurface(s);
        }
    }
    if (gpu.t->sink) gpu.t->sink(gpu.t->sink_user, pixels, (int)w, (int)h, (int)w * 4, bgra);
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.capture_xfer);
}

static void read_frames(void *self, BareFrameSink sink, void *user) {
    GpuTarget *t = self;
    t->sink = sink;
    t->sink_user = user;
}

/* The scene texture still holds the last frame (it's blitted to the swap chain, not drawn into it). */
static void last_frame(void *self, BareFrameSink sink, void *user) {
    if (early.soft) {
        if (sink && early.pixels) sink(user, early.pixels, early.w, early.h, early.w * 4, true);
        return;
    }
    gpu.t = self;
    Uint32 w = gpu.t->scene_w, h = gpu.t->scene_h;
    if (!sink || !gpu.t->scene || !w || !h ||
        !ensure_xfer(&gpu.capture_xfer, &gpu.capture_cap, w * h * 4, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD))
        return;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(gpu.device);
    if (!cmd) return;
    SDL_GPUCopyPass *dl = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src = { .texture = gpu.t->scene, .w = w, .h = h, .d = 1 };
    SDL_GPUTextureTransferInfo dst = { .transfer_buffer = gpu.capture_xfer };
    SDL_DownloadFromGPUTexture(dl, &src, &dst);
    SDL_EndGPUCopyPass(dl);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence) return;
    SDL_WaitForGPUFences(gpu.device, true, &fence, 1);
    SDL_ReleaseGPUFence(gpu.device, fence);
    void *pixels = SDL_MapGPUTransferBuffer(gpu.device, gpu.capture_xfer, false);
    if (!pixels) return;
    sink(user, pixels, (int)w, (int)h, (int)w * 4, gpu.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM);
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.capture_xfer);
}

/* ---- images, canvases, shaders and passes -------------------------------- */

/* The first format the device can sample (and render to, for canvases);
 * narrower float formats fall back to wider ones, as WebGL apps do. */
static bool is_depth_format(SDL_GPUTextureFormat f) {
    return f == SDL_GPU_TEXTUREFORMAT_D32_FLOAT || f == SDL_GPU_TEXTUREFORMAT_D24_UNORM ||
           f == SDL_GPU_TEXTUREFORMAT_D16_UNORM;
}

/* Depth canvases: the most precise depth format, one that can be sampled if
 * there is one (later passes read it: soft particles, fog by distance). */
static SDL_GPUTextureFormat depth_format(SDL_GPUTextureUsageFlags *usage) {
    static const SDL_GPUTextureFormat list[] = { SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREFORMAT_D24_UNORM,
                                                 SDL_GPU_TEXTUREFORMAT_D16_UNORM };
    for (int sampled = 1; sampled >= 0; sampled--) {
        *usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | (sampled ? SDL_GPU_TEXTUREUSAGE_SAMPLER : 0);
        for (int i = 0; i < 3; i++)
            if (SDL_GPUTextureSupportsFormat(gpu.device, list[i], SDL_GPU_TEXTURETYPE_2D, *usage)) return list[i];
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

static SDL_GPUTextureFormat image_format(BareFormat f, bool renderable, bool storage) {
    static const SDL_GPUTextureFormat floats[] = { SDL_GPU_TEXTUREFORMAT_R16_FLOAT, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT,
                                                   SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT };
    static const SDL_GPUTextureFormat rgba8[] = { SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM };
    static const SDL_GPUTextureFormat rgba32f[] = { SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT,
                                                    SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT };
    const SDL_GPUTextureFormat *list = rgba8;
    int n = 1;
    switch (f) {
    case BARE_R16F: list = floats; n = 3; break;
    case BARE_RG16F: list = floats + 1; n = 2; break;
    case BARE_RGBA16F: list = floats + 2; n = 1; break;
    case BARE_RGBA32F: list = rgba32f; n = 2; break;
    default: break;
    }
    SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (renderable ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0) |
                                     (storage ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE : 0);
    for (int i = 0; i < n; i++)
        if (SDL_GPUTextureSupportsFormat(gpu.device, list[i], SDL_GPU_TEXTURETYPE_2D, usage)) return list[i];
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

static void create_image(SDL_GPUCommandBuffer *cmd, const BareGpuImage *im) {
    Texture *t = texture_slot(im->id);
    if (!t) return;
    if (t->tex) SDL_ReleaseGPUTexture(gpu.device, t->tex);
    memset(t, 0, sizeof *t);
    bool depth = im->format == BARE_DEPTH;
    SDL_GPUTextureUsageFlags usage = SDL_GPU_TEXTUREUSAGE_SAMPLER |
                                     (im->renderable ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0) |
                                     (im->storage && !depth ? SDL_GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE : 0);
    SDL_GPUTextureFormat f = depth ? depth_format(&usage) : image_format(im->format, im->renderable, im->storage);
    if (f == SDL_GPU_TEXTUREFORMAT_INVALID) {
        SDL_Log("bare: no supported texture format for image %u (format %d)", (unsigned)im->id, (int)im->format);
        return;
    }
    Uint32 levels = 1;
    if (im->mipmaps && !depth)
        while ((im->width >> levels) > 0 || (im->height >> levels) > 0) levels++;
    if (!depth && !im->renderable && (im->srgb || levels > 1)) {   /* bare_texture; mips are made by drawing */
        SDL_GPUTextureFormat want = im->srgb ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        SDL_GPUTextureUsageFlags u = SDL_GPU_TEXTUREUSAGE_SAMPLER | (levels > 1 ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0);
        if (SDL_GPUTextureSupportsFormat(gpu.device, want, SDL_GPU_TEXTURETYPE_2D, u)) f = want, usage = u;
        else levels = 1;
    }
    t->tex = make_texture(im->width, im->height, f, usage, levels);
    if (!t->tex) {
        SDL_Log("bare: creating a %dx%d image failed: %s", im->width, im->height, SDL_GetError());
        return;
    }
    t->image = true;
    t->desc = *im;
    t->desc.pixels = NULL;
    t->w = im->width;
    t->h = im->height;
    t->gpu_format = f;
    /* depth is sampled nearest: not every device filters depth formats */
    t->sampler = gpu.samplers[(im->nearest || depth ? 2 : 0) + (im->repeat ? 1 : 0)];
    t->levels = levels;
    if (levels > 1 && !im->nearest) t->sampler = gpu.mip_samplers[im->repeat ? 1 : 0];
    if (depth) {   /* depth starts far */
        SDL_GPUDepthStencilTargetInfo dt;
        SDL_zero(dt);
        dt.texture = t->tex;
        dt.clear_depth = 1.0f;
        dt.load_op = SDL_GPU_LOADOP_CLEAR;
        dt.store_op = SDL_GPU_STOREOP_STORE;
        dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, NULL, 0, &dt));
    } else if (im->renderable) {   /* canvases start transparent black, not with leftover memory */
        SDL_GPUColorTargetInfo ct;
        SDL_zero(ct);
        ct.texture = t->tex;
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(cmd, &ct, 1, NULL));
        if (levels > 1) SDL_GenerateMipmapsForGPUTexture(cmd, t->tex);
    }
}

static Uint32 image_bytes(const BareGpuImage *im) { return (Uint32)im->width * (Uint32)im->height * 4; }

/* Every image upload of the frame goes through one transfer buffer, filled
 * once: mapping a buffer per upload makes SDL keep a new copy for each while
 * the GPU still reads the last, and a burst of pictures would leave dozens of
 * picture-sized buffers behind. One that grew past STAGE_KEEP for a burst is
 * let go once the frame's copies are recorded. */
#define STAGE_KEEP (4u << 20)

static bool stage_images(const BareDrawList *list) {
    Uint32 total = 0;
    for (int i = 0; i < list->op_count; i++)
        if (list->ops[i].kind == BARE_GPU_IMAGE_UPLOAD && list->ops[i].as.image.pixels)
            total += image_bytes(&list->ops[i].as.image);
    if (!total) return false;
    if (!ensure_xfer(&gpu.image_xfer, &gpu.image_cap, total, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD)) return false;
    Uint8 *dst = SDL_MapGPUTransferBuffer(gpu.device, gpu.image_xfer, true);
    if (!dst) return false;
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuImage *im = &list->ops[i].as.image;
        if (list->ops[i].kind != BARE_GPU_IMAGE_UPLOAD || !im->pixels) continue;
        memcpy(dst, im->pixels, image_bytes(im));
        dst += image_bytes(im);
    }
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.image_xfer);
    return true;
}

static void upload_image(SDL_GPUCommandBuffer *cmd, const BareGpuImage *im, Uint32 offset) {
    if (im->id >= gpu.texture_cap || !gpu.textures[im->id].tex) return;
    Texture *t = &gpu.textures[im->id];
    if (t->w != im->width || t->h != im->height) return;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src = { .transfer_buffer = gpu.image_xfer, .offset = offset };
    SDL_GPUTextureRegion region = { .texture = t->tex, .w = (Uint32)t->w, .h = (Uint32)t->h, .d = 1 };
    SDL_UploadToGPUTexture(copy, &src, &region, false);
    SDL_EndGPUCopyPass(copy);
    if (t->levels > 1) SDL_GenerateMipmapsForGPUTexture(cmd, t->tex);
}

static UserShader *shader_slot(Uint32 id) {
    if (!grow((void **)&gpu.shaders, &gpu.shader_cap, id + 1, sizeof(UserShader))) return NULL;
    return &gpu.shaders[id];
}

static void destroy_shader(Uint32 id) {
    if (id >= gpu.shader_cap) return;
    UserShader *u = &gpu.shaders[id];
    for (int k = 0; k < u->pipe_count; k++) SDL_ReleaseGPUGraphicsPipeline(gpu.device, u->pipes[k].pipeline);
    if (u->cs) SDL_ReleaseGPUComputePipeline(gpu.device, u->cs);
    if (u->fs) SDL_ReleaseGPUShader(gpu.device, u->fs);
    for (int k = 0; k < 2; k++)
        if (u->vs[k]) SDL_ReleaseGPUShader(gpu.device, u->vs[k]);
    memset(u, 0, sizeof *u);
}

static void create_compute(UserShader *u, const BareShaderCode *c);

static void create_shader(const BareGpuShader *sh) {
    if (!shader_slot(sh->id)) return;
    destroy_shader(sh->id);
    const BareShaderCode *c = sh->code;
    UserShader *u = &gpu.shaders[sh->id];
    u->code = c;
    if (c->compute) {
        create_compute(u, c);
        return;
    }
    bool program = c->vert_spirv[0] || c->vert_dxil[0] || c->vert_msl[0];
    /* Both halves from DXBC or neither: D3D12 can't link one with the other. */
    bool dxbc = c->dxbc && (!program || (c->vert_dxbc[0] && c->vert_dxbc[1]));
    ShaderCode code = { c->spirv, c->dxil, c->msl, c->spirv_size, c->dxil_size, c->msl_size,
                        (Uint32)c->uniform_buffers, (Uint32)c->samplers, dxbc ? c->dxbc : NULL,
                        dxbc ? c->dxbc_size : 0 };
    u->fs = make_shader_ex(SDL_GPU_SHADERSTAGE_FRAGMENT, code, &u->dxbc);
    u->no_uv = c->no_uv != 0;
    u->vert_samplers = program ? c->vert_samplers : 0;
    for (int k = 0; program && u->fs && k < 2; k++) {
        ShaderCode v = { c->vert_spirv[k], c->vert_dxil[k], c->vert_msl[k], c->vert_spirv_size[k],
                         c->vert_dxil_size[k], c->vert_msl_size[k], (Uint32)c->vert_uniform_buffers,
                         (Uint32)c->vert_samplers,
                         u->dxbc ? c->vert_dxbc[k] : NULL, u->dxbc ? c->vert_dxbc_size[k] : 0 };
        u->vs[k] = make_shader(SDL_GPU_SHADERSTAGE_VERTEX, v);
        if (!u->vs[k]) {   /* a program without its vertex half can't draw */
            SDL_ReleaseGPUShader(gpu.device, u->fs);
            u->fs = NULL;
        }
    }
}

static SDL_GPUCompareOp compare_op(BareDepthTest t) {
    switch (t) {
    case BARE_DEPTH_LESS_EQUAL: return SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
    case BARE_DEPTH_GREATER: return SDL_GPU_COMPAREOP_GREATER;
    case BARE_DEPTH_GREATER_EQUAL: return SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    case BARE_DEPTH_EQUAL: return SDL_GPU_COMPAREOP_EQUAL;
    case BARE_DEPTH_ALWAYS: return SDL_GPU_COMPAREOP_ALWAYS;
    default: return SDL_GPU_COMPAREOP_LESS;
    }
}

static SDL_GPUGraphicsPipeline *pass_pipeline(UserShader *u, const SDL_GPUTextureFormat *formats, int n,
                                              SDL_GPUTextureFormat zformat, const BareGpuPass *op, bool draw) {
    BareBlend blend = op->blend;
    int vsize = draw ? op->vertex_size : 0, isize = draw ? op->instance_size : 0;
    bool strip = draw && op->strip, flip = draw && op->flip;
    bool zon = zformat != SDL_GPU_TEXTUREFORMAT_INVALID;
    bool zwrite = zon && op->depth_write;
    BareDepthTest ztest = zon ? op->depth_test : BARE_DEPTH_LESS;
    for (int k = 0; k < u->pipe_count; k++) {
        const PassPipeline *pp = &u->pipes[k];
        if (pp->targets == n && pp->blend == blend && pp->vertex_size == vsize && pp->instance_size == isize &&
            pp->strip == strip && pp->flip == flip && pp->depth_format == zformat && pp->depth_test == ztest &&
            pp->depth_write == zwrite && !memcmp(pp->formats, formats, (size_t)n * sizeof *formats))
            return pp->pipeline;
    }
    if (u->pipe_count == MAX_PASS_PIPELINES) {
        SDL_Log("bare: canvas shader exceeded %d pipeline variants", MAX_PASS_PIPELINES);
        return NULL;
    }

    SDL_GPUColorTargetDescription targets[BARE_MAX_TARGETS];
    SDL_zero(targets);
    SDL_GPUColorTargetDescription target;
    SDL_zero(target);
    if (blend != BARE_BLEND_NONE) {
        SDL_GPUBlendFactor dst = blend == BARE_BLEND_ADD ? SDL_GPU_BLENDFACTOR_ONE
                                                         : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        SDL_GPUBlendFactor src = blend == BARE_BLEND_ALPHA ? SDL_GPU_BLENDFACTOR_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.enable_blend = true;
        target.blend_state.src_color_blendfactor = src;
        target.blend_state.dst_color_blendfactor = dst;
        target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        /* ALPHA: the alpha channel adds coverage (ONE, 1 - a), so an opaque target stays opaque */
        target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        target.blend_state.dst_alpha_blendfactor = dst;
        target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    SDL_GPUGraphicsPipelineCreateInfo info;
    SDL_zero(info);
    info.vertex_shader = draw ? u->vs[flip] : gpu.pass_vs[u->no_uv][u->dxbc];
    info.fragment_shader = u->fs;
    info.primitive_type = strip ? SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    /* A draw's attributes: vec4 slots, the vertex's (buffer 0) then the instance's (the next buffer). */
    SDL_GPUVertexBufferDescription bufs[2];
    SDL_GPUVertexAttribute attrs[32];
    Uint32 nb = 0, na = 0;
    SDL_zero(bufs);
    SDL_zero(attrs);
    for (int k = 0; k < 2; k++) {
        int size = k == 0 ? vsize : isize;
        if (size <= 0) continue;
        bufs[nb] = (SDL_GPUVertexBufferDescription){
            .slot = nb, .pitch = (Uint32)size,
            .input_rate = k == 0 ? SDL_GPU_VERTEXINPUTRATE_VERTEX : SDL_GPU_VERTEXINPUTRATE_INSTANCE };
        for (int a = 0; a < size / 16 && na < 32; a++, na++)
            attrs[na] = (SDL_GPUVertexAttribute){ .location = na, .buffer_slot = nb,
                                                  .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, .offset = (Uint32)a * 16 };
        nb++;
    }
    info.vertex_input_state.vertex_buffer_descriptions = bufs;
    info.vertex_input_state.num_vertex_buffers = nb;
    info.vertex_input_state.vertex_attributes = attrs;
    info.vertex_input_state.num_vertex_attributes = na;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    for (int i = 0; i < n; i++) {
        targets[i] = target;
        targets[i].format = formats[i];
    }
    info.target_info.color_target_descriptions = targets;
    info.target_info.num_color_targets = (Uint32)n;
    if (zon) {
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = zformat;
        info.depth_stencil_state.enable_depth_test = true;
        info.depth_stencil_state.enable_depth_write = zwrite;
        info.depth_stencil_state.compare_op = compare_op(ztest);
    }
    SDL_GPUGraphicsPipeline *p = SDL_CreateGPUGraphicsPipeline(gpu.device, &info);
    if (!p) {
        SDL_Log("bare: canvas pass pipeline failed: %s", SDL_GetError());
        return NULL;
    }
    PassPipeline *pp = &u->pipes[u->pipe_count++];
    memset(pp, 0, sizeof *pp);
    memcpy(pp->formats, formats, (size_t)n * sizeof *formats);
    pp->targets = n;
    pp->blend = blend;
    pp->vertex_size = vsize, pp->instance_size = isize;
    pp->strip = strip, pp->flip = flip;
    pp->depth_format = zformat, pp->depth_test = ztest, pp->depth_write = zwrite;
    pp->pipeline = p;
    return p;
}

/* A draw's vertex and instance data: every draw of the frame in one buffer,
 * copied over once before the first pass. Offsets go in draw order. */
static Uint32 draw_bytes(const BareGpuPass *p, int which) {
    Uint32 n = which == 0 ? (p->vertices ? (Uint32)p->vertex_size * (Uint32)p->vertex_count : 0)
                          : (p->instances ? (Uint32)p->instance_size * (Uint32)p->instance_count : 0);
    return (n + 15) & ~15u;
}

static bool stage_draws(SDL_GPUCommandBuffer *cmd, const BareDrawList *list) {
    Uint32 total = 0, draws = 0;
    for (int i = 0; i < list->op_count; i++) {
        if (list->ops[i].kind != BARE_GPU_DRAW) continue;
        total += draw_bytes(&list->ops[i].as.pass, 0) + draw_bytes(&list->ops[i].as.pass, 1);
        draws++;
    }
    if (!total) return true;
    if (!grow((void **)&gpu.draw_offsets, &gpu.draw_offset_cap, draws * 2, sizeof *gpu.draw_offsets)) return false;
    if (total > gpu.draw_cap) {
        Uint32 cap = gpu.draw_cap ? gpu.draw_cap : 64 * 1024;
        while (cap < total) cap *= 2;
        if (gpu.draw_buf) SDL_ReleaseGPUBuffer(gpu.device, gpu.draw_buf);
        if (gpu.draw_xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.draw_xfer);
        SDL_GPUBufferCreateInfo bi = { .usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = cap };
        SDL_GPUTransferBufferCreateInfo ti = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = cap };
        gpu.draw_buf = SDL_CreateGPUBuffer(gpu.device, &bi);
        gpu.draw_xfer = SDL_CreateGPUTransferBuffer(gpu.device, &ti);
        gpu.draw_cap = gpu.draw_buf && gpu.draw_xfer ? cap : 0;
        if (!gpu.draw_cap) return false;
    }
    Uint8 *dst = SDL_MapGPUTransferBuffer(gpu.device, gpu.draw_xfer, true);
    if (!dst) return false;
    Uint32 at = 0, d = 0;
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuPass *p = &list->ops[i].as.pass;
        if (list->ops[i].kind != BARE_GPU_DRAW) continue;
        for (int k = 0; k < 2; k++) {
            const void *src = k == 0 ? p->vertices : p->instances;
            Uint32 n = draw_bytes(p, k);
            gpu.draw_offsets[d * 2 + (Uint32)k] = at;
            if (src && n) memcpy(dst + at, src, k == 0 ? (size_t)p->vertex_size * (size_t)p->vertex_count
                                                       : (size_t)p->instance_size * (size_t)p->instance_count);
            at += n;
        }
        d++;
    }
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.draw_xfer);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation src = { .transfer_buffer = gpu.draw_xfer, .offset = 0 };
    SDL_GPUBufferRegion region = { .buffer = gpu.draw_buf, .offset = 0, .size = total };
    SDL_UploadToGPUBuffer(copy, &src, &region, true);
    SDL_EndGPUCopyPass(copy);
    return true;
}

/* A pass (one triangle over the target) or a draw (`draw` >= 0: the frame's
 * draw number, for its data's place in draw_buf). */
/* Canvases with .mipmaps get their chain rebuilt after each pass or draw into them. */
static void update_mips(SDL_GPUCommandBuffer *cmd, Texture *const *t, int nt) {
    for (int i = 0; i < nt; i++)
        if (t[i]->levels > 1) SDL_GenerateMipmapsForGPUTexture(cmd, t[i]->tex);
}

static void run_pass(SDL_GPUCommandBuffer *cmd, const BareGpuPass *p, int draw) {
    if (p->shader >= gpu.shader_cap || !gpu.shaders[p->shader].fs) return;
    if (draw >= 0 && !gpu.shaders[p->shader].vs[0]) return;
    /* The target, then the extra targets in order (the core checked them). */
    Texture *t[BARE_MAX_TARGETS];
    SDL_GPUTextureFormat formats[BARE_MAX_TARGETS];
    int nt = 0;
    for (int i = 0; i < BARE_MAX_TARGETS; i++) {
        Uint32 id = i == 0 ? p->target : p->extra_targets[i - 1];
        if (i > 0 && !id) continue;
        if (id >= gpu.texture_cap || !gpu.textures[id].tex) return;
        t[nt] = &gpu.textures[id];
        formats[nt++] = gpu.textures[id].gpu_format;
    }
    /* A depth canvas (the core checked its size and format). */
    Texture *z = NULL;
    if (draw >= 0 && p->depth) {
        if (p->depth >= gpu.texture_cap || !gpu.textures[p->depth].tex ||
            !is_depth_format(gpu.textures[p->depth].gpu_format)) return;
        z = &gpu.textures[p->depth];
    }
    SDL_GPUGraphicsPipeline *pipeline = pass_pipeline(&gpu.shaders[p->shader], formats, nt,
                                                      z ? z->gpu_format : SDL_GPU_TEXTUREFORMAT_INVALID, p, draw >= 0);
    if (!pipeline) return;

    SDL_GPUTextureSamplerBinding inputs[BARE_MAX_INPUTS];
    int n = SDL_min(p->input_count, BARE_MAX_INPUTS);
    int nv = draw >= 0 ? SDL_min(gpu.shaders[p->shader].vert_samplers, BARE_MAX_INPUTS) : 0;
    for (int i = 0; i < SDL_max(n, nv); i++) {
        Uint32 id = p->inputs[i];
        bool ok = id && id < gpu.texture_cap && gpu.textures[id].tex;
        inputs[i].texture = ok ? gpu.textures[id].tex : gpu.white;
        inputs[i].sampler = ok && gpu.textures[id].sampler ? gpu.textures[id].sampler : gpu.sampler;
    }

    SDL_GPUColorTargetInfo ct[BARE_MAX_TARGETS];
    SDL_zero(ct);
    for (int i = 0; i < nt; i++) {
        ct[i].texture = t[i]->tex;
        ct[i].store_op = SDL_GPU_STOREOP_STORE;
        /* Without blending every pixel is overwritten, so the old contents
         * needn't be loaded. No cycling: a canvas written many times a frame
         * (ping-pong simulations) would get a new copy of its memory for
         * every write. */
        ct[i].load_op = p->blend == BARE_BLEND_NONE ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_LOAD;
        if (draw >= 0) {   /* a draw covers what its triangles cover: the rest stays, or is cleared */
            ct[i].load_op = p->clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
            ct[i].clear_color = (SDL_FColor){ p->clear_color[0], p->clear_color[1], p->clear_color[2],
                                              p->clear_color[3] };
        }
    }
    SDL_GPUDepthStencilTargetInfo dt;
    SDL_zero(dt);
    if (z) {
        dt.texture = z->tex;
        dt.clear_depth = p->depth_clear;
        dt.load_op = p->clear_depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        dt.store_op = SDL_GPU_STOREOP_STORE;
        dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    }
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, ct, (Uint32)nt, z ? &dt : NULL);
    if (!pass) return;
    if (draw >= 0 && p->vertex_count <= 0) {   /* only clearing */
        SDL_EndGPURenderPass(pass);
        update_mips(cmd, t, nt);
        return;
    }
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    if (n) SDL_BindGPUFragmentSamplers(pass, 0, inputs, (Uint32)n);
    if (nv) SDL_BindGPUVertexSamplers(pass, 0, inputs, (Uint32)nv);
    if (p->params_size > 0) SDL_PushGPUFragmentUniformData(cmd, 0, p->params, (Uint32)p->params_size);
    if (draw < 0) {
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    } else {
        if (p->params_size > 0) SDL_PushGPUVertexUniformData(cmd, 0, p->params, (Uint32)p->params_size);
        SDL_GPUBufferBinding vb[2];
        Uint32 nb = 0;
        if (p->vertex_size > 0) vb[nb++] = (SDL_GPUBufferBinding){ gpu.draw_buf, gpu.draw_offsets[draw * 2] };
        if (p->instance_size > 0) vb[nb++] = (SDL_GPUBufferBinding){ gpu.draw_buf, gpu.draw_offsets[draw * 2 + 1] };
        if (nb) SDL_BindGPUVertexBuffers(pass, 0, vb, nb);
        SDL_DrawGPUPrimitives(pass, (Uint32)p->vertex_count, (Uint32)SDL_max(1, p->instance_count), 0, 0);
    }
    SDL_EndGPURenderPass(pass);
    update_mips(cmd, t, nt);
}

/* ---- compute (bare_compute) ------------------------------------------------ */

/* SPIR-V, DXIL or MSL, as the device takes. DXBC isn't used: its strict
 * rewrite is for ported WebGL fragment shaders. */
static void create_compute(UserShader *u, const BareShaderCode *c) {
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(gpu.device);
    SDL_GPUComputePipelineCreateInfo info;
    SDL_zero(info);
    info.entrypoint = "main";
    if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) && c->spirv) {
        info.format = SDL_GPU_SHADERFORMAT_SPIRV, info.code = c->spirv, info.code_size = c->spirv_size;
    } else if ((formats & SDL_GPU_SHADERFORMAT_DXIL) && c->dxil) {
        info.format = SDL_GPU_SHADERFORMAT_DXIL, info.code = c->dxil, info.code_size = c->dxil_size;
    } else if ((formats & SDL_GPU_SHADERFORMAT_MSL) && c->msl) {
        info.format = SDL_GPU_SHADERFORMAT_MSL, info.code = c->msl, info.code_size = c->msl_size;
        info.entrypoint = "main0";
    } else {
        SDL_Log("bare: no compute shader code this device takes");
        return;
    }
    info.num_samplers = (Uint32)c->samplers;
    info.num_readonly_storage_buffers = (Uint32)c->buffers;
    info.num_readwrite_storage_textures = (Uint32)c->outputs;
    info.num_readwrite_storage_buffers = (Uint32)c->rw_buffers;
    info.num_uniform_buffers = (Uint32)c->uniform_buffers;
    info.threadcount_x = (Uint32)c->threads[0];
    info.threadcount_y = (Uint32)c->threads[1];
    info.threadcount_z = (Uint32)c->threads[2];
    u->cs = SDL_CreateGPUComputePipeline(gpu.device, &info);
    if (!u->cs) SDL_Log("bare: compute pipeline failed: %s", SDL_GetError());
}

/* Bytes into a buffer through a transfer buffer of their own (SDL keeps it
 * until the GPU has copied it); NULL data writes zeros. */
static void write_buffer(SDL_GPUCommandBuffer *cmd, SDL_GPUBuffer *buf, Uint32 offset, const void *data, Uint32 size) {
    SDL_GPUTransferBufferCreateInfo ti = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size };
    SDL_GPUTransferBuffer *x = SDL_CreateGPUTransferBuffer(gpu.device, &ti);
    if (!x) return;
    void *dst = SDL_MapGPUTransferBuffer(gpu.device, x, false);
    if (dst) {
        if (data) memcpy(dst, data, size);
        else memset(dst, 0, size);
        SDL_UnmapGPUTransferBuffer(gpu.device, x);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTransferBufferLocation src = { .transfer_buffer = x, .offset = 0 };
        SDL_GPUBufferRegion region = { .buffer = buf, .offset = offset, .size = size };
        SDL_UploadToGPUBuffer(copy, &src, &region, false);
        SDL_EndGPUCopyPass(copy);
    }
    SDL_ReleaseGPUTransferBuffer(gpu.device, x);
}

static StorageBuffer *buffer_at(Uint32 id) { return id < gpu.buffer_cap && gpu.buffers[id].buf ? &gpu.buffers[id] : NULL; }

static void buffer_op(SDL_GPUCommandBuffer *cmd, const BareGpuOp *op) {
    const BareGpuBuffer *b = &op->as.buffer;
    if (op->kind == BARE_GPU_BUFFER_CREATE) {
        if (!grow((void **)&gpu.buffers, &gpu.buffer_cap, b->id + 1, sizeof *gpu.buffers)) return;
        StorageBuffer *sb = &gpu.buffers[b->id];
        if (sb->buf) SDL_ReleaseGPUBuffer(gpu.device, sb->buf);
        SDL_GPUBufferCreateInfo bi = { .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ |
                                                SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, .size = (Uint32)b->size };
        sb->buf = SDL_CreateGPUBuffer(gpu.device, &bi);
        sb->size = sb->buf ? (Uint32)b->size : 0;
        if (!sb->buf) SDL_Log("bare: creating a %d-byte buffer failed: %s", b->size, SDL_GetError());
        else write_buffer(cmd, sb->buf, 0, b->data, (Uint32)b->size);
    } else if (op->kind == BARE_GPU_BUFFER_UPDATE) {
        StorageBuffer *sb = buffer_at(b->id);
        if (sb && b->data && (Uint32)b->offset + (Uint32)b->size <= sb->size)
            write_buffer(cmd, sb->buf, (Uint32)b->offset, b->data, (Uint32)b->size);
    } else {
        StorageBuffer *sb = buffer_at(b->id);
        if (sb) {
            SDL_ReleaseGPUBuffer(gpu.device, sb->buf);
            memset(sb, 0, sizeof *sb);
        }
    }
}

static void run_compute(SDL_GPUCommandBuffer *cmd, const BareGpuCompute *c) {
    if (c->shader >= gpu.shader_cap || !gpu.shaders[c->shader].cs) return;
    SDL_GPUStorageTextureReadWriteBinding out[BARE_MAX_STORAGE];
    SDL_GPUStorageBufferReadWriteBinding rw[BARE_MAX_STORAGE];
    SDL_GPUBuffer *ro[BARE_MAX_STORAGE];
    SDL_GPUTextureSamplerBinding in[BARE_MAX_INPUTS];
    Texture *mipped[BARE_MAX_STORAGE];
    int nm = 0;
    SDL_zero(out);
    SDL_zero(rw);
    for (int i = 0; i < c->output_count; i++) {
        Uint32 id = c->outputs[i];
        if (id >= gpu.texture_cap || !gpu.textures[id].tex) return;
        out[i].texture = gpu.textures[id].tex;
        if (gpu.textures[id].levels > 1) mipped[nm++] = &gpu.textures[id];
    }
    for (int i = 0; i < c->rw_buffer_count; i++) {
        StorageBuffer *sb = buffer_at(c->rw_buffers[i]);
        if (!sb) return;
        rw[i].buffer = sb->buf;
    }
    for (int i = 0; i < c->buffer_count; i++) {
        StorageBuffer *sb = buffer_at(c->buffers[i]);
        if (!sb) return;
        ro[i] = sb->buf;
    }
    int n = SDL_min(c->input_count, BARE_MAX_INPUTS);
    for (int i = 0; i < n; i++) {
        Uint32 id = c->inputs[i];
        bool ok = id && id < gpu.texture_cap && gpu.textures[id].tex;
        in[i].texture = ok ? gpu.textures[id].tex : gpu.white;
        in[i].sampler = ok && gpu.textures[id].sampler ? gpu.textures[id].sampler : gpu.sampler;
    }
    SDL_GPUComputePass *pass = SDL_BeginGPUComputePass(cmd, out, (Uint32)c->output_count, rw,
                                                       (Uint32)c->rw_buffer_count);
    if (!pass) return;
    SDL_BindGPUComputePipeline(pass, gpu.shaders[c->shader].cs);
    if (n) SDL_BindGPUComputeSamplers(pass, 0, in, (Uint32)n);
    if (c->buffer_count) SDL_BindGPUComputeStorageBuffers(pass, 0, ro, (Uint32)c->buffer_count);
    if (c->params_size > 0) SDL_PushGPUComputeUniformData(cmd, 0, c->params, (Uint32)c->params_size);
    SDL_DispatchGPUCompute(pass, (Uint32)c->groups[0], (Uint32)c->groups[1], (Uint32)c->groups[2]);
    SDL_EndGPUComputePass(pass);
    update_mips(cmd, mipped, nm);
}

/* ---- reading canvases back (bare_canvas_read) ------------------------------ */

static bool read_format(SDL_GPUTextureFormat f, BareFormat *format, Uint32 *bytes) {
    switch (f) {
    case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM: case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB:
        *format = BARE_RGBA8, *bytes = 4; return true;
    case SDL_GPU_TEXTUREFORMAT_R16_FLOAT: *format = BARE_R16F, *bytes = 2; return true;
    case SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT: *format = BARE_RG16F, *bytes = 4; return true;
    case SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT: *format = BARE_RGBA16F, *bytes = 8; return true;
    case SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT: *format = BARE_RGBA32F, *bytes = 16; return true;
    default: return false;
    }
}

/* Records the copy where the app called it; the pixels are handed over in finish(). */
static void record_read(SDL_GPUCommandBuffer *cmd, const BareGpuRead *r) {
    if (!grow((void **)&gpu.reads, &gpu.read_alloc, gpu.read_count + 1, sizeof *gpu.reads)) {
        r->done(r->user, &(BarePixels){ 0 });
        return;
    }
    PendingRead *p = &gpu.reads[gpu.read_count++];
    memset(p, 0, sizeof *p);
    p->read = *r;
    Texture *t = r->image < gpu.texture_cap ? &gpu.textures[r->image] : NULL;
    BareFormat format;
    Uint32 bytes;
    if (!t || !t->tex || !read_format(t->gpu_format, &format, &bytes)) return;
    Uint32 size = (Uint32)t->w * (Uint32)t->h * bytes;
    SDL_GPUTransferBufferCreateInfo ti = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = size };
    p->xfer = SDL_CreateGPUTransferBuffer(gpu.device, &ti);
    if (!p->xfer) return;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src = { .texture = t->tex, .w = (Uint32)t->w, .h = (Uint32)t->h, .d = 1 };
    SDL_GPUTextureTransferInfo dst = { .transfer_buffer = p->xfer };
    SDL_DownloadFromGPUTexture(copy, &src, &dst);
    SDL_EndGPUCopyPass(copy);
    p->pixels = (BarePixels){ .width = t->w, .height = t->h, .pitch = t->w * (int)bytes, .format = format };
}

/* Once the GPU is done (`ok`: it is): every read of the frame to its `done`, in call order. */
static void deliver_reads(bool ok) {
    Uint32 n = gpu.read_count;
    gpu.read_count = 0;   /* a `done` may queue more work, never reads into this frame */
    for (Uint32 i = 0; i < n; i++) {
        PendingRead *p = &gpu.reads[i];
        BarePixels px = p->pixels;
        void *mapped = ok && p->xfer ? SDL_MapGPUTransferBuffer(gpu.device, p->xfer, false) : NULL;
        px.pixels = mapped;
        if (!mapped) px = (BarePixels){ 0 };
        p->read.done(p->read.user, &px);
        if (mapped) SDL_UnmapGPUTransferBuffer(gpu.device, p->xfer);
        if (p->xfer) SDL_ReleaseGPUTransferBuffer(gpu.device, p->xfer);
    }
}

static void run_ops(SDL_GPUCommandBuffer *cmd, const BareDrawList *list) {
    bool staged = stage_images(list);
    bool drawable = stage_draws(cmd, list);
    Uint32 offset = 0;
    int draws = 0;
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuOp *op = &list->ops[i];
        switch (op->kind) {
        case BARE_GPU_IMAGE_CREATE: create_image(cmd, &op->as.image); break;
        case BARE_GPU_IMAGE_UPLOAD:
            if (staged && op->as.image.pixels) {
                upload_image(cmd, &op->as.image, offset);
                offset += image_bytes(&op->as.image);
            }
            break;
        case BARE_GPU_IMAGE_DESTROY: {
            Uint32 id = op->as.image.id;
            if (id < gpu.texture_cap && gpu.textures[id].tex) SDL_ReleaseGPUTexture(gpu.device, gpu.textures[id].tex);
            if (id < gpu.texture_cap) memset(&gpu.textures[id], 0, sizeof gpu.textures[id]);
            break;
        }
        case BARE_GPU_SHADER_CREATE: create_shader(&op->as.shader); break;
        case BARE_GPU_SHADER_DESTROY: destroy_shader(op->as.shader.id); break;
        case BARE_GPU_PASS:
            if (!op->as.pass.scene) run_pass(cmd, &op->as.pass, -1);   /* no ray queries here (bare_rt has them) */
            break;
        case BARE_GPU_DRAW:
            if (drawable && !op->as.pass.scene) run_pass(cmd, &op->as.pass, draws);
            draws++;
            break;
        case BARE_GPU_SCENE_CREATE: case BARE_GPU_SCENE_MOVE: case BARE_GPU_SCENE_DESTROY: break;
        case BARE_GPU_BUFFER_CREATE: case BARE_GPU_BUFFER_UPDATE: case BARE_GPU_BUFFER_DESTROY:
            buffer_op(cmd, op);
            break;
        case BARE_GPU_COMPUTE: run_compute(cmd, &op->as.compute); break;
        case BARE_GPU_READ: record_read(cmd, &op->as.read); break;
        }
    }
    if (gpu.image_cap > STAGE_KEEP) {   /* released once the GPU is done with it */
        SDL_ReleaseGPUTransferBuffer(gpu.device, gpu.image_xfer);
        gpu.image_xfer = NULL;
        gpu.image_cap = 0;
    }
}

/* Submits the frame; with a capture or canvas reads in it, waits for the GPU and hands them over. */
static void show_layered(Uint32 w, Uint32 h);

static void finish(SDL_GPUCommandBuffer *cmd, bool capture, Uint32 sw, Uint32 sh) {
    bool layered = sw && gpu.t->layered;
    /* Offscreen no swap chain holds the app back, and time there isn't real: frames without an end would queue up on the GPU. So each
     * one is waited for. */
    if (!capture && !layered && !gpu.read_count && !offscreen()) {
        SDL_SubmitGPUCommandBuffer(cmd);
        return;
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(gpu.device, true, &fence, 1);
        SDL_ReleaseGPUFence(gpu.device, fence);
        if (layered) show_layered(sw, sh);
        if (capture) save_capture(sw, sh);
    } else {
        failed();
    }
    deliver_reads(fence != NULL);
}

static void draw_glass(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const Batch *b) {
    const GlassDraw *g = &gpu.glass[b->glass];
    SDL_BindGPUGraphicsPipeline(pass, gpu.glass_pipeline);
    SDL_PushGPUVertexUniformData(cmd, 0, &g->vert, sizeof g->vert);
    SDL_PushGPUFragmentUniformData(cmd, 0, &g->frag, sizeof g->frag);
    SDL_GPUTextureSamplerBinding tsb = { .texture = gpu.t->backdrop, .sampler = gpu.mip_sampler };
    SDL_BindGPUFragmentSamplers(pass, 0, &tsb, 1);
    SDL_SetGPUScissor(pass, &b->scissor);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

static bool empty_batch(const Batch *b) { return b->scissor.w <= 0 || b->scissor.h <= 0; }

/* Draws a glass batch if batches[from] is one, then everything up to the next glass. Returns where that is. */
static Uint32 draw_run(SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, Uint32 from, bool have_instances,
                       const float viewport[4]) {
    bool bound = false;   /* main pipeline bound in this pass */
    Uint32 i = from;
    if (i < gpu.batch_count && gpu.batches[i].glass >= 0 && !empty_batch(&gpu.batches[i])) draw_glass(cmd, pass, &gpu.batches[i++]);
    for (; i < gpu.batch_count; i++) {
        const Batch *b = &gpu.batches[i];
        if (empty_batch(b)) continue;
        if (b->glass >= 0) break;
        if (!have_instances) continue;
        if (!bound) {
            SDL_BindGPUGraphicsPipeline(pass, gpu.pipeline);
            SDL_PushGPUVertexUniformData(cmd, 0, viewport, 4 * sizeof(float));
            bound = true;
        }
        SDL_GPUTexture *tex = gpu.white;
        SDL_GPUSampler *smp = gpu.sampler;
        if (b->texture && b->texture < gpu.texture_cap && gpu.textures[b->texture].tex) {
            tex = gpu.textures[b->texture].tex;
            if (gpu.textures[b->texture].sampler) smp = gpu.textures[b->texture].sampler;
        }
        SDL_GPUTextureSamplerBinding tsb = { .texture = tex, .sampler = smp };
        SDL_BindGPUFragmentSamplers(pass, 0, &tsb, 1);
        /* Offset the binding instead of using first_instance (portable). */
        SDL_GPUBufferBinding vb = { .buffer = gpu.instance_buf, .offset = b->first * (Uint32)sizeof(Instance) };
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        SDL_SetGPUScissor(pass, &b->scissor);
        SDL_DrawGPUPrimitives(pass, 4, b->count, 0, 0);
    }
    return i;
}

static void download_scene(SDL_GPUCommandBuffer *cmd, SDL_GPUTransferBuffer *into, Uint32 w, Uint32 h) {
    SDL_GPUCopyPass *dl = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src = { .texture = gpu.t->scene, .w = w, .h = h, .d = 1 };
    SDL_GPUTextureTransferInfo dst = { .transfer_buffer = into };
    SDL_DownloadFromGPUTexture(dl, &src, &dst);
    SDL_EndGPUCopyPass(dl);
}

static void show_layered(Uint32 w, Uint32 h) {
    void *pixels = SDL_MapGPUTransferBuffer(gpu.device, gpu.t->read_xfer, false);
    if (!pixels) return;
    if (!bare__layered_show(gpu.t->layered, pixels, (int)w, (int)h, (int)w * 4, gpu.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM))
        SDL_Log("bare: a see-through window's frame wasn't shown");
    SDL_UnmapGPUTransferBuffer(gpu.device, gpu.t->read_xfer);
}

static bool render(void *self, const BareDrawList *list, unsigned flags) {
    GpuTarget *t = gpu.t = self;
    bool draws = !(flags & BARE_RENDER_RESOURCES), needs = bare__soft_wants_gpu(list);
    if (needs) cpu.used = SDL_GetTicksNS();
    if (resting()) {
        if (cpu.want && !needs) { early_render(list, draws); return true; }
        start_device();
    } else if (draws && !needs && !rests_in() && to_cpu()) {
        early_render(list, true);
        return true;
    }
    if (!draws || (early.soft && (SDL_GetAtomicInt(&early.done) || !bare__soft_can(early.soft, list)))) early_end();
    if (early.soft) { early_render(list, draws); return true; }
    *failure = 0;
    if (draws) build(list);
    else gpu.instance_count = gpu.batch_count = gpu.glass_count = 0;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(gpu.device);
    if (!cmd) {   /* reads still get their answer */
        failed();
        for (int i = 0; i < list->op_count; i++)
            if (list->ops[i].kind == BARE_GPU_READ) list->ops[i].as.read.done(list->ops[i].as.read.user, &(BarePixels){ 0 });
        return true;
    }
    run_ops(cmd, list);   /* images, shaders and canvas passes, in the app's call order */

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    apply_uploads(copy, list);
    bool have_instances = upload_instances(copy);
    SDL_EndGPUCopyPass(copy);
    if (!draws) {
        finish(cmd, false, 0, 0);
        return true;
    }

    SDL_GPUTexture *swap = NULL;
    Uint32 sw = 0, sh = 0;
    bool ready;
    if (t->layered || offscreen()) {
        sw = (Uint32)SDL_max(list->width, 0), sh = (Uint32)SDL_max(list->height, 0);
        ready = sw && sh && (!t->layered || ensure_xfer(&t->read_xfer, &t->read_cap, sw * sh * 4, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD));
    } else if (flags & BARE_RENDER_NO_WAIT) {
        ready = SDL_AcquireGPUSwapchainTexture(cmd, t->window, &swap, &sw, &sh) && swap;
    } else {
        ready = SDL_WaitAndAcquireGPUSwapchainTexture(cmd, t->window, &swap, &sw, &sh) && swap;
    }
    if (ready && !ensure_targets(sw, sh)) ready = false, failed();
    if (!ready) {
        finish(cmd, false, 0, 0);   /* minimised: nothing to draw into; or busy */
        return !(flags & BARE_RENDER_NO_WAIT) || (SDL_GetWindowFlags(t->window) & SDL_WINDOW_MINIMIZED);
    }

    float viewport[4] = { (float)sw, (float)sh, 0, 0 };
    if (t->under) {   /* the desktop, stretched if the window has just been resized */
        SDL_GPUBlitInfo info;
        SDL_zero(info);
        info.source.texture = t->desktop;
        info.source.w = t->desktop_w, info.source.h = t->desktop_h;
        info.destination.texture = t->under;
        info.destination.w = sw, info.destination.h = sh;
        info.load_op = SDL_GPU_LOADOP_DONT_CARE;
        info.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &info);
    }
    for (Uint32 i = 0, first = 1; first || i < gpu.batch_count; first = 0) {
        Uint32 next = i;
        if (i < gpu.batch_count && gpu.batches[i].glass >= 0 && !empty_batch(&gpu.batches[i])) {
            /* Snapshot what's behind the glass, with blurred levels for frost. */
            if (first) SDL_EndGPURenderPass(begin_scene_pass(cmd, t->scene, true, list->clear));
            blit_region(cmd, t->under ? t->under : t->scene, &gpu.glass[gpu.batches[i].glass], sw, sh);
            SDL_GenerateMipmapsForGPUTexture(cmd, t->backdrop);
            first = 0;
        }
        SDL_GPURenderPass *pass = begin_scene_pass(cmd, t->scene, first != 0, list->clear);
        next = draw_run(cmd, pass, i, have_instances, viewport);
        SDL_EndGPURenderPass(pass);
        if (t->under) {
            pass = begin_scene_pass(cmd, t->under, false, list->clear);
            draw_run(cmd, pass, i, have_instances, viewport);
            SDL_EndGPURenderPass(pass);
        }
        i = next;
    }
    if (swap) blit(cmd, t->scene, swap, sw, sh);
    else if (t->layered) download_scene(cmd, t->read_xfer, sw, sh);

    bool capture = ((gpu.capture_path && t == gpu.capture_target) || t->sink) &&
                   ensure_xfer(&gpu.capture_xfer, &gpu.capture_cap, sw * sh * 4, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD);
    if (capture) download_scene(cmd, gpu.capture_xfer, sw, sh);
    finish(cmd, capture, sw, sh);
    if (early.pane == t) early.platform.picture_pane(early.platform.self, false), early.pane = NULL;   /* the GPU's frame is there */
    return true;
}

static void capture_window(void *self) { gpu.capture_target = self; }

static void set_desktop(void *self, const void *pixels, int width, int height) {
    if (early.soft) return;
    GpuTarget *t = self;
    Uint32 w = (Uint32)SDL_max(width, 0), h = (Uint32)SDL_max(height, 0);
    if (t->desktop && (!pixels || t->desktop_w != w || t->desktop_h != h)) {
        SDL_ReleaseGPUTexture(gpu.device, t->desktop);
        t->desktop = NULL;
    }
    if (!pixels || !w || !h) return;
    if (!t->desktop) t->desktop = make_texture(width, height, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER, 1);
    t->desktop_w = w, t->desktop_h = h;
    if (!t->desktop || !ensure_xfer(&gpu.upload_xfer, &gpu.upload_cap, w * h * 4, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD)) return;
    void *to = SDL_MapGPUTransferBuffer(gpu.device, gpu.upload_xfer, true);
    SDL_GPUCommandBuffer *cmd = to ? SDL_AcquireGPUCommandBuffer(gpu.device) : NULL;
    if (to) {
        memcpy(to, pixels, (size_t)w * h * 4);
        SDL_UnmapGPUTransferBuffer(gpu.device, gpu.upload_xfer);
    }
    if (!cmd) return;
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src = { .transfer_buffer = gpu.upload_xfer };
    SDL_GPUTextureRegion dst = { .texture = t->desktop, .w = w, .h = h, .d = 1 };
    SDL_UploadToGPUTexture(copy, &src, &dst, true);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
}

bool bare__sdl3gpu_has_device(void) { return gpu.device != NULL; }

/* Called before the platform opens the window, so the D3D12 device is being made while SDL starts. */
BareRenderer bare__sdl3gpu_renderer(void) {
    if (!cpu.want) bare__d3d12_warm_start(wants_low_power());
    BareRenderer r = { .init = init, .render = render, .shutdown = shutdown_renderer, .read_frames = read_frames,
                       .last_frame = last_frame, .add_window = add_window, .remove_window = remove_window,
                       .capture = capture_window, .set_desktop = set_desktop,
                       .init_early = init_early, .pending = pending, .rests_in = rests_in };
    return r;
}
