/* renderer_diligent.c: BareRenderer on Diligent Engine's Vulkan backend (bare_rt).
 *
 * The same frame as renderer_sdl3gpu.c, from the same SPIR-V: instanced boxes,
 * glyphs and images into an offscreen scene, glass sampling a mipmapped copy
 * of it, canvases, passes and draws in the app's order, then the scene copied
 * to the window. Diligent adds what SDL's GPU API lacks: ray tracing.
 *
 * Diligent binds by name; spirv_names.c names every binding of Bare's SPIR-V
 * (bare_t<i>, bare_ub, and bare_vt<i> / bare_vub for vertex halves). Uniforms
 * go through two dynamic buffers written before each draw, like SDL's push
 * uniforms. Structs start from dg_defaults.cpp: zero isn't Diligent's default. */
#include "bare/bare_backend.h"
#include "bare_shaders.h"
#include "backend/spirv_names.h"
#include "scene_diligent.h"
#include <SDL3/SDL.h>
#include <string.h>

#include "EngineFactoryVk.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "SwapChain.h"

/* dg_defaults.cpp */
void bare__dg_engine(EngineVkCreateInfo *out);
void bare__dg_swap_chain(SwapChainDesc *out);
void bare__dg_texture(TextureDesc *out);
void bare__dg_buffer(BufferDesc *out);
void bare__dg_sampler(SamplerDesc *out);
void bare__dg_shader(ShaderCreateInfo *out);
void bare__dg_graphics_pipeline(GraphicsPipelineStateCreateInfo *out);
void bare__dg_layout_element(LayoutElement *out);
void bare__dg_copy_texture(CopyTextureAttribs *out);
void bare__dg_draw(DrawAttribs *out);
void bare__dg_box(Box *out);
void bare__dg_subresource(TextureSubResData *out);
void bare__dg_buffer_data(BufferData *out);
void bare__dg_compute_pipeline(ComputePipelineStateCreateInfo *out);
void bare__dg_dispatch_compute(DispatchComputeAttribs *out);

#define TRANSITION RESOURCE_STATE_TRANSITION_MODE_TRANSITION
#define RELEASE(p) do { if (p) { IObject_Release(p); (p) = NULL; } } while (0)

typedef struct Instance {
    float rect[4], radii[4], fill[4], border_color[4], shadow_color[4], shadow[4], uv[4], params[4];
} Instance;

typedef struct Batch {
    Uint32 first, count;
    Uint32 texture;   /* 0 = the white texture */
    int    glass;     /* >= 0: a glass draw */
    Rect   scissor;
} Batch;

typedef struct GlassVert { float viewport[4], bounds[4]; } GlassVert;
typedef struct GlassFrag {
    float shapes[8][4], radii[8], p0[4], p1[4], tint[4], shadow[4], shadow_color[4], target[4], p2[4], p3[4], liquid[4];
} GlassFrag;
typedef struct GlassDraw { GlassVert vert; GlassFrag frag; } GlassDraw;

typedef struct Texture {
    ITexture      *tex;
    ITextureView  *srv, *rtv, *dsv, *uav;   /* uav: .storage canvases (bare_compute outputs) */
    int            w, h;
    BareTexFormat  format;      /* glyph atlas uploads */
    TEXTURE_FORMAT dg_format;
    Uint32         levels;
} Texture;

/* A pipeline and its one resource binding; resources are set per draw. */
typedef struct Pipe {
    IPipelineState          *pso;
    IShaderResourceBinding  *srb;
    IShaderResourceVariable *tex[2][BARE_MAX_INPUTS];   /* [vertex][binding] */
    IShaderResourceVariable *ub[2];
    IShaderResourceVariable *rt[2][4];                  /* [vertex]: the scene, its triangles, meshes, motion */
} Pipe;

typedef struct PassPipeline {
    TEXTURE_FORMAT formats[BARE_MAX_TARGETS];
    int            targets;
    BareBlend      blend;
    int            vertex_size, instance_size;
    bool           strip, flip;
    TEXTURE_FORMAT depth_format;
    BareDepthTest  depth_test;
    bool           depth_write;
    Pipe           pipe;
} PassPipeline;

#define MAX_PASS_PIPELINES 12

/* A compute shader's pipeline and the variables its resources go into. */
typedef struct ComputePipe {
    IPipelineState          *pso;
    IShaderResourceBinding  *srb;
    IShaderResourceVariable *tex[BARE_MAX_INPUTS];
    IShaderResourceVariable *ro[BARE_MAX_STORAGE], *img[BARE_MAX_STORAGE], *rw[BARE_MAX_STORAGE];
} ComputePipe;

typedef struct UserShader {
    ComputePipe   cs;   /* a compute shader (bare_compute) */
    IShader      *fs, *vs[2];
    int           vert_samplers;
    bool          no_uv;
    PassPipeline  pipes[MAX_PASS_PIPELINES];
    int           pipe_count;
} UserShader;

/* A staging texture bare_canvas_read copies into, kept for the next frame's reads of the same shape. */
typedef struct StagingTex {
    ITexture      *tex;
    Uint32         w, h;
    TEXTURE_FORMAT format;
    bool           busy;      /* a read of this frame uses it */
} StagingTex;

typedef struct PendingRead {
    BareGpuRead read;
    int         staging;      /* -1: couldn't be read */
    BarePixels  pixels;
} PendingRead;

#define MAX_CLIP_DEPTH 64
#define UB_SIZE 4096   /* bare.h: params up to 4096 bytes */

static struct {
    IEngineFactoryVk *factory;
    IRenderDevice    *device;
    IDeviceContext   *ctx;
    ISwapChain       *swap;
    SDL_Window       *window;
    TEXTURE_FORMAT    format;
    bool              ray_tracing;     /* ray queries in shaders (scene_diligent.c) */
    bool              told_no_scene;
    Pipe              ui, glass;
    IShader          *pass_vs[2];      /* shaders/pass.glsl [without v_uv] */
    ISampler         *samplers[4];     /* [nearest][repeat] */
    ISampler         *mip_samplers[2]; /* [repeat] */
    ISampler         *mip_sampler;     /* the frosted backdrop */
    Texture           white, scene, backdrop;
    IBuffer          *ub[2];           /* [vertex]: uniforms for the next draw */
    IBuffer          *instance_buf;
    Uint32            instance_cap;
    IBuffer          *draw_buf;
    Uint32            draw_cap;
    Uint32           *draw_offsets;
    Uint32            draw_offset_cap;
    ITexture         *staging;         /* captures and recordings */
    Uint32            staging_w, staging_h;

    Instance  *instances; Uint32 instance_count, instances_alloc;
    Batch     *batches;   Uint32 batch_count, batches_alloc;
    GlassDraw *glass_draws; Uint32 glass_count, glass_alloc;
    Texture   *textures;  Uint32 texture_cap;
    UserShader *shaders;  Uint32 shader_cap;
    IBuffer   **buffers;  Uint32 buffer_cap;   /* bare_buffer, by id */
    StagingTex *stagings; Uint32 staging_count, staging_alloc;
    PendingRead *reads;   Uint32 read_count, read_alloc;

    const char   *capture_path;
    BareFrameSink sink;
    void         *sink_user;
} dg;

/* ---- helpers ------------------------------------------------------------ */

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
    memset((char *)p + (size_t)*cap * size, 0, (size_t)(n - *cap) * size);
    *items = p;
    *cap = n;
    return true;
}

static void set4(float *dst, float a, float b, float c, float d) { dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d; }
static void color4(float *dst, BareColorF c) { set4(dst, c.r, c.g, c.b, c.a); }

static void release_texture(Texture *t) {
    RELEASE(t->tex);   /* views belong to the texture */
    memset(t, 0, sizeof *t);
}

/* A 2D texture with the views its bind flags allow. */
static bool make_texture(Texture *t, int w, int h, TEXTURE_FORMAT f, BIND_FLAGS bind, Uint32 levels, bool gen_mips) {
    TextureDesc d;
    bare__dg_texture(&d);
    d._DeviceObjectAttribs.Name = "bare texture";
    d.Type = RESOURCE_DIM_TEX_2D;
    d.Width = (Uint32)w;
    d.Height = (Uint32)h;
    d.Format = f;
    d.MipLevels = levels;
    d.BindFlags = bind;
    d.Usage = USAGE_DEFAULT;
    if (gen_mips) d.MiscFlags = MISC_TEXTURE_FLAG_GENERATE_MIPS;
    ITexture *tex = NULL;
    IRenderDevice_CreateTexture(dg.device, &d, NULL, &tex);
    if (!tex) return false;
    t->tex = tex;
    t->w = w;
    t->h = h;
    t->dg_format = f;
    t->levels = levels;
    t->srv = bind & BIND_SHADER_RESOURCE ? ITexture_GetDefaultView(tex, TEXTURE_VIEW_SHADER_RESOURCE) : NULL;
    t->rtv = bind & BIND_RENDER_TARGET ? ITexture_GetDefaultView(tex, TEXTURE_VIEW_RENDER_TARGET) : NULL;
    t->dsv = bind & BIND_DEPTH_STENCIL ? ITexture_GetDefaultView(tex, TEXTURE_VIEW_DEPTH_STENCIL) : NULL;
    t->uav = bind & BIND_UNORDERED_ACCESS ? ITexture_GetDefaultView(tex, TEXTURE_VIEW_UNORDERED_ACCESS) : NULL;
    return true;
}

static void set_sampler(Texture *t, ISampler *s) {
    if (t->srv) ITextureView_SetSampler(t->srv, s);
}

static ISampler *make_sampler(bool nearest, bool repeat, bool mips, float aniso) {
    SamplerDesc d;
    bare__dg_sampler(&d);
    FILTER_TYPE f = nearest ? FILTER_TYPE_POINT : FILTER_TYPE_LINEAR;
    if (aniso > 0) f = FILTER_TYPE_ANISOTROPIC;
    d.MinFilter = d.MagFilter = f;
    d.MipFilter = mips ? (aniso > 0 ? FILTER_TYPE_ANISOTROPIC : FILTER_TYPE_LINEAR) : FILTER_TYPE_POINT;
    d.MaxAnisotropy = (Uint32)aniso;
    d.AddressU = d.AddressV = d.AddressW = repeat ? TEXTURE_ADDRESS_WRAP : TEXTURE_ADDRESS_CLAMP;
    if (!mips) d.MaxLOD = 0;
    else d.MaxLOD = 16;
    ISampler *s = NULL;
    IRenderDevice_CreateSampler(dg.device, &d, &s);
    return s;
}

static IShader *make_shader(SHADER_TYPE type, const unsigned char *spirv, size_t size, const char *name) {
    size_t named_size = 0;
    uint32_t *named = bare_spirv_name_bindings(spirv, size, &named_size);
    if (!named) {
        SDL_Log("bare: %s: not SPIR-V this renderer understands", name);
        return NULL;
    }
    ShaderCreateInfo ci;
    bare__dg_shader(&ci);
    ci.Desc._DeviceObjectAttribs.Name = name;
    ci.Desc.ShaderType = type;
    ci.ByteCode = named;
    ci.ByteCodeSize = named_size;
    ci.EntryPoint = "main";
    IShader *sh = NULL;
    IRenderDevice_CreateShader(dg.device, &ci, &sh, NULL);
    SDL_free(named);   /* malloc'd: SDL_free is free unless SDL's allocator was replaced */
    if (!sh) SDL_Log("bare: creating shader %s failed", name);
    return sh;
}

/* Finds the pipeline's named bindings once; drawing sets them. */
static void bind_names(Pipe *p) {
    IPipelineState_CreateShaderResourceBinding(p->pso, &p->srb, true);
    if (!p->srb) return;
    char name[24];
    for (int v = 0; v < 2; v++) {
        SHADER_TYPE st = v ? SHADER_TYPE_VERTEX : SHADER_TYPE_PIXEL;
        for (int i = 0; i < BARE_MAX_INPUTS; i++) {
            bare_spirv_binding_name(name, sizeof name, v, BARE_SPIRV_TEXTURE, i);
            p->tex[v][i] = IShaderResourceBinding_GetVariableByName(p->srb, st, name);
        }
        bare_spirv_binding_name(name, sizeof name, v, BARE_SPIRV_BLOCK, 0);
        p->ub[v] = IShaderResourceBinding_GetVariableByName(p->srb, st, name);
        if (p->ub[v]) IShaderResourceVariable_Set(p->ub[v], (IDeviceObject *)dg.ub[v], SET_SHADER_RESOURCE_FLAG_NONE);
        /* shaders/bare_rt.glsl: the scene at binding 16, its buffers at 17, 18 and 19 */
        bare_spirv_binding_name(name, sizeof name, v, BARE_SPIRV_SCENE, 16);
        p->rt[v][0] = IShaderResourceBinding_GetVariableByName(p->srb, st, name);
        for (int i = 0; i < 3; i++) {
            bare_spirv_binding_name(name, sizeof name, v, BARE_SPIRV_STORAGE, 17 + i);
            p->rt[v][1 + i] = IShaderResourceBinding_GetVariableByName(p->srb, st, name);
        }
    }
}

static void release_pipe(Pipe *p) {
    RELEASE(p->srb);
    RELEASE(p->pso);
    memset(p, 0, sizeof *p);
}

static void blend_mode(RenderTargetBlendDesc *b, BareBlend blend) {
    if (blend == BARE_BLEND_NONE) return;
    BLEND_FACTOR dst = blend == BARE_BLEND_ADD ? BLEND_FACTOR_ONE : BLEND_FACTOR_INV_SRC_ALPHA;
    b->BlendEnable = True;
    b->SrcBlend = blend == BARE_BLEND_ALPHA ? BLEND_FACTOR_SRC_ALPHA : BLEND_FACTOR_ONE;
    b->DestBlend = dst;
    b->BlendOp = BLEND_OPERATION_ADD;
    b->SrcBlendAlpha = BLEND_FACTOR_ONE;   /* ALPHA: alpha adds coverage, an opaque target stays opaque */
    b->DestBlendAlpha = dst;
    b->BlendOpAlpha = BLEND_OPERATION_ADD;
}

/* The pipeline's shared settings: dynamic resources, no culling, scissors on. */
static void pipeline_base(GraphicsPipelineStateCreateInfo *ci, const char *name) {
    bare__dg_graphics_pipeline(ci);
    PipelineStateDesc *pso = &ci->_PipelineStateCreateInfo.PSODesc;
    pso->_DeviceObjectAttribs.Name = name;
    pso->PipelineType = PIPELINE_TYPE_GRAPHICS;
    pso->ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;
    GraphicsPipelineDesc *g = &ci->GraphicsPipeline;
    g->RasterizerDesc.CullMode = CULL_MODE_NONE;
    g->RasterizerDesc.ScissorEnable = True;
    g->DepthStencilDesc.DepthEnable = False;
    g->DepthStencilDesc.DepthWriteEnable = False;
}

/* ---- setup ------------------------------------------------------------------ */

static void DILIGENT_CALL_TYPE on_message(enum DEBUG_MESSAGE_SEVERITY severity, const Char *message, const Char *function, const Char *file,
                       int line) {
    (void)function;
    if (severity >= DEBUG_MESSAGE_SEVERITY_WARNING)
        SDL_Log("bare: diligent: %s (%s:%d)", message ? message : "", file ? file : "", line);
}

static void *init(const BarePlatform *platform) {
    dg.window = platform->native(platform->self, BARE_NATIVE_SDL_WINDOW);
    if (!dg.window) return NULL;
    dg.factory = Diligent_GetEngineFactoryVk();
    if (!dg.factory) return NULL;
    IEngineFactory_SetMessageCallback(dg.factory, on_message);
    EngineVkCreateInfo ci;
    bare__dg_engine(&ci);
    ci._EngineCreateInfo.EnableValidation = SDL_getenv("BARE_GPU_DEBUG") != NULL;
    /* Ray tracing when the GPU has it; Bare works without. */
    ci._EngineCreateInfo.Features.RayTracing = DEVICE_FEATURE_STATE_OPTIONAL;
    IEngineFactoryVk_CreateDeviceAndContextsVk(dg.factory, &ci, &dg.device, &dg.ctx);
    if (!dg.device || !dg.ctx) {
        SDL_Log("bare: Diligent couldn't create a Vulkan device");
        return NULL;
    }

    SwapChainDesc sc;
    bare__dg_swap_chain(&sc);
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(dg.window, &w, &h);
    sc.Width = (Uint32)w;
    sc.Height = (Uint32)h;
    sc.ColorBufferFormat = TEX_FORMAT_BGRA8_UNORM;   /* as SDL picks: shaders write display values */
    sc.DepthBufferFormat = TEX_FORMAT_UNKNOWN;
    sc.Usage = SWAP_CHAIN_USAGE_RENDER_TARGET | SWAP_CHAIN_USAGE_COPY_SOURCE;   /* glass and captures copy from it */
#ifdef _WIN32
    NativeWindow win = { SDL_GetPointerProperty(SDL_GetWindowProperties(dg.window), SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                                                NULL) };
#else
    NativeWindow win;
    memset(&win, 0, sizeof win);
    SDL_Log("bare: bare_rt opens windows on Windows only so far");
    return NULL;
#endif
    IEngineFactoryVk_CreateSwapChainVk(dg.factory, dg.device, dg.ctx, &sc, &win, &dg.swap);
    if (!dg.swap) {
        SDL_Log("bare: Diligent couldn't create a swap chain");
        return NULL;
    }
    dg.format = ISwapChain_GetDesc(dg.swap)->ColorBufferFormat;
    dg.ray_tracing = bare__dg_scenes_init(dg.device, dg.ctx);

    for (int v = 0; v < 2; v++) {
        BufferDesc b;
        bare__dg_buffer(&b);
        b._DeviceObjectAttribs.Name = "bare uniforms";
        b.Size = UB_SIZE;
        b.BindFlags = BIND_UNIFORM_BUFFER;
        b.Usage = USAGE_DYNAMIC;
        b.CPUAccessFlags = CPU_ACCESS_WRITE;
        IRenderDevice_CreateBuffer(dg.device, &b, NULL, &dg.ub[v]);
        if (!dg.ub[v]) return NULL;
    }

    for (int k = 0; k < 4; k++) dg.samplers[k] = make_sampler(k & 2, k & 1, false, 0);
    for (int k = 0; k < 2; k++) dg.mip_samplers[k] = make_sampler(false, k, true, 8);
    dg.mip_sampler = make_sampler(false, false, true, 0);
    for (int k = 0; k < 4; k++) if (!dg.samplers[k]) return NULL;
    if (!dg.mip_samplers[0] || !dg.mip_samplers[1] || !dg.mip_sampler) return NULL;

    /* The UI pipeline: one instanced quad per box, glyph and image. */
    IShader *vs = make_shader(SHADER_TYPE_VERTEX, bare_vert_spirv, sizeof bare_vert_spirv, "bare.vert");
    IShader *fs = make_shader(SHADER_TYPE_PIXEL, bare_frag_spirv, sizeof bare_frag_spirv, "bare.frag");
    IShader *gvs = make_shader(SHADER_TYPE_VERTEX, glass_vert_spirv, sizeof glass_vert_spirv, "glass.vert");
    IShader *gfs = make_shader(SHADER_TYPE_PIXEL, glass_frag_spirv, sizeof glass_frag_spirv, "glass.frag");
    dg.pass_vs[0] = make_shader(SHADER_TYPE_VERTEX, pass_vert_spirv, sizeof pass_vert_spirv, "pass.vert");
    dg.pass_vs[1] = make_shader(SHADER_TYPE_VERTEX, pass_nouv_vert_spirv, sizeof pass_nouv_vert_spirv, "pass_nouv.vert");
    bool ok = vs && fs && gvs && gfs && dg.pass_vs[0] && dg.pass_vs[1];
    if (ok) {
        LayoutElement el[8];
        for (Uint32 i = 0; i < 8; i++) {
            bare__dg_layout_element(&el[i]);
            el[i].InputIndex = i;
            el[i].BufferSlot = 0;
            el[i].NumComponents = 4;
            el[i].ValueType = VT_FLOAT32;
            el[i].IsNormalized = False;
            el[i].RelativeOffset = i * 16;
            el[i].Stride = sizeof(Instance);
            el[i].Frequency = INPUT_ELEMENT_FREQUENCY_PER_INSTANCE;
        }
        for (int k = 0; k < 2; k++) {
            GraphicsPipelineStateCreateInfo p;
            pipeline_base(&p, k ? "bare glass" : "bare ui");
            GraphicsPipelineDesc *g = &p.GraphicsPipeline;
            if (!k) {
                g->InputLayout.LayoutElements = el;
                g->InputLayout.NumElements = 8;
            }
            g->PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            g->NumRenderTargets = 1;
            g->RTVFormats[0] = dg.format;
            blend_mode(&g->BlendDesc.RenderTargets[0], BARE_BLEND_OVER);   /* premultiplied alpha */
            p.pVS = k ? gvs : vs;
            p.pPS = k ? gfs : fs;
            Pipe *pp = k ? &dg.glass : &dg.ui;
            IRenderDevice_CreateGraphicsPipelineState(dg.device, &p, &pp->pso);
            if (!pp->pso) { ok = false; break; }
            bind_names(pp);
        }
    }
    RELEASE(vs); RELEASE(fs); RELEASE(gvs); RELEASE(gfs);
    if (!ok) return NULL;

    /* A 1x1 white texture so the sampler binding is always valid. */
    if (!make_texture(&dg.white, 1, 1, TEX_FORMAT_RGBA8_UNORM, BIND_SHADER_RESOURCE, 1, false)) return NULL;
    set_sampler(&dg.white, dg.samplers[0]);
    static const Uint8 white[4] = { 255, 255, 255, 255 };
    Box box;
    bare__dg_box(&box);
    box.MaxX = box.MaxY = 1;
    TextureSubResData sub;
    bare__dg_subresource(&sub);
    sub.pData = white;
    sub.Stride = 4;
    IDeviceContext_UpdateTexture(dg.ctx, dg.white.tex, 0, 0, &box, &sub, TRANSITION, TRANSITION);

    const char *capture = SDL_getenv("BARE_CAPTURE");
    /* a copy: the text moves when the app changes its environment */
    dg.capture_path = capture && *capture ? SDL_strdup(capture) : NULL;
    return &dg;
}

static void destroy_shader(Uint32 id);

static void shutdown_renderer(void *self) {
    (void)self;
    if (!dg.device) return;
    IDeviceContext_Flush(dg.ctx);
    IDeviceContext_WaitForIdle(dg.ctx);
    for (Uint32 i = 0; i < dg.texture_cap; i++) release_texture(&dg.textures[i]);
    SDL_free(dg.textures);
    for (Uint32 i = 0; i < dg.shader_cap; i++) destroy_shader(i);
    SDL_free(dg.shaders);
    for (Uint32 i = 0; i < dg.buffer_cap; i++) RELEASE(dg.buffers[i]);
    SDL_free(dg.buffers);
    bare__dg_scenes_shutdown();
    SDL_free(dg.instances);
    SDL_free(dg.batches);
    SDL_free(dg.glass_draws);
    SDL_free(dg.draw_offsets);
    release_pipe(&dg.ui);
    release_pipe(&dg.glass);
    for (int k = 0; k < 2; k++) RELEASE(dg.pass_vs[k]);
    for (int k = 0; k < 4; k++) RELEASE(dg.samplers[k]);
    for (int k = 0; k < 2; k++) RELEASE(dg.mip_samplers[k]);
    RELEASE(dg.mip_sampler);
    release_texture(&dg.white);
    release_texture(&dg.backdrop);
    RELEASE(dg.staging);
    for (Uint32 i = 0; i < dg.staging_count; i++) RELEASE(dg.stagings[i].tex);
    SDL_free(dg.stagings);
    SDL_free(dg.reads);
    for (int k = 0; k < 2; k++) RELEASE(dg.ub[k]);
    RELEASE(dg.instance_buf);
    RELEASE(dg.draw_buf);
    RELEASE(dg.swap);
    RELEASE(dg.ctx);
    RELEASE(dg.device);
    memset(&dg, 0, sizeof dg);
}

/* ---- building instances and batches (as renderer_sdl3gpu.c) ---------------------------- */

static Instance *add_instance(Uint32 texture, const Rect *scissor) {
    if (!grow((void **)&dg.instances, &dg.instances_alloc, dg.instance_count + 1, sizeof(Instance))) return NULL;
    Batch *b = dg.batch_count ? &dg.batches[dg.batch_count - 1] : NULL;
    bool joinable = b && b->glass < 0 && memcmp(&b->scissor, scissor, sizeof *scissor) == 0;
    if (joinable && texture == 0) {
        b->count++;
    } else if (joinable && (b->texture == texture || b->texture == 0)) {
        b->texture = texture;
        b->count++;
    } else {
        if (!grow((void **)&dg.batches, &dg.batches_alloc, dg.batch_count + 1, sizeof(Batch))) return NULL;
        b = &dg.batches[dg.batch_count++];
        b->first = dg.instance_count;
        b->count = 1;
        b->texture = texture;
        b->glass = -1;
        b->scissor = *scissor;
    }
    Instance *in = &dg.instances[dg.instance_count++];
    memset(in, 0, sizeof *in);
    return in;
}

static void add_glass(const BareGlassCmd *g, const Rect *scissor, const BareDrawList *list) {
    if (g->count <= 0) return;
    if (!grow((void **)&dg.glass_draws, &dg.glass_alloc, dg.glass_count + 1, sizeof(GlassDraw))) return;
    if (!grow((void **)&dg.batches, &dg.batches_alloc, dg.batch_count + 1, sizeof(Batch))) return;
    GlassDraw *d = &dg.glass_draws[dg.glass_count];
    memset(d, 0, sizeof *d);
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
    if (g->shadow_color.a > 0)
        margin += g->shadow[3] + g->shadow[2] * 1.5f + SDL_max(SDL_fabsf(g->shadow[0]), SDL_fabsf(g->shadow[1]));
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
    Batch *b = &dg.batches[dg.batch_count++];
    b->first = b->count = 0;
    b->texture = 0;
    b->glass = (int)dg.glass_count++;
    b->scissor = *scissor;
}

static Rect clip_rect(BareRect r, int w, int h) {
    int x0 = SDL_max((int)r.x, 0), y0 = SDL_max((int)r.y, 0);
    int x1 = SDL_min((int)(r.x + r.w), w), y1 = SDL_min((int)(r.y + r.h), h);
    Rect s = { x0, y0, SDL_max(x1, x0), SDL_max(y1, y0) };
    return s;
}

static void build(const BareDrawList *list) {
    dg.instance_count = dg.batch_count = dg.glass_count = 0;
    Rect clips[MAX_CLIP_DEPTH];
    int depth = 0;
    clips[0] = (Rect){ 0, 0, list->width, list->height };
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
        case BARE_CMD_GLASS: add_glass(&c->as.glass, &clips[depth], list); break;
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

/* ---- textures ---------------------------------------------------------------- */

static Texture *texture_slot(Uint32 id) {
    if (!grow((void **)&dg.textures, &dg.texture_cap, id + 1, sizeof(Texture))) return NULL;
    return &dg.textures[id];
}

static Texture *texture_at(Uint32 id) {
    return id && id < dg.texture_cap && dg.textures[id].tex ? &dg.textures[id] : NULL;
}

static void update_region(ITexture *tex, int x, int y, int w, int h, const void *pixels, int stride) {
    Box box;
    bare__dg_box(&box);
    box.MinX = (Uint32)x;
    box.MinY = (Uint32)y;
    box.MaxX = (Uint32)(x + w);
    box.MaxY = (Uint32)(y + h);
    TextureSubResData sub;
    bare__dg_subresource(&sub);
    sub.pData = pixels;
    sub.Stride = (Uint64)stride;
    IDeviceContext_UpdateTexture(dg.ctx, tex, 0, 0, &box, &sub, TRANSITION, TRANSITION);
}

/* The core's own textures (glyph atlas, decoded images). */
static void apply_uploads(const BareDrawList *list) {
    for (int i = 0; i < list->upload_count; i++) {
        const BareTextureUpload *u = &list->uploads[i];
        Texture *t = texture_slot(u->texture);
        if (!t) continue;
        if (u->destroy) {
            release_texture(t);
            continue;
        }
        if (!t->tex || t->w != u->width || t->h != u->height || t->format != u->format) {
            release_texture(t);
            TEXTURE_FORMAT f = u->format == BARE_TEX_R8 ? TEX_FORMAT_R8_UNORM : TEX_FORMAT_RGBA8_UNORM;
            if (!make_texture(t, u->width, u->height, f, BIND_SHADER_RESOURCE, 1, false)) continue;
            t->format = u->format;
            set_sampler(t, dg.samplers[0]);
        }
        if (u->pixels && u->w > 0 && u->h > 0) update_region(t->tex, u->x, u->y, u->w, u->h, u->pixels, u->stride);
    }
}

static bool format_ok(TEXTURE_FORMAT f, BIND_FLAGS bind) {
    const TextureFormatInfoExt *info = IRenderDevice_GetTextureFormatInfoExt(dg.device, f);
    return info && info->_TextureFormatInfo.Supported && (info->BindFlags & bind) == bind;
}

static TEXTURE_FORMAT image_format(BareFormat f, bool renderable, bool storage) {
    static const TEXTURE_FORMAT floats[] = { TEX_FORMAT_R16_FLOAT, TEX_FORMAT_RG16_FLOAT, TEX_FORMAT_RGBA16_FLOAT };
    static const TEXTURE_FORMAT rgba8[] = { TEX_FORMAT_RGBA8_UNORM };
    static const TEXTURE_FORMAT rgba32f[] = { TEX_FORMAT_RGBA32_FLOAT, TEX_FORMAT_RGBA16_FLOAT };
    const TEXTURE_FORMAT *list = rgba8;
    int n = 1;
    switch (f) {
    case BARE_R16F: list = floats; n = 3; break;
    case BARE_RG16F: list = floats + 1; n = 2; break;
    case BARE_RGBA16F: list = floats + 2; n = 1; break;
    case BARE_RGBA32F: list = rgba32f; n = 2; break;
    default: break;
    }
    BIND_FLAGS bind = BIND_SHADER_RESOURCE | (renderable ? BIND_RENDER_TARGET : 0) | (storage ? BIND_UNORDERED_ACCESS : 0);
    for (int i = 0; i < n; i++)
        if (format_ok(list[i], bind)) return list[i];
    return TEX_FORMAT_UNKNOWN;
}

static TEXTURE_FORMAT depth_format(BIND_FLAGS *bind) {
    static const TEXTURE_FORMAT list[] = { TEX_FORMAT_D32_FLOAT, TEX_FORMAT_D24_UNORM_S8_UINT, TEX_FORMAT_D16_UNORM };
    for (int sampled = 1; sampled >= 0; sampled--) {
        *bind = BIND_DEPTH_STENCIL | (sampled ? BIND_SHADER_RESOURCE : 0);
        for (int i = 0; i < 3; i++)
            if (format_ok(list[i], *bind)) return list[i];
    }
    return TEX_FORMAT_UNKNOWN;
}

static bool is_depth(TEXTURE_FORMAT f) {
    return f == TEX_FORMAT_D32_FLOAT || f == TEX_FORMAT_D24_UNORM_S8_UINT || f == TEX_FORMAT_D16_UNORM;
}

static void create_image(const BareGpuImage *im) {
    Texture *t = texture_slot(im->id);
    if (!t) return;
    release_texture(t);
    bool depth = im->format == BARE_DEPTH;
    BIND_FLAGS bind = BIND_SHADER_RESOURCE | (im->renderable ? BIND_RENDER_TARGET : 0) |
                      (im->storage && !depth ? BIND_UNORDERED_ACCESS : 0);
    TEXTURE_FORMAT f = depth ? depth_format(&bind) : image_format(im->format, im->renderable, im->storage);
    if (f == TEX_FORMAT_UNKNOWN) {
        SDL_Log("bare: no supported texture format for image %u (format %d)", (unsigned)im->id, (int)im->format);
        return;
    }
    Uint32 levels = 1;
    if (im->mipmaps && !depth)
        while ((im->width >> levels) > 0 || (im->height >> levels) > 0) levels++;
    if (!depth && !im->renderable && (im->srgb || levels > 1)) {   /* bare_texture; mips are generated */
        TEXTURE_FORMAT want = im->srgb ? TEX_FORMAT_RGBA8_UNORM_SRGB : TEX_FORMAT_RGBA8_UNORM;
        BIND_FLAGS b = BIND_SHADER_RESOURCE | (levels > 1 ? BIND_RENDER_TARGET : 0);
        if (format_ok(want, b)) f = want, bind = b;
        else levels = 1;
    }
    if (!make_texture(t, im->width, im->height, f, bind, levels, levels > 1)) {
        SDL_Log("bare: creating a %dx%d image failed", im->width, im->height);
        return;
    }
    ISampler *s = dg.samplers[(im->nearest || depth ? 2 : 0) + (im->repeat ? 1 : 0)];
    if (levels > 1 && !im->nearest) s = dg.mip_samplers[im->repeat ? 1 : 0];
    set_sampler(t, s);
    if (depth) {   /* depth starts far */
        IDeviceContext_SetRenderTargets(dg.ctx, 0, NULL, t->dsv, TRANSITION);
        IDeviceContext_ClearDepthStencil(dg.ctx, t->dsv, CLEAR_DEPTH_FLAG, 1.0f, 0, TRANSITION);
    } else if (im->renderable) {   /* canvases start transparent black */
        static const float zero[4] = { 0, 0, 0, 0 };
        IDeviceContext_SetRenderTargets(dg.ctx, 1, &t->rtv, NULL, TRANSITION);
        IDeviceContext_ClearRenderTarget(dg.ctx, t->rtv, zero, TRANSITION);
        if (levels > 1) IDeviceContext_GenerateMips(dg.ctx, t->srv);
    }
}

static void upload_image(const BareGpuImage *im) {
    Texture *t = texture_at(im->id);
    if (!t || t->w != im->width || t->h != im->height || !im->pixels) return;
    update_region(t->tex, 0, 0, t->w, t->h, im->pixels, t->w * 4);
    if (t->levels > 1) IDeviceContext_GenerateMips(dg.ctx, t->srv);
}

/* ---- canvas shaders, passes and draws ------------------------------------------- */

static UserShader *shader_slot(Uint32 id) {
    if (!grow((void **)&dg.shaders, &dg.shader_cap, id + 1, sizeof(UserShader))) return NULL;
    return &dg.shaders[id];
}

static void destroy_shader(Uint32 id) {
    if (id >= dg.shader_cap) return;
    UserShader *u = &dg.shaders[id];
    for (int k = 0; k < u->pipe_count; k++) release_pipe(&u->pipes[k].pipe);
    RELEASE(u->cs.srb);
    RELEASE(u->cs.pso);
    RELEASE(u->fs);
    RELEASE(u->vs[0]);
    RELEASE(u->vs[1]);
    memset(u, 0, sizeof *u);
}

static void create_compute(UserShader *u, const BareShaderCode *c);

static void create_shader(const BareGpuShader *sh) {
    if (!shader_slot(sh->id)) return;
    destroy_shader(sh->id);
    const BareShaderCode *c = sh->code;
    UserShader *u = &dg.shaders[sh->id];
    if (c->compute) {
        create_compute(u, c);
        return;
    }
    bool program = c->vert_spirv[0] != NULL;
    u->fs = make_shader(SHADER_TYPE_PIXEL, c->spirv, c->spirv_size, "canvas.frag");
    u->no_uv = c->no_uv != 0;
    u->vert_samplers = program ? c->vert_samplers : 0;
    for (int k = 0; program && u->fs && k < 2; k++) {
        u->vs[k] = make_shader(SHADER_TYPE_VERTEX, c->vert_spirv[k], c->vert_spirv_size[k], "canvas.vert");
        if (!u->vs[k]) RELEASE(u->fs);   /* a program without its vertex half can't draw */
    }
}

static COMPARISON_FUNCTION compare_op(BareDepthTest t) {
    switch (t) {
    case BARE_DEPTH_LESS_EQUAL: return COMPARISON_FUNC_LESS_EQUAL;
    case BARE_DEPTH_GREATER: return COMPARISON_FUNC_GREATER;
    case BARE_DEPTH_GREATER_EQUAL: return COMPARISON_FUNC_GREATER_EQUAL;
    case BARE_DEPTH_EQUAL: return COMPARISON_FUNC_EQUAL;
    case BARE_DEPTH_ALWAYS: return COMPARISON_FUNC_ALWAYS;
    default: return COMPARISON_FUNC_LESS;
    }
}

static Pipe *pass_pipeline(UserShader *u, const TEXTURE_FORMAT *formats, int n, TEXTURE_FORMAT zformat,
                           const BareGpuPass *op, bool draw) {
    BareBlend blend = op->blend;
    int vsize = draw ? op->vertex_size : 0, isize = draw ? op->instance_size : 0;
    bool strip = draw && op->strip, flip = draw && op->flip;
    bool zon = zformat != TEX_FORMAT_UNKNOWN;
    bool zwrite = zon && op->depth_write;
    BareDepthTest ztest = zon ? op->depth_test : BARE_DEPTH_LESS;
    for (int k = 0; k < u->pipe_count; k++) {
        PassPipeline *pp = &u->pipes[k];
        if (pp->targets == n && pp->blend == blend && pp->vertex_size == vsize && pp->instance_size == isize &&
            pp->strip == strip && pp->flip == flip && pp->depth_format == zformat && pp->depth_test == ztest &&
            pp->depth_write == zwrite && !memcmp(pp->formats, formats, (size_t)n * sizeof *formats))
            return &pp->pipe;
    }
    if (u->pipe_count == MAX_PASS_PIPELINES) {
        SDL_Log("bare: canvas shader exceeded %d pipeline variants", MAX_PASS_PIPELINES);
        return NULL;
    }
    GraphicsPipelineStateCreateInfo ci;
    pipeline_base(&ci, draw ? "bare draw" : "bare pass");
    GraphicsPipelineDesc *g = &ci.GraphicsPipeline;
    g->PrimitiveTopology = strip ? PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    g->RasterizerDesc.ScissorEnable = False;
    /* A draw's attributes: vec4 slots, the vertex's (buffer 0) then the instance's (the next buffer). */
    LayoutElement el[32];
    Uint32 na = 0, nb = 0;
    for (int k = 0; k < 2; k++) {
        int size = k == 0 ? vsize : isize;
        if (size <= 0) continue;
        for (int a = 0; a < size / 16 && na < 32; a++, na++) {
            bare__dg_layout_element(&el[na]);
            el[na].InputIndex = na;
            el[na].BufferSlot = nb;
            el[na].NumComponents = 4;
            el[na].ValueType = VT_FLOAT32;
            el[na].IsNormalized = False;
            el[na].RelativeOffset = (Uint32)a * 16;
            el[na].Stride = (Uint32)size;
            el[na].Frequency = k == 0 ? INPUT_ELEMENT_FREQUENCY_PER_VERTEX : INPUT_ELEMENT_FREQUENCY_PER_INSTANCE;
        }
        nb++;
    }
    g->InputLayout.LayoutElements = na ? el : NULL;
    g->InputLayout.NumElements = na;
    g->NumRenderTargets = (Uint8)n;
    for (int i = 0; i < n; i++) {
        g->RTVFormats[i] = formats[i];
        blend_mode(&g->BlendDesc.RenderTargets[i], blend);
    }
    g->BlendDesc.IndependentBlendEnable = False;
    if (zon) {
        g->DSVFormat = zformat;
        g->DepthStencilDesc.DepthEnable = True;
        g->DepthStencilDesc.DepthWriteEnable = zwrite;
        g->DepthStencilDesc.DepthFunc = compare_op(ztest);
    }
    ci.pVS = draw ? u->vs[flip] : dg.pass_vs[u->no_uv];
    ci.pPS = u->fs;
    PassPipeline *pp = &u->pipes[u->pipe_count];
    memset(pp, 0, sizeof *pp);
    IRenderDevice_CreateGraphicsPipelineState(dg.device, &ci, &pp->pipe.pso);
    if (!pp->pipe.pso) {
        SDL_Log("bare: canvas pass pipeline failed");
        return NULL;
    }
    bind_names(&pp->pipe);
    u->pipe_count++;
    memcpy(pp->formats, formats, (size_t)n * sizeof *formats);
    pp->targets = n;
    pp->blend = blend;
    pp->vertex_size = vsize, pp->instance_size = isize;
    pp->strip = strip, pp->flip = flip;
    pp->depth_format = zformat, pp->depth_test = ztest, pp->depth_write = zwrite;
    return &pp->pipe;
}

static void write_uniforms(int vertex, const void *data, int size) {
    if (size <= 0 || !data) return;
    void *dst = NULL;
    IDeviceContext_MapBuffer(dg.ctx, dg.ub[vertex], MAP_WRITE, MAP_FLAG_DISCARD, &dst);
    if (!dst) return;
    memcpy(dst, data, (size_t)SDL_min(size, UB_SIZE));
    IDeviceContext_UnmapBuffer(dg.ctx, dg.ub[vertex], MAP_WRITE);
}

static Uint32 draw_bytes(const BareGpuPass *p, int which) {
    Uint32 n = which == 0 ? (p->vertices ? (Uint32)p->vertex_size * (Uint32)p->vertex_count : 0)
                          : (p->instances ? (Uint32)p->instance_size * (Uint32)p->instance_count : 0);
    return (n + 15) & ~15u;
}

/* Every draw's vertex and instance data in one buffer, written once a frame. */
static bool stage_draws(const BareDrawList *list) {
    Uint32 total = 0, draws = 0;
    for (int i = 0; i < list->op_count; i++) {
        if (list->ops[i].kind != BARE_GPU_DRAW) continue;
        total += draw_bytes(&list->ops[i].as.pass, 0) + draw_bytes(&list->ops[i].as.pass, 1);
        draws++;
    }
    if (!total) return true;
    if (!grow((void **)&dg.draw_offsets, &dg.draw_offset_cap, draws * 2, sizeof *dg.draw_offsets)) return false;
    if (total > dg.draw_cap) {
        Uint32 cap = dg.draw_cap ? dg.draw_cap : 64 * 1024;
        while (cap < total) cap *= 2;
        RELEASE(dg.draw_buf);
        BufferDesc b;
        bare__dg_buffer(&b);
        b._DeviceObjectAttribs.Name = "bare draws";
        b.Size = cap;
        b.BindFlags = BIND_VERTEX_BUFFER;
        b.Usage = USAGE_DEFAULT;
        IRenderDevice_CreateBuffer(dg.device, &b, NULL, &dg.draw_buf);
        dg.draw_cap = dg.draw_buf ? cap : 0;
        if (!dg.draw_cap) return false;
    }
    Uint8 *staged = SDL_malloc(total);
    if (!staged) return false;
    Uint32 at = 0, d = 0;
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuPass *p = &list->ops[i].as.pass;
        if (list->ops[i].kind != BARE_GPU_DRAW) continue;
        for (int k = 0; k < 2; k++) {
            const void *src = k == 0 ? p->vertices : p->instances;
            Uint32 n = draw_bytes(p, k);
            dg.draw_offsets[d * 2 + (Uint32)k] = at;
            if (n) memset(staged + at, 0, n);
            if (src && n) memcpy(staged + at, src, k == 0 ? (size_t)p->vertex_size * (size_t)p->vertex_count
                                                           : (size_t)p->instance_size * (size_t)p->instance_count);
            at += n;
        }
        d++;
    }
    IDeviceContext_UpdateBuffer(dg.ctx, dg.draw_buf, 0, total, staged, TRANSITION);
    SDL_free(staged);
    return true;
}

static void update_mips(Texture *const *t, int nt) {
    for (int i = 0; i < nt; i++)
        if (t[i]->levels > 1) IDeviceContext_GenerateMips(dg.ctx, t[i]->srv);
}

/* Binds the inputs: each texture's view carries its sampler. */
static void bind_inputs(Pipe *pipe, int vertex, const Uint32 *ids, int n) {
    for (int i = 0; i < n && i < BARE_MAX_INPUTS; i++) {
        IShaderResourceVariable *var = pipe->tex[vertex][i];
        if (!var) continue;
        Texture *t = texture_at(ids[i]);
        ITextureView *view = t && t->srv ? t->srv : dg.white.srv;
        IShaderResourceVariable_Set(var, (IDeviceObject *)view, SET_SHADER_RESOURCE_FLAG_NONE);
    }
}

/* A pass (one triangle over the target) or a draw (`draw` >= 0: the frame's draw number). */
static void run_pass(const BareGpuPass *p, int draw) {
    if (p->shader >= dg.shader_cap || !dg.shaders[p->shader].fs) return;
    UserShader *u = &dg.shaders[p->shader];
    if (draw >= 0 && !u->vs[0]) return;
    Texture *t[BARE_MAX_TARGETS];
    TEXTURE_FORMAT formats[BARE_MAX_TARGETS];
    ITextureView *rtv[BARE_MAX_TARGETS];
    int nt = 0;
    for (int i = 0; i < BARE_MAX_TARGETS; i++) {
        Uint32 id = i == 0 ? p->target : p->extra_targets[i - 1];
        if (i > 0 && !id) continue;
        Texture *tx = texture_at(id);
        if (!tx || !tx->rtv) return;
        t[nt] = tx;
        rtv[nt] = tx->rtv;
        formats[nt++] = tx->dg_format;
    }
    Texture *z = NULL;
    if (draw >= 0 && p->depth) {
        z = texture_at(p->depth);
        if (!z || !is_depth(z->dg_format)) return;
    }
    Pipe *pipe = pass_pipeline(u, formats, nt, z ? z->dg_format : TEX_FORMAT_UNKNOWN, p, draw >= 0);
    if (!pipe) return;
    /* Bound (and the top level rebuilt if moved) before the targets: builds don't belong in a render pass. */
    for (int v = 0; v < 2; v++) {
        bool traces = pipe->rt[v][0] || pipe->rt[v][1] || pipe->rt[v][2] || pipe->rt[v][3];
        if (traces && !bare__dg_scene_bind(p->scene, pipe->rt[v])) {
            if (!dg.told_no_scene)
                SDL_Log("bare: a shader traces rays but its pass or draw has no live .scene (or the GPU can't "
                        "trace rays); skipped");
            dg.told_no_scene = true;
            return;
        }
    }

    IDeviceContext_SetRenderTargets(dg.ctx, (Uint32)nt, rtv, z ? z->dsv : NULL, TRANSITION);
    if (draw >= 0) {
        for (int i = 0; i < nt && p->clear; i++) IDeviceContext_ClearRenderTarget(dg.ctx, rtv[i], p->clear_color, TRANSITION);
        if (z && p->clear_depth)
            IDeviceContext_ClearDepthStencil(dg.ctx, z->dsv, CLEAR_DEPTH_FLAG, p->depth_clear, 0, TRANSITION);
        if (p->vertex_count <= 0) {   /* only clearing */
            update_mips(t, nt);
            return;
        }
    }
    IDeviceContext_SetPipelineState(dg.ctx, pipe->pso);
    int n = SDL_min(p->input_count, BARE_MAX_INPUTS);
    int nv = draw >= 0 ? SDL_min(u->vert_samplers, BARE_MAX_INPUTS) : 0;
    bind_inputs(pipe, 0, p->inputs, n);
    bind_inputs(pipe, 1, p->inputs, nv);
    if (p->params_size > 0) {
        write_uniforms(0, p->params, p->params_size);
        if (draw >= 0) write_uniforms(1, p->params, p->params_size);
    }
    IDeviceContext_CommitShaderResources(dg.ctx, pipe->srb, TRANSITION);
    DrawAttribs da;
    bare__dg_draw(&da);
    da.Flags = DRAW_FLAG_VERIFY_ALL;
    if (draw < 0) {
        da.NumVertices = 3;
    } else {
        IBuffer *vb[2];
        Uint64 off[2];
        Uint32 nb = 0;
        if (p->vertex_size > 0) vb[nb] = dg.draw_buf, off[nb++] = dg.draw_offsets[draw * 2];
        if (p->instance_size > 0) vb[nb] = dg.draw_buf, off[nb++] = dg.draw_offsets[draw * 2 + 1];
        if (nb) IDeviceContext_SetVertexBuffers(dg.ctx, 0, nb, vb, off, TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
        da.NumVertices = (Uint32)p->vertex_count;
        da.NumInstances = (Uint32)SDL_max(1, p->instance_count);
    }
    IDeviceContext_Draw(dg.ctx, &da);
    update_mips(t, nt);
}

/* ---- compute (bare_compute) ------------------------------------------------------ */

static ComputePipe *compute_pipe(Uint32 id) {
    return id < dg.shader_cap && dg.shaders[id].cs.pso ? &dg.shaders[id].cs : NULL;
}

static void create_compute(UserShader *u, const BareShaderCode *c) {
    IShader *cs = make_shader(SHADER_TYPE_COMPUTE, c->spirv, c->spirv_size, "compute");
    if (!cs) return;
    ComputePipelineStateCreateInfo ci;
    bare__dg_compute_pipeline(&ci);
    PipelineStateDesc *pso = &ci._PipelineStateCreateInfo.PSODesc;
    pso->_DeviceObjectAttribs.Name = "bare compute";
    pso->PipelineType = PIPELINE_TYPE_COMPUTE;
    pso->ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;
    ci.pCS = cs;
    IRenderDevice_CreateComputePipelineState(dg.device, &ci, &u->cs.pso);
    RELEASE(cs);
    if (!u->cs.pso) {
        SDL_Log("bare: compute pipeline failed");
        return;
    }
    IPipelineState_CreateShaderResourceBinding(u->cs.pso, &u->cs.srb, true);
    if (!u->cs.srb) {
        RELEASE(u->cs.pso);
        return;
    }
    char name[24];
    SHADER_TYPE st = SHADER_TYPE_COMPUTE;
    for (int i = 0; i < BARE_MAX_INPUTS; i++) {
        bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_TEXTURE, i);
        u->cs.tex[i] = IShaderResourceBinding_GetVariableByName(u->cs.srb, st, name);
    }
    /* Read-only buffers come after the inputs in set 0; outputs, then read-write buffers, in set 1. */
    for (int i = 0; i < BARE_MAX_STORAGE; i++) {
        bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_STORAGE, c->samplers + i);
        u->cs.ro[i] = IShaderResourceBinding_GetVariableByName(u->cs.srb, st, name);
        bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_IMAGE, i);
        u->cs.img[i] = IShaderResourceBinding_GetVariableByName(u->cs.srb, st, name);
        bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_RW_STORAGE, c->outputs + i);
        u->cs.rw[i] = IShaderResourceBinding_GetVariableByName(u->cs.srb, st, name);
    }
    bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_BLOCK, 0);
    IShaderResourceVariable *ub = IShaderResourceBinding_GetVariableByName(u->cs.srb, st, name);
    if (ub) IShaderResourceVariable_Set(ub, (IDeviceObject *)dg.ub[0], SET_SHADER_RESOURCE_FLAG_NONE);
}

static IBuffer **buffer_at(Uint32 id) { return id < dg.buffer_cap && dg.buffers[id] ? &dg.buffers[id] : NULL; }

static void buffer_op(const BareGpuOp *op) {
    const BareGpuBuffer *b = &op->as.buffer;
    if (op->kind == BARE_GPU_BUFFER_CREATE) {
        if (!grow((void **)&dg.buffers, &dg.buffer_cap, b->id + 1, sizeof *dg.buffers)) return;
        RELEASE(dg.buffers[b->id]);
        BufferDesc d;
        bare__dg_buffer(&d);
        d._DeviceObjectAttribs.Name = "bare buffer";
        d.Size = (Uint64)b->size;
        d.BindFlags = BIND_SHADER_RESOURCE | BIND_UNORDERED_ACCESS;
        d.Usage = USAGE_DEFAULT;
        d.Mode = BUFFER_MODE_STRUCTURED;
        d.ElementByteStride = 4;
        void *zeros = b->data ? NULL : SDL_calloc(1, (size_t)b->size);
        BufferData init;
        bare__dg_buffer_data(&init);
        init.pData = b->data ? b->data : zeros;
        init.DataSize = (Uint64)b->size;
        IRenderDevice_CreateBuffer(dg.device, &d, init.pData ? &init : NULL, &dg.buffers[b->id]);
        SDL_free(zeros);
        if (!dg.buffers[b->id]) SDL_Log("bare: creating a %d-byte buffer failed", b->size);
    } else if (op->kind == BARE_GPU_BUFFER_UPDATE) {
        IBuffer **buf = buffer_at(b->id);
        if (buf && b->data) IDeviceContext_UpdateBuffer(dg.ctx, *buf, (Uint64)b->offset, (Uint64)b->size, b->data, TRANSITION);
    } else {
        IBuffer **buf = buffer_at(b->id);
        if (buf) RELEASE(*buf);
    }
}

static void run_compute(const BareGpuCompute *c) {
    ComputePipe *cp = compute_pipe(c->shader);
    if (!cp) return;
    Texture *mipped[BARE_MAX_STORAGE];
    int nm = 0;
    for (int i = 0; i < c->output_count; i++) {
        Texture *t = texture_at(c->outputs[i]);
        if (!t || !t->uav) return;
        if (cp->img[i]) IShaderResourceVariable_Set(cp->img[i], (IDeviceObject *)t->uav, SET_SHADER_RESOURCE_FLAG_NONE);
        if (t->levels > 1) mipped[nm++] = t;
    }
    for (int i = 0; i < c->buffer_count; i++) {
        IBuffer **b = buffer_at(c->buffers[i]);
        if (!b) return;
        if (cp->ro[i])
            IShaderResourceVariable_Set(cp->ro[i], (IDeviceObject *)IBuffer_GetDefaultView(*b, BUFFER_VIEW_SHADER_RESOURCE),
                                        SET_SHADER_RESOURCE_FLAG_NONE);
    }
    for (int i = 0; i < c->rw_buffer_count; i++) {
        IBuffer **b = buffer_at(c->rw_buffers[i]);
        if (!b) return;
        if (cp->rw[i])
            IShaderResourceVariable_Set(cp->rw[i], (IDeviceObject *)IBuffer_GetDefaultView(*b, BUFFER_VIEW_UNORDERED_ACCESS),
                                        SET_SHADER_RESOURCE_FLAG_NONE);
    }
    for (int i = 0; i < c->input_count && i < BARE_MAX_INPUTS; i++) {
        if (!cp->tex[i]) continue;
        Texture *t = texture_at(c->inputs[i]);
        ITextureView *view = t && t->srv ? t->srv : dg.white.srv;
        IShaderResourceVariable_Set(cp->tex[i], (IDeviceObject *)view, SET_SHADER_RESOURCE_FLAG_NONE);
    }
    if (c->params_size > 0) write_uniforms(0, c->params, c->params_size);
    IDeviceContext_SetPipelineState(dg.ctx, cp->pso);
    IDeviceContext_CommitShaderResources(dg.ctx, cp->srb, TRANSITION);
    DispatchComputeAttribs da;
    bare__dg_dispatch_compute(&da);
    da.ThreadGroupCountX = (Uint32)c->groups[0];
    da.ThreadGroupCountY = (Uint32)c->groups[1];
    da.ThreadGroupCountZ = (Uint32)c->groups[2];
    IDeviceContext_DispatchCompute(dg.ctx, &da);
    update_mips(mipped, nm);
}

/* ---- reading canvases back (bare_canvas_read) ------------------------------------------ */

static void copy_region(ITexture *from, ITexture *to, int x0, int y0, int x1, int y1);

static bool read_format(TEXTURE_FORMAT f, BareFormat *format, int *bytes) {
    switch (f) {
    case TEX_FORMAT_RGBA8_UNORM: case TEX_FORMAT_RGBA8_UNORM_SRGB: *format = BARE_RGBA8, *bytes = 4; return true;
    case TEX_FORMAT_R16_FLOAT: *format = BARE_R16F, *bytes = 2; return true;
    case TEX_FORMAT_RG16_FLOAT: *format = BARE_RG16F, *bytes = 4; return true;
    case TEX_FORMAT_RGBA16_FLOAT: *format = BARE_RGBA16F, *bytes = 8; return true;
    case TEX_FORMAT_RGBA32_FLOAT: *format = BARE_RGBA32F, *bytes = 16; return true;
    default: return false;
    }
}

static int staging_for(Uint32 w, Uint32 h, TEXTURE_FORMAT f) {
    for (Uint32 i = 0; i < dg.staging_count; i++) {
        StagingTex *s = &dg.stagings[i];
        if (!s->busy && s->w == w && s->h == h && s->format == f) return (int)i;
    }
    if (!grow((void **)&dg.stagings, &dg.staging_alloc, dg.staging_count + 1, sizeof *dg.stagings)) return -1;
    TextureDesc d;
    bare__dg_texture(&d);
    d._DeviceObjectAttribs.Name = "bare canvas read";
    d.Type = RESOURCE_DIM_TEX_2D;
    d.Width = w;
    d.Height = h;
    d.Format = f;
    d.Usage = USAGE_STAGING;
    d.CPUAccessFlags = CPU_ACCESS_READ;
    ITexture *tex = NULL;
    IRenderDevice_CreateTexture(dg.device, &d, NULL, &tex);
    if (!tex) return -1;
    dg.stagings[dg.staging_count] = (StagingTex){ .tex = tex, .w = w, .h = h, .format = f };
    return (int)dg.staging_count++;
}

/* Copies the canvas where the app called it; deliver_reads() hands the pixels over. */
static void record_read(const BareGpuRead *r) {
    if (!grow((void **)&dg.reads, &dg.read_alloc, dg.read_count + 1, sizeof *dg.reads)) {
        r->done(r->user, &(BarePixels){ 0 });
        return;
    }
    PendingRead *p = &dg.reads[dg.read_count++];
    memset(p, 0, sizeof *p);
    p->read = *r;
    p->staging = -1;
    Texture *t = texture_at(r->image);
    BareFormat format;
    int bytes;
    if (!t || !read_format(t->dg_format, &format, &bytes)) return;
    int s = staging_for((Uint32)t->w, (Uint32)t->h, t->dg_format);
    if (s < 0) return;
    dg.stagings[s].busy = true;
    copy_region(t->tex, dg.stagings[s].tex, 0, 0, t->w, t->h);
    p->staging = s;
    p->pixels = (BarePixels){ .width = t->w, .height = t->h, .pitch = t->w * bytes, .format = format };
}

/* Waits for the GPU and hands every read of the frame to its `done`, in call order. */
static void deliver_reads(void) {
    Uint32 n = dg.read_count;
    if (!n) return;
    dg.read_count = 0;
    IDeviceContext_Flush(dg.ctx);
    IDeviceContext_WaitForIdle(dg.ctx);
    for (Uint32 i = 0; i < n; i++) {
        PendingRead *p = &dg.reads[i];
        BarePixels px = { 0 };
        MappedTextureSubresource m;
        memset(&m, 0, sizeof m);
        ITexture *tex = p->staging >= 0 ? dg.stagings[p->staging].tex : NULL;
        if (tex) IDeviceContext_MapTextureSubresource(dg.ctx, tex, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, NULL, &m);
        if (m.pData) {
            px = p->pixels;
            px.pixels = m.pData;
            px.pitch = (int)m.Stride;
        }
        p->read.done(p->read.user, &px);
        if (m.pData) IDeviceContext_UnmapTextureSubresource(dg.ctx, tex, 0, 0);
        if (p->staging >= 0) dg.stagings[p->staging].busy = false;
    }
}

static void run_ops(const BareDrawList *list) {
    bare__dg_scenes_frame();
    bool drawable = stage_draws(list);
    int draws = 0;
    for (int i = 0; i < list->op_count; i++) {
        const BareGpuOp *op = &list->ops[i];
        switch (op->kind) {
        case BARE_GPU_IMAGE_CREATE: create_image(&op->as.image); break;
        case BARE_GPU_IMAGE_UPLOAD: upload_image(&op->as.image); break;
        case BARE_GPU_IMAGE_DESTROY:
            if (op->as.image.id < dg.texture_cap) release_texture(&dg.textures[op->as.image.id]);
            break;
        case BARE_GPU_SHADER_CREATE: create_shader(&op->as.shader); break;
        case BARE_GPU_SHADER_DESTROY: destroy_shader(op->as.shader.id); break;
        case BARE_GPU_PASS: run_pass(&op->as.pass, -1); break;
        case BARE_GPU_DRAW:
            if (drawable) run_pass(&op->as.pass, draws);
            draws++;
            break;
        case BARE_GPU_SCENE_CREATE: case BARE_GPU_SCENE_MOVE: case BARE_GPU_SCENE_DESTROY:
            bare__dg_scene_op(op);
            break;
        case BARE_GPU_BUFFER_CREATE: case BARE_GPU_BUFFER_UPDATE: case BARE_GPU_BUFFER_DESTROY: buffer_op(op); break;
        case BARE_GPU_COMPUTE: run_compute(&op->as.compute); break;
        case BARE_GPU_READ: record_read(&op->as.read); break;
        }
    }
}

/* ---- the frame ---------------------------------------------------------------------- */

static bool upload_instances(void) {
    if (!dg.instance_count) return true;
    if (dg.instance_count > dg.instance_cap) {
        Uint32 cap = dg.instance_cap ? dg.instance_cap : 1024;
        while (cap < dg.instance_count) cap *= 2;
        RELEASE(dg.instance_buf);
        BufferDesc b;
        bare__dg_buffer(&b);
        b._DeviceObjectAttribs.Name = "bare instances";
        b.Size = (Uint64)cap * sizeof(Instance);
        b.BindFlags = BIND_VERTEX_BUFFER;
        b.Usage = USAGE_DEFAULT;
        IRenderDevice_CreateBuffer(dg.device, &b, NULL, &dg.instance_buf);
        dg.instance_cap = dg.instance_buf ? cap : 0;
        if (!dg.instance_cap) return false;
    }
    IDeviceContext_UpdateBuffer(dg.ctx, dg.instance_buf, 0, (Uint64)dg.instance_count * sizeof(Instance), dg.instances,
                                TRANSITION);
    return true;
}

/* The frame is drawn straight into the swap chain's buffer (`scene` borrows
 * it): Diligent's swap chains can be copied from but not into, and copying
 * from it is all glass and captures need. The backdrop is kept until resize. */
static bool ensure_targets(Uint32 w, Uint32 h) {
    if (dg.backdrop.tex && ((Uint32)dg.backdrop.w != w || (Uint32)dg.backdrop.h != h)) release_texture(&dg.backdrop);
    if (dg.glass_count && !dg.backdrop.tex) {
        Uint32 levels = 1;
        while ((SDL_max(w, h) >> levels) > 0) levels++;
        if (make_texture(&dg.backdrop, (int)w, (int)h, dg.format, BIND_RENDER_TARGET | BIND_SHADER_RESOURCE, levels, true))
            set_sampler(&dg.backdrop, dg.mip_sampler);
    }
    return !dg.glass_count || dg.backdrop.tex;
}

static void copy_region(ITexture *from, ITexture *to, int x0, int y0, int x1, int y1) {
    Box box;
    bare__dg_box(&box);
    box.MinX = (Uint32)x0;
    box.MinY = (Uint32)y0;
    box.MaxX = (Uint32)x1;
    box.MaxY = (Uint32)y1;
    CopyTextureAttribs c;
    bare__dg_copy_texture(&c);
    c.pSrcTexture = from;
    c.pSrcBox = &box;
    c.SrcTextureTransitionMode = TRANSITION;
    c.pDstTexture = to;
    c.DstX = (Uint32)x0;
    c.DstY = (Uint32)y0;
    c.DstTextureTransitionMode = TRANSITION;
    IDeviceContext_CopyTexture(dg.ctx, &c);
}

/* Only the part of the scene a glass draw can sample (see renderer_sdl3gpu.c). */
static void copy_backdrop(const GlassDraw *g, Uint32 w, Uint32 h) {
    const float *b = g->vert.bounds;
    float reach = g->frag.p0[2] * 2.0f * SDL_max(g->frag.p0[3], 1.0f) + g->frag.p1[0] * 8.0f + 48.0f;
    float zoom = g->frag.p2[1] > 1.0f ? g->frag.p2[1] : 1.0f;
    reach += (zoom - 1.0f) * SDL_max(b[2], b[3]);
    int x0 = SDL_max((int)(b[0] - reach), 0), y0 = SDL_max((int)(b[1] - reach), 0);
    int x1 = SDL_min((int)(b[0] + b[2] + reach) + 1, (int)w), y1 = SDL_min((int)(b[1] + b[3] + reach) + 1, (int)h);
    if (x1 > x0 && y1 > y0) copy_region(dg.scene.tex, dg.backdrop.tex, x0, y0, x1, y1);
}

static void scene_target(bool clear, BareColorF c) {
    IDeviceContext_SetRenderTargets(dg.ctx, 1, &dg.scene.rtv, NULL, TRANSITION);
    if (clear) {
        float rgba[4] = { c.r, c.g, c.b, c.a };
        IDeviceContext_ClearRenderTarget(dg.ctx, dg.scene.rtv, rgba, TRANSITION);
    }
}

static void read_back(Uint32 w, Uint32 h) {
    if (!dg.staging || dg.staging_w != w || dg.staging_h != h) {
        RELEASE(dg.staging);
        TextureDesc d;
        bare__dg_texture(&d);
        d._DeviceObjectAttribs.Name = "bare capture";
        d.Type = RESOURCE_DIM_TEX_2D;
        d.Width = w;
        d.Height = h;
        d.Format = dg.format;
        d.Usage = USAGE_STAGING;
        d.CPUAccessFlags = CPU_ACCESS_READ;
        IRenderDevice_CreateTexture(dg.device, &d, NULL, &dg.staging);
        dg.staging_w = w, dg.staging_h = h;
        if (!dg.staging) return;
    }
    copy_region(dg.scene.tex, dg.staging, 0, 0, (int)w, (int)h);
    IDeviceContext_WaitForIdle(dg.ctx);
    MappedTextureSubresource m;
    memset(&m, 0, sizeof m);
    IDeviceContext_MapTextureSubresource(dg.ctx, dg.staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, NULL, &m);
    if (!m.pData) return;
    bool bgra = dg.format == TEX_FORMAT_BGRA8_UNORM;
    if (dg.capture_path) {
        SDL_Surface *s = SDL_CreateSurfaceFrom((int)w, (int)h, bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32,
                                               m.pData, (int)m.Stride);
        if (s) {
            if (!SDL_SaveBMP(s, dg.capture_path)) SDL_Log("bare: capture failed: %s", SDL_GetError());
            SDL_DestroySurface(s);
        }
    }
    if (dg.sink) dg.sink(dg.sink_user, m.pData, (int)w, (int)h, (int)m.Stride, bgra);
    IDeviceContext_UnmapTextureSubresource(dg.ctx, dg.staging, 0, 0);
}

static void read_frames(void *self, BareFrameSink sink, void *user) {
    (void)self;
    dg.sink = sink;
    dg.sink_user = user;
}

static bool render(void *self, const BareDrawList *list, unsigned flags) {
    (void)self; (void)flags;   /* one window: always drawn, always waited for */
    build(list);
    run_ops(list);   /* images, shaders and canvas passes, in the app's call order */
    apply_uploads(list);
    bool have_instances = upload_instances();

    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(dg.window, &pw, &ph);
    if (pw <= 0 || ph <= 0) {   /* minimised: nothing to draw into */
        IDeviceContext_Flush(dg.ctx);
        deliver_reads();
        return true;
    }
    const SwapChainDesc *sd = ISwapChain_GetDesc(dg.swap);
    if (sd->Width != (Uint32)pw || sd->Height != (Uint32)ph)
        ISwapChain_Resize(dg.swap, (Uint32)pw, (Uint32)ph, SURFACE_TRANSFORM_OPTIMAL);
    Uint32 sw = ISwapChain_GetDesc(dg.swap)->Width, sh = ISwapChain_GetDesc(dg.swap)->Height;
    ITextureView *back = ISwapChain_GetCurrentBackBufferRTV(dg.swap);
    if (!back || !ensure_targets(sw, sh)) {
        deliver_reads();
        return true;
    }
    dg.scene.rtv = back;
    dg.scene.tex = ITextureView_GetTexture(back);

    float viewport[4] = { (float)sw, (float)sh, 0, 0 };
    scene_target(true, list->clear);
    bool bound = false;
    for (Uint32 i = 0; i < dg.batch_count; i++) {
        const Batch *b = &dg.batches[i];
        if (b->scissor.right <= b->scissor.left || b->scissor.bottom <= b->scissor.top) continue;
        if (b->glass >= 0) {
            /* Snapshot what's behind the glass, with blurred levels for frost. */
            const GlassDraw *g = &dg.glass_draws[b->glass];
            copy_backdrop(g, sw, sh);
            IDeviceContext_GenerateMips(dg.ctx, dg.backdrop.srv);
            scene_target(false, list->clear);
            bound = false;
            IDeviceContext_SetPipelineState(dg.ctx, dg.glass.pso);
            write_uniforms(1, &g->vert, sizeof g->vert);
            write_uniforms(0, &g->frag, sizeof g->frag);
            if (dg.glass.tex[0][0]) IShaderResourceVariable_Set(dg.glass.tex[0][0], (IDeviceObject *)dg.backdrop.srv,
                                                                SET_SHADER_RESOURCE_FLAG_NONE);
            IDeviceContext_CommitShaderResources(dg.ctx, dg.glass.srb, TRANSITION);
            IDeviceContext_SetScissorRects(dg.ctx, 1, &b->scissor, sw, sh);
            DrawAttribs da;
            bare__dg_draw(&da);
            da.NumVertices = 4;
            IDeviceContext_Draw(dg.ctx, &da);
            continue;
        }
        if (!have_instances) continue;
        if (!bound) {
            IDeviceContext_SetPipelineState(dg.ctx, dg.ui.pso);
            write_uniforms(1, viewport, sizeof viewport);
            bound = true;
        }
        Texture *t = texture_at(b->texture);
        ITextureView *view = t && t->srv ? t->srv : dg.white.srv;
        if (dg.ui.tex[0][0]) IShaderResourceVariable_Set(dg.ui.tex[0][0], (IDeviceObject *)view, SET_SHADER_RESOURCE_FLAG_NONE);
        IDeviceContext_CommitShaderResources(dg.ctx, dg.ui.srb, TRANSITION);
        Uint64 offset = (Uint64)b->first * sizeof(Instance);
        IDeviceContext_SetVertexBuffers(dg.ctx, 0, 1, &dg.instance_buf, &offset, TRANSITION, SET_VERTEX_BUFFERS_FLAG_RESET);
        IDeviceContext_SetScissorRects(dg.ctx, 1, &b->scissor, sw, sh);
        DrawAttribs da;
        bare__dg_draw(&da);
        da.NumVertices = 4;
        da.NumInstances = b->count;
        IDeviceContext_Draw(dg.ctx, &da);
    }

    if (dg.capture_path || dg.sink) read_back(sw, sh);
    deliver_reads();
    memset(&dg.scene, 0, sizeof dg.scene);   /* borrowed */
    ISwapChain_Present(dg.swap, 1);
    return true;
}

static bool ray_tracing(void *self) {
    (void)self;
    return dg.ray_tracing;
}

BareRenderer bare__diligent_renderer(void) {
    BareRenderer r = { .self = &dg, .init = init, .render = render, .shutdown = shutdown_renderer,
                       .read_frames = read_frames, .ray_tracing = ray_tracing };
    return r;
}
