/* scene.c: triangles for ray queries (bare_scene, bare.h "Ray tracing").
 *
 * The core only checks and copies: each mesh's arrays go into the GPU queue
 * with it (offsets until bare__gpu_publish makes them pointers), so the app's
 * arrays can go as soon as bare_scene returns. A renderer that can't trace
 * rays ignores the ops. Indices are checked here because an index past the
 * vertices is undefined behaviour on the GPU, not an error. */
#include "internal.h"
#include <math.h>
#include <string.h>

#define MAX_MESHES (1 << 16)                 /* the instance id has 24 bits; this is plenty */
#define MAX_SCENE_BYTES ((int64_t)1 << 30)   /* positions + indices + normals, all meshes */

static const float identity[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };

const BareSceneRec *bare__scene(const BareContext *ctx, BareScene id) {
    if (!ctx || id == 0 || id > (uint32_t)ctx->shared->scene_count) return NULL;
    const BareSceneRec *r = &ctx->shared->scenes[id - 1];
    return r->alive ? r : NULL;
}

/* 12 floats, all 0 or NULL meaning identity; false if any isn't finite. */
static bool take_transform(float *out, const float *t) {
    bool zero = true;
    for (int i = 0; t && i < 12; i++) {
        if (!isfinite(t[i])) return false;
        zero &= t[i] == 0;
    }
    memcpy(out, zero ? identity : t, sizeof identity);
    return true;
}

static bool check_mesh(BareContext *ctx, int k, const BareMesh *m, int64_t *bytes) {
    if (!m->positions || m->vertex_count <= 0) {
        bare__log(ctx, "bare_scene: mesh %d has no vertices (.positions, .vertex_count)", k);
        return false;
    }
    if (m->indices ? (m->index_count <= 0 || m->index_count % 3) : m->vertex_count % 3) {
        bare__log(ctx, "bare_scene: mesh %d: %s must be a multiple of 3 (whole triangles)", k,
                  m->indices ? ".index_count" : ".vertex_count without .indices");
        return false;
    }
    for (int i = 0; m->indices && i < m->index_count; i++) {
        if (m->indices[i] >= (uint32_t)m->vertex_count) {
            bare__log(ctx, "bare_scene: mesh %d: index %d is %u, past its %d vertices", k, i,
                      (unsigned)m->indices[i], m->vertex_count);
            return false;
        }
    }
    float t[12];
    if (!take_transform(t, m->transform)) {
        bare__log(ctx, "bare_scene: mesh %d: .transform isn't finite", k);
        return false;
    }
    *bytes += (int64_t)m->vertex_count * 12 * (m->normals ? 2 : 1) + (m->indices ? (int64_t)m->index_count * 4 : 0);
    return true;
}

/* Copies an array into the queue and stores its offset in the queued mesh's field. */
static bool copy_array(BareContext *ctx, intptr_t meshes, int k, size_t field, const void *src, int64_t size) {
    if (!src) return true;
    intptr_t at = bare__gpu_data(ctx, src, (int)size);
    if (at < 0) return false;
    BareMesh *m = (BareMesh *)(ctx->shared->gpu_pending.data + (meshes - 1)) + k;   /* data may have moved: find it again */
    const void *offset = (const void *)at;
    memcpy((unsigned char *)m + field, &offset, sizeof offset);
    return true;
}

BareScene bare_scene(const BareMesh *meshes, int count) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__log(NULL, "bare_scene called before bare_window");
        return 0;
    }
    if (!meshes || count <= 0 || count > MAX_MESHES) {
        bare__log(ctx, "bare_scene: give 1 to %d meshes", MAX_MESHES);
        return 0;
    }
    int64_t bytes = 0;
    for (int k = 0; k < count; k++)
        if (!check_mesh(ctx, k, &meshes[k], &bytes)) return 0;
    if (bytes > MAX_SCENE_BYTES) {
        bare__log(ctx, "bare_scene: more than %d MB of triangles", (int)(MAX_SCENE_BYTES >> 20));
        return 0;
    }

    int index;
    if (ctx->shared->scene_count > 0 && ctx->shared->scene_free > 0) {
        index = ctx->shared->scene_free - 1;
        ctx->shared->scene_free = ctx->shared->scenes[index].next_free;
    } else {
        if (!bare__grow(&ctx->alloc, (void **)&ctx->shared->scenes, &ctx->shared->scene_cap, ctx->shared->scene_count + 1,
                        sizeof *ctx->shared->scenes))
            return 0;
        index = ctx->shared->scene_count++;
    }
    /* The meshes first (their pointers become offsets), then each one's arrays. */
    intptr_t at = bare__gpu_data(ctx, meshes, (int)((size_t)count * sizeof *meshes));
    bool ok = at > 0;
    for (int k = 0; ok && k < count; k++) {
        const BareMesh *m = &meshes[k];
        BareMesh *q = (BareMesh *)(ctx->shared->gpu_pending.data + (at - 1)) + k;
        q->positions = NULL, q->indices = NULL, q->normals = NULL;
        take_transform(q->transform, m->transform);
        ok = copy_array(ctx, at, k, offsetof(BareMesh, positions), m->positions, (int64_t)m->vertex_count * 12) &&
             copy_array(ctx, at, k, offsetof(BareMesh, indices), m->indices, (int64_t)m->index_count * 4) &&
             copy_array(ctx, at, k, offsetof(BareMesh, normals), m->normals, (int64_t)m->vertex_count * 12);
    }
    BareGpuOp *op = ok ? bare__gpu_op(ctx, BARE_GPU_SCENE_CREATE) : NULL;
    if (!op) {   /* out of memory, logged: the id goes back */
        ctx->shared->scenes[index] = (BareSceneRec){ .next_free = ctx->shared->scene_free };
        ctx->shared->scene_free = index + 1;
        return 0;
    }
    ctx->shared->scenes[index] = (BareSceneRec){ .mesh_count = count, .alive = true };
    op->as.scene.id = (uint32_t)(index + 1);
    op->as.scene.meshes = (const BareMesh *)at;
    op->as.scene.mesh_count = count;
    return (BareScene)(index + 1);
}

void bare_scene_move(BareScene scene, int mesh, const float *transform) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) return;
    const BareSceneRec *r = bare__scene(ctx, scene);
    if (!r) {
        bare__log(ctx, "bare_scene_move: scene %u isn't alive", (unsigned)scene);
        return;
    }
    if (mesh < 0 || mesh >= r->mesh_count) {
        bare__log(ctx, "bare_scene_move: mesh %d of %d", mesh, r->mesh_count);
        return;
    }
    float t[12];
    if (!take_transform(t, transform)) {
        bare__log(ctx, "bare_scene_move: the transform isn't finite");
        return;
    }
    BareGpuOp *op = bare__gpu_op(ctx, BARE_GPU_SCENE_MOVE);
    if (!op) return;
    op->as.scene.id = scene;
    op->as.scene.mesh = mesh;
    memcpy(op->as.scene.transform, t, sizeof t);
}

void bare_scene_free(BareScene scene) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || scene == 0) return;
    if (!bare__scene(ctx, scene)) {
        bare__log(ctx, "bare_scene_free: scene %u isn't alive (freed twice?)", (unsigned)scene);
        return;
    }
    BareGpuOp *op = bare__gpu_op(ctx, BARE_GPU_SCENE_DESTROY);
    if (op) op->as.scene.id = scene;
    BareSceneRec *r = &ctx->shared->scenes[scene - 1];
    r->alive = false;
    r->next_free = ctx->shared->scene_free;
    ctx->shared->scene_free = (int)scene;
}
