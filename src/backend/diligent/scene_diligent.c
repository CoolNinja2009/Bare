/* scene_diligent.c: see scene_diligent.h.
 *
 * Meshes are built once (prefer fast trace: scenes are traced every frame,
 * built rarely). A move only marks the scene; its top level is rebuilt when a
 * pass next binds it, so many moves in a frame cost one build. Buffers that
 * only feed builds are freed after them; Diligent keeps released objects alive
 * until the GPU is done with them, so nothing here waits. */
#include "scene_diligent.h"
#include "BottomLevelAS.h"
#include "TopLevelAS.h"
#include "BufferView.h"
#include <SDL3/SDL.h>
#include <string.h>

/* dg_defaults.cpp */
void bare__dg_buffer(BufferDesc *out);
void bare__dg_buffer_data(BufferData *out);
void bare__dg_blas_triangles(BLASTriangleDesc *out);
void bare__dg_blas(BottomLevelASDesc *out);
void bare__dg_tlas(TopLevelASDesc *out);
void bare__dg_blas_build_triangles(BLASBuildTriangleData *out);
void bare__dg_build_blas(BuildBLASAttribs *out);
void bare__dg_tlas_instance(TLASBuildInstanceData *out);
void bare__dg_build_tlas(BuildTLASAttribs *out);

#define TRANSITION RESOURCE_STATE_TRANSITION_MODE_TRANSITION
#define RELEASE(p) do { if (p) { IObject_Release(p); (p) = NULL; } } while (0)

typedef struct Scene {
    int             mesh_count;
    IBottomLevelAS **blas;
    float          (*transforms)[12];
    float          (*traced)[12];      /* what the last bind traced with */
    float          (*prev)[12];        /* last frame's: in `motion` */
    IBuffer        *motion;            /* per mesh, 3 vec4 rows of prev (binding 19) */
    bool            motion_dirty;
    char           (*names)[12];       /* TLAS instances must be named, uniquely */
    ITopLevelAS    *tlas;
    IBuffer        *triangles, *meshes;
    bool            dirty;             /* a mesh moved: rebuild the top level before tracing */
} Scene;

static struct {
    IRenderDevice  *device;
    IDeviceContext *ctx;
    bool            supported;
    Scene          *scenes;
    Uint32          cap;
} rt;

static IBuffer *make_buffer(const char *name, Uint64 size, BIND_FLAGS bind, const void *data, Uint32 stride) {
    BufferDesc d;
    bare__dg_buffer(&d);
    d._DeviceObjectAttribs.Name = name;
    d.Size = size;
    d.BindFlags = bind;
    d.Usage = USAGE_DEFAULT;
    if (stride) {
        d.Mode = BUFFER_MODE_STRUCTURED;
        d.ElementByteStride = stride;
    }
    BufferData init;
    bare__dg_buffer_data(&init);
    init.pData = data;
    init.DataSize = size;
    IBuffer *b = NULL;
    IRenderDevice_CreateBuffer(rt.device, &d, data ? &init : NULL, &b);
    if (!b) SDL_Log("bare: creating %s (%llu bytes) failed", name, (unsigned long long)size);
    return b;
}

bool bare__dg_scenes_init(IRenderDevice *device, IDeviceContext *ctx) {
    rt.device = device;
    rt.ctx = ctx;
    const GraphicsAdapterInfo *a = IRenderDevice_GetAdapterInfo(device);
    const RenderDeviceInfo *d = IRenderDevice_GetDeviceInfo(device);
    rt.supported = d->Features.RayTracing == DEVICE_FEATURE_STATE_ENABLED &&
                   (a->RayTracing.CapFlags & RAY_TRACING_CAP_FLAG_INLINE_RAY_TRACING);
    return rt.supported;
}

static Scene *scene_at(uint32_t id) {
    return id && id < rt.cap && rt.scenes[id].blas ? &rt.scenes[id] : NULL;
}

static void destroy(uint32_t id) {
    Scene *s = scene_at(id);
    if (!s) return;
    for (int k = 0; k < s->mesh_count; k++) RELEASE(s->blas[k]);
    RELEASE(s->tlas);
    RELEASE(s->triangles);
    RELEASE(s->meshes);
    RELEASE(s->motion);
    SDL_free(s->blas);
    SDL_free(s->transforms);
    SDL_free(s->traced);
    SDL_free(s->prev);
    SDL_free(s->names);
    memset(s, 0, sizeof *s);
}

void bare__dg_scenes_shutdown(void) {
    for (Uint32 i = 0; i < rt.cap; i++) destroy(i);
    SDL_free(rt.scenes);
    memset(&rt, 0, sizeof rt);
}

static Uint32 triangle_count(const BareMesh *m) {
    return (Uint32)(m->indices ? m->index_count : m->vertex_count) / 3;
}

static Uint32 vertex_index(const BareMesh *m, Uint32 i) { return m->indices ? m->indices[i] : i; }

static bool build_blas(Scene *s, int k, const BareMesh *m, IBuffer **scratch, Uint64 *scratch_size) {
    Uint32 tris = triangle_count(m);
    BLASTriangleDesc geo;
    bare__dg_blas_triangles(&geo);
    geo.GeometryName = "mesh";
    geo.MaxVertexCount = (Uint32)m->vertex_count;
    geo.VertexValueType = VT_FLOAT32;
    geo.VertexComponentCount = 3;
    geo.MaxPrimitiveCount = tris;
    geo.IndexType = m->indices ? VT_UINT32 : VT_UNDEFINED;
    BottomLevelASDesc desc;
    bare__dg_blas(&desc);
    desc._DeviceObjectAttribs.Name = "bare mesh";
    desc.pTriangles = &geo;
    desc.TriangleCount = 1;
    desc.Flags = RAYTRACING_BUILD_AS_PREFER_FAST_TRACE;
    IRenderDevice_CreateBLAS(rt.device, &desc, &s->blas[k]);
    if (!s->blas[k]) return false;

    Uint64 need = IBottomLevelAS_GetScratchBufferSizes(s->blas[k]).Build;
    if (need > *scratch_size) {
        RELEASE(*scratch);
        *scratch = make_buffer("bare scratch", need, BIND_RAY_TRACING, NULL, 0);
        *scratch_size = *scratch ? need : 0;
        if (!*scratch) return false;
    }
    IBuffer *vb = make_buffer("bare mesh vertices", (Uint64)m->vertex_count * 12, BIND_RAY_TRACING, m->positions, 0);
    IBuffer *ib = m->indices ? make_buffer("bare mesh indices", (Uint64)m->index_count * 4, BIND_RAY_TRACING,
                                           m->indices, 0) : NULL;
    bool ok = vb && (ib || !m->indices);
    if (ok) {
        BLASBuildTriangleData data;
        bare__dg_blas_build_triangles(&data);
        data.GeometryName = geo.GeometryName;
        data.pVertexBuffer = vb;
        data.VertexStride = 12;
        data.VertexCount = (Uint32)m->vertex_count;
        data.VertexValueType = VT_FLOAT32;
        data.VertexComponentCount = 3;
        data.PrimitiveCount = tris;
        data.pIndexBuffer = ib;
        data.IndexType = geo.IndexType;
        data.Flags = RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        BuildBLASAttribs b;
        bare__dg_build_blas(&b);
        b.pBLAS = s->blas[k];
        b.BLASTransitionMode = b.GeometryTransitionMode = b.ScratchBufferTransitionMode = TRANSITION;
        b.pTriangleData = &data;
        b.TriangleDataCount = 1;
        b.pScratchBuffer = *scratch;
        IDeviceContext_BuildBLAS(rt.ctx, &b);
    }
    RELEASE(vb);
    RELEASE(ib);
    return ok;
}

/* Per triangle: three positions and three normals, object space (shaders/bare_rt.glsl). */
static void fill_triangles(float *out, const BareMesh *m) {
    Uint32 tris = triangle_count(m);
    for (Uint32 t = 0; t < tris; t++, out += 24) {
        const float *p[3], *n[3];
        for (int v = 0; v < 3; v++) {
            Uint32 i = vertex_index(m, t * 3 + (Uint32)v);
            p[v] = m->positions + i * 3;
            n[v] = m->normals ? m->normals + i * 3 : NULL;
        }
        float e1[3], e2[3], fn[3];
        for (int c = 0; c < 3; c++) e1[c] = p[1][c] - p[0][c], e2[c] = p[2][c] - p[0][c];
        fn[0] = e1[1] * e2[2] - e1[2] * e2[1];
        fn[1] = e1[2] * e2[0] - e1[0] * e2[2];
        fn[2] = e1[0] * e2[1] - e1[1] * e2[0];
        for (int v = 0; v < 3; v++) {
            const float *nv = n[v] ? n[v] : fn;   /* the shader normalises */
            for (int c = 0; c < 3; c++) out[v * 4 + c] = p[v][c], out[12 + v * 4 + c] = nv[c];
            out[v * 4 + 3] = out[12 + v * 4 + 3] = 0;
        }
    }
}

static void create(const BareGpuScene *g) {
    if (!rt.supported || !g->meshes || g->mesh_count <= 0) return;
    if (g->id >= rt.cap) {
        Uint32 cap = rt.cap ? rt.cap : 8;
        while (cap <= g->id) cap *= 2;
        Scene *grown = SDL_realloc(rt.scenes, cap * sizeof *grown);
        if (!grown) return;
        memset(grown + rt.cap, 0, (cap - rt.cap) * sizeof *grown);
        rt.scenes = grown;
        rt.cap = cap;
    }
    destroy(g->id);
    Scene *s = &rt.scenes[g->id];
    int n = g->mesh_count;
    s->blas = SDL_calloc((size_t)n, sizeof *s->blas);
    s->transforms = SDL_malloc((size_t)n * sizeof *s->transforms);
    s->names = SDL_malloc((size_t)n * sizeof *s->names);
    s->traced = SDL_malloc((size_t)n * sizeof *s->traced);
    s->prev = SDL_malloc((size_t)n * sizeof *s->prev);
    if (!s->blas || !s->transforms || !s->names || !s->traced || !s->prev) {
        SDL_free(s->blas), SDL_free(s->transforms), SDL_free(s->names), SDL_free(s->traced), SDL_free(s->prev);
        memset(s, 0, sizeof *s);
        return;
    }
    s->mesh_count = n;
    Uint64 total = 0;
    Uint32 *mesh_info = SDL_calloc((size_t)n, 4 * sizeof *mesh_info);
    for (int k = 0; mesh_info && k < n; k++) {
        mesh_info[k * 4] = (Uint32)total;
        mesh_info[k * 4 + 1] = triangle_count(&g->meshes[k]);
        total += triangle_count(&g->meshes[k]);
        memcpy(s->transforms[k], g->meshes[k].transform, sizeof s->transforms[k]);
        memcpy(s->traced[k], s->transforms[k], sizeof s->traced[k]);   /* no motion on the first frame */
        memcpy(s->prev[k], s->transforms[k], sizeof s->prev[k]);
        SDL_snprintf(s->names[k], sizeof s->names[k], "%d", k);
    }
    float *tris = mesh_info ? SDL_malloc((size_t)total * 24 * sizeof *tris) : NULL;
    bool ok = tris != NULL;
    IBuffer *scratch = NULL;
    Uint64 scratch_size = 0;
    for (int k = 0; ok && k < n; k++) {
        fill_triangles(tris + (size_t)mesh_info[k * 4] * 24, &g->meshes[k]);
        ok = build_blas(s, k, &g->meshes[k], &scratch, &scratch_size);
    }
    if (ok) {
        s->triangles = make_buffer("bare scene triangles", total * 96, BIND_SHADER_RESOURCE, tris, 16);
        s->meshes = make_buffer("bare scene meshes", (Uint64)n * 16, BIND_SHADER_RESOURCE, mesh_info, 16);
        s->motion = make_buffer("bare scene motion", (Uint64)n * 48, BIND_SHADER_RESOURCE, s->prev, 16);
        ok = s->triangles && s->meshes && s->motion;
    }
    RELEASE(scratch);
    SDL_free(tris);
    SDL_free(mesh_info);
    if (!ok) {
        SDL_Log("bare: building scene %u failed", (unsigned)g->id);
        destroy(g->id);
        return;
    }
    s->dirty = true;   /* the top level is built when first traced */
}

/* Rebuilds the top level from the meshes' current transforms. */
static bool build_tlas(Scene *s) {
    if (!s->tlas) {
        TopLevelASDesc d;
        bare__dg_tlas(&d);
        d._DeviceObjectAttribs.Name = "bare scene";
        d.MaxInstanceCount = (Uint32)s->mesh_count;
        d.Flags = RAYTRACING_BUILD_AS_PREFER_FAST_TRACE;
        IRenderDevice_CreateTLAS(rt.device, &d, &s->tlas);
        if (!s->tlas) return false;
    }
    TLASBuildInstanceData *inst = SDL_malloc((size_t)s->mesh_count * sizeof *inst);
    if (!inst) return false;
    for (int k = 0; k < s->mesh_count; k++) {
        bare__dg_tlas_instance(&inst[k]);
        inst[k].InstanceName = s->names[k];
        inst[k].pBLAS = s->blas[k];
        memcpy(inst[k].Transform.data, s->transforms[k], sizeof inst[k].Transform.data);
        inst[k].CustomId = (Uint32)k;
    }
    IBuffer *ib = make_buffer("bare scene instances", (Uint64)s->mesh_count * TLAS_INSTANCE_DATA_SIZE,
                              BIND_RAY_TRACING, NULL, 0);
    IBuffer *scratch = make_buffer("bare scratch", ITopLevelAS_GetScratchBufferSizes(s->tlas).Build,
                                   BIND_RAY_TRACING, NULL, 0);
    bool ok = ib && scratch;
    if (ok) {
        BuildTLASAttribs b;
        bare__dg_build_tlas(&b);
        b.pTLAS = s->tlas;
        b.TLASTransitionMode = b.BLASTransitionMode = b.InstanceBufferTransitionMode = TRANSITION;
        b.ScratchBufferTransitionMode = TRANSITION;
        b.pInstances = inst;
        b.InstanceCount = (Uint32)s->mesh_count;
        b.pInstanceBuffer = ib;
        b.pScratchBuffer = scratch;
        IDeviceContext_BuildTLAS(rt.ctx, &b);
    }
    RELEASE(ib);
    RELEASE(scratch);
    SDL_free(inst);
    return ok;
}

void bare__dg_scene_op(const BareGpuOp *op) {
    const BareGpuScene *g = &op->as.scene;
    if (op->kind == BARE_GPU_SCENE_CREATE) create(g);
    else if (op->kind == BARE_GPU_SCENE_DESTROY) destroy(g->id);
    else if (op->kind == BARE_GPU_SCENE_MOVE) {
        Scene *s = scene_at(g->id);
        if (!s || g->mesh < 0 || g->mesh >= s->mesh_count) return;
        memcpy(s->transforms[g->mesh], g->transform, sizeof s->transforms[g->mesh]);
        s->dirty = true;
    }
}

void bare__dg_scenes_frame(void) {
    for (Uint32 i = 0; i < rt.cap; i++) {
        Scene *s = scene_at(i);
        if (!s || !memcmp(s->prev, s->traced, (size_t)s->mesh_count * sizeof *s->prev)) continue;
        memcpy(s->prev, s->traced, (size_t)s->mesh_count * sizeof *s->prev);
        s->motion_dirty = true;
    }
}

bool bare__dg_scene_bind(uint32_t id, IShaderResourceVariable *const vars[4]) {
    Scene *s = scene_at(id);
    if (!s) return false;
    if (s->dirty) {
        if (!build_tlas(s)) return false;
        s->dirty = false;
    }
    memcpy(s->traced, s->transforms, (size_t)s->mesh_count * sizeof *s->traced);
    if (s->motion_dirty) {   /* outside any render pass: binds come before targets are set */
        IDeviceContext_UpdateBuffer(rt.ctx, s->motion, 0, (Uint64)s->mesh_count * 48, s->prev, TRANSITION);
        s->motion_dirty = false;
    }
    IDeviceObject *objs[4] = {
        (IDeviceObject *)s->tlas,
        (IDeviceObject *)IBuffer_GetDefaultView(s->triangles, BUFFER_VIEW_SHADER_RESOURCE),
        (IDeviceObject *)IBuffer_GetDefaultView(s->meshes, BUFFER_VIEW_SHADER_RESOURCE),
        (IDeviceObject *)IBuffer_GetDefaultView(s->motion, BUFFER_VIEW_SHADER_RESOURCE),
    };
    for (int i = 0; i < 4; i++)
        if (vars[i]) IShaderResourceVariable_Set(vars[i], objs[i], SET_SHADER_RESOURCE_FLAG_NONE);
    return true;
}
