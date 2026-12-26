/* compute.c: storage buffers and compute dispatches (bare.h "Compute shaders").
 *
 * As gpu.c: the core checks what the app asks for and queues it in call order;
 * the renderer runs it. A dispatch's resources are packed in the order the
 * shader declares them, and checked here so a wrong one is a clear message,
 * not undefined behaviour on the GPU. */
#include "internal.h"
#include <string.h>

#define MAX_BUFFER (1 << 30)
#define MAX_PARAMS 4096
#define MAX_GROUPS 65535   /* what every API guarantees per dimension */

static const BareBufferRec *buffer_rec(const BareContext *ctx, BareBuffer id) {
    if (!ctx || id == 0 || id > (uint32_t)ctx->shared->buffer_count) return NULL;
    const BareBufferRec *r = &ctx->shared->buffers[id - 1];
    return r->alive ? r : NULL;
}

BareBuffer bare_buffer(int size, const void *data) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__log(NULL, "bare_buffer called before bare_window");
        return 0;
    }
    if (size <= 0 || size % 4 || size > MAX_BUFFER) {
        bare__log(ctx, "bare_buffer: size %d must be a multiple of 4 from 4 to %d bytes", size, MAX_BUFFER);
        return 0;
    }
    int index;
    if (ctx->shared->buffer_count > 0 && ctx->shared->buffer_free > 0) {
        index = ctx->shared->buffer_free - 1;
        ctx->shared->buffer_free = ctx->shared->buffers[index].next_free;
    } else {
        if (!bare__grow(&ctx->alloc, (void **)&ctx->shared->buffers, &ctx->shared->buffer_cap, ctx->shared->buffer_count + 1,
                        sizeof *ctx->shared->buffers))
            return 0;
        index = ctx->shared->buffer_count++;
    }
    intptr_t at = bare__gpu_data(ctx, data, size);
    BareGpuOp *op = at >= 0 ? bare__gpu_op(ctx, BARE_GPU_BUFFER_CREATE) : NULL;
    if (!op) {   /* out of memory, logged: the id goes back */
        ctx->shared->buffers[index] = (BareBufferRec){ .next_free = ctx->shared->buffer_free };
        ctx->shared->buffer_free = index + 1;
        return 0;
    }
    ctx->shared->buffers[index] = (BareBufferRec){ .size = size, .alive = true };
    op->as.buffer = (BareGpuBuffer){ .id = (uint32_t)(index + 1), .size = size, .data = (const void *)at };
    return (BareBuffer)(index + 1);
}

void bare_buffer_update(BareBuffer buffer, int offset, const void *data, int size) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) return;
    const BareBufferRec *r = buffer_rec(ctx, buffer);
    if (!r) {
        bare__log(ctx, "bare_buffer_update: buffer %u isn't alive", (unsigned)buffer);
        return;
    }
    if (!data || size <= 0 || offset < 0 || offset % 4 || size % 4 || size > r->size - offset) {
        bare__log(ctx, "bare_buffer_update: %d bytes at %d don't fit a %d-byte buffer (multiples of 4)", size,
                  offset, r->size);
        return;
    }
    intptr_t at = bare__gpu_data(ctx, data, size);
    BareGpuOp *op = at > 0 ? bare__gpu_op(ctx, BARE_GPU_BUFFER_UPDATE) : NULL;
    if (op) op->as.buffer = (BareGpuBuffer){ .id = buffer, .offset = offset, .size = size, .data = (const void *)at };
}

void bare_buffer_free(BareBuffer buffer) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || buffer == 0) return;
    if (!buffer_rec(ctx, buffer)) {
        bare__log(ctx, "bare_buffer_free: buffer %u isn't alive (freed twice?)", (unsigned)buffer);
        return;
    }
    BareGpuOp *op = bare__gpu_op(ctx, BARE_GPU_BUFFER_DESTROY);
    if (op) op->as.buffer.id = buffer;
    BareBufferRec *r = &ctx->shared->buffers[buffer - 1];
    r->alive = false;
    r->next_free = ctx->shared->buffer_free;
    ctx->shared->buffer_free = (int)buffer;
}

/* Copies the app's array (gaps allowed only at the end), checking each entry;
 * returns how many it gave, or -1 after logging. */
static int take_ids(BareContext *ctx, const char *file, int line, const char *field, const uint32_t *in, int cap,
                    int want, bool images, uint32_t *out) {
    int given = 0;
    for (int i = 0; i < cap; i++)
        if (in[i]) given = i + 1;
    if (given > want) {
        bare__log(ctx, "bare_compute at %s:%d: %d %s given, the shader declares %d", file, line, given, field, want);
        return -1;
    }
    for (int i = 0; i < given; i++) {
        if (!in[i]) {
            bare__log(ctx, "bare_compute at %s:%d: %s[%d] is missing (the shader declares %d)", file, line, field, i,
                      want);
            return -1;
        }
        bool ok = images ? bare__image(ctx, in[i]) != NULL : buffer_rec(ctx, in[i]) != NULL;
        if (!ok) {
            bare__log(ctx, "bare_compute at %s:%d: %s[%d] isn't a live %s", file, line, field, i,
                      images ? "image" : "buffer");
            return -1;
        }
        out[i] = in[i];
    }
    return given;
}

void bare_compute_(const BareCompute *c, const char *file, int line) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__log(NULL, "bare_compute called before bare_window");
        return;
    }
    const BareShaderRec *sh = bare__shader(ctx, c->shader);
    if (!sh || !sh->code->compute) {
        bare__log(ctx, "bare_compute at %s:%d: .shader isn't a live compute shader (its .glsl declares "
                  "local_size_x)", file, line);
        return;
    }
    const BareShaderCode *code = sh->code;
    BareGpuCompute g;
    memset(&g, 0, sizeof g);
    g.shader = c->shader;
    /* Inputs may be left out (a placeholder is bound); every storage resource must be given. */
    if (take_ids(ctx, file, line, "inputs", c->inputs, BARE_MAX_INPUTS, code->samplers, true, g.inputs) < 0) return;
    int nb = take_ids(ctx, file, line, "buffers", c->buffers, BARE_MAX_STORAGE, code->buffers, false, g.buffers);
    int no = take_ids(ctx, file, line, "outputs", c->outputs, BARE_MAX_STORAGE, code->outputs, true, g.outputs);
    int nr = take_ids(ctx, file, line, "rw_buffers", c->rw_buffers, BARE_MAX_STORAGE, code->rw_buffers, false,
                      g.rw_buffers);
    if (nb < 0 || no < 0 || nr < 0) return;
    if (nb < code->buffers || no < code->outputs || nr < code->rw_buffers) {
        bare__log(ctx, "bare_compute at %s:%d: the shader declares %d buffers, %d outputs and %d rw_buffers; "
                  "%d, %d and %d given", file, line, code->buffers, code->outputs, code->rw_buffers, nb, no, nr);
        return;
    }
    for (int i = 0; i < no; i++) {
        const BareImageRec *r = bare__image(ctx, g.outputs[i]);
        if (!r->canvas || !r->storage) {
            bare__log(ctx, "bare_compute at %s:%d: outputs[%d] must be a canvas made with .storage = true", file,
                      line, i);
            return;
        }
        for (int j = 0; j < BARE_MAX_INPUTS; j++)
            if (g.inputs[j] == g.outputs[i]) {
                bare__log(ctx, "bare_compute at %s:%d: outputs[%d] is also an input; write a second canvas and "
                          "swap", file, line, i);
                return;
            }
        for (int j = 0; j < i; j++)
            if (g.outputs[j] == g.outputs[i]) {
                bare__log(ctx, "bare_compute at %s:%d: a canvas is given twice as an output", file, line);
                return;
            }
    }
    for (int i = 0; i < nr; i++) {
        for (int j = 0; j < nb; j++)
            if (g.buffers[j] == g.rw_buffers[i]) {
                bare__log(ctx, "bare_compute at %s:%d: rw_buffers[%d] is also in .buffers", file, line, i);
                return;
            }
        for (int j = 0; j < i; j++)
            if (g.rw_buffers[j] == g.rw_buffers[i]) {
                bare__log(ctx, "bare_compute at %s:%d: a buffer is given twice in .rw_buffers", file, line);
                return;
            }
    }
    if (c->params_size < 0 || c->params_size > MAX_PARAMS || (c->params_size > 0 && !c->params)) {
        bare__log(ctx, "bare_compute at %s:%d: .params must be 1 to %d bytes (use BARE_PARAMS(var))", file, line,
                  MAX_PARAMS);
        return;
    }
    if (code->uniform_buffers > 0 && c->params_size == 0) {
        bare__log(ctx, "bare_compute at %s:%d: the shader takes params; pass BARE_PARAMS(var)", file, line);
        return;
    }
    for (int k = 0; k < 3; k++) {
        int n = c->groups[k];
        if (n == 0 && k < 2) {   /* cover the first output */
            if (no == 0) {
                bare__log(ctx, "bare_compute at %s:%d: no .groups and no .outputs to size them by", file, line);
                return;
            }
            const BareImageRec *r = bare__image(ctx, g.outputs[0]);
            int size = k == 0 ? r->width : r->height;
            n = (size + code->threads[k] - 1) / code->threads[k];
        }
        if (n == 0) n = 1;
        if (n < 0 || n > MAX_GROUPS) {
            bare__log(ctx, "bare_compute at %s:%d: .groups[%d] = %d is not 1 to %d", file, line, k, n, MAX_GROUPS);
            return;
        }
        g.groups[k] = n;
    }
    intptr_t params = bare__gpu_data(ctx, c->params, c->params_size);
    if (params < 0) return;
    BareGpuOp *op = bare__gpu_op(ctx, BARE_GPU_COMPUTE);
    if (!op) return;
    g.input_count = code->samplers;
    g.buffer_count = nb, g.output_count = no, g.rw_buffer_count = nr;
    g.params = (const void *)params;
    g.params_size = c->params_size;
    op->as.compute = g;
}
