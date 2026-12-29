/* handy.c: small calls that save an app a buffer or a clock of its own.
 *
 * bare_fmt: text with numbers, for any call that takes a string (bare_textf has no options).
 * bare_every: a timer. An idle app draws no frames, so it asks for the one it is due in.
 * bare__loading: the loaders tell it, so that an app which loads a file in every frame hears of it in a test. */
#include "internal.h"
#include "bare.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *bare_fmt(const char *fmt, ...) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) {
        bare__mistake(NULL, "bare_fmt called before bare_window");
        return "";
    }
    if (!fmt) return "";
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    /* Between frames too: the arena is only emptied when the next frame begins. */
    char *buf = n >= 0 ? bare__arena_alloc(&ctx->frame, (size_t)n + 1, 1) : NULL;
    if (buf) vsnprintf(buf, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    return buf ? buf : "";
}

/* Keeps bare_every's count of a line apart from the elements' on it, or a timer would rename the box after it. */
#define EVERY_SALT 0x65766572u

static BareEvery *no_memory(BareContext *ctx, const char *file, int line) {
    bare__log(ctx, "out of memory adding a timer (bare_every) at %s:%d", file, line);
    return NULL;
}

/* The timer of this call: named like an element's automatic ID (tree.c), by container, line and turn. */
static BareEvery *every_state(BareContext *ctx, const char *file, int line) {
    int open = ctx->depth > 0 ? ctx->stack[ctx->depth - 1] : -1;
    uint64_t site = bare__hash_u64(open >= 0 ? ctx->elems[open].id : 0, (uint64_t)(uintptr_t)file);
    site = bare__hash_u64(bare__hash_u64(site, (uint64_t)line), EVERY_SALT);
    int32_t *seen = bare__map_slot(&ctx->sites, site, NULL);
    uint64_t key = bare__hash_u64(site, (uint64_t)(seen ? (*seen)++ : 0));

    if (ctx->every_frame != ctx->frame_index + 1) {
        ctx->every_frame = ctx->frame_index + 1;
        ctx->every_free = 0;
        bare__map_init(&ctx->every_at, &ctx->frame, ctx->every_count);
        for (int i = 0; i < ctx->every_count; i++) {
            int32_t *at = bare__map_slot(&ctx->every_at, ctx->every[i].key, NULL);
            if (at) *at = i + 1;
        }
    }
    int32_t *at = bare__map_slot(&ctx->every_at, key, NULL);
    if (!at) return no_memory(ctx, file, line);
    if (*at && ctx->every[*at - 1].key == key) return &ctx->every[*at - 1];   /* another key: its place was given away */

    /* Not called last frame or this one: it would start over anyway, so its place is free. */
    int i = ctx->every_free;
    while (i < ctx->every_count && ctx->every[i].frame_index + 1 >= ctx->frame_index) i++;
    ctx->every_free = i;
    if (i == ctx->every_count) {
        if (!bare__grow(&ctx->alloc, (void **)&ctx->every, &ctx->every_cap, i + 1, sizeof *ctx->every)) return no_memory(ctx, file, line);
        ctx->every_count++;
    }
    *at = i + 1;
    BareEvery *unused = &ctx->every[i];
    memset(unused, 0, sizeof *unused);
    unused->key = key;
    unused->last = ctx->time;
    unused->frame_index = ctx->frame_index;
    return unused;
}

bool bare_every_(float seconds, const char *file, int line) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !ctx->in_frame) {
        bare__mistake(ctx, "bare_every at %s:%d called outside a frame (call bare_window, then bare_frame)", file, line);
        return false;
    }
    BareEvery *e = every_state(ctx, file, line);
    if (!e) return false;
    if (ctx->frame_index - e->frame_index > 1) e->last = ctx->time;   /* it wasn't called: start over */
    e->frame_index = ctx->frame_index;
    if (!(seconds > 0)) {
        if (!e->told) bare__mistake(ctx, "bare_every needs a positive time at %s:%d (got %g)", file, line, (double)seconds);
        e->told = true;
        return false;
    }
    bool now = ctx->time + 1e-4 >= e->last + seconds;
    /* Keeps the beat, but makes up nothing: after a long sleep it is true once. */
    if (now) {
        e->last = ctx->time - (e->last + seconds) < seconds ? e->last + seconds : ctx->time;
        ctx->acted = true;   /* as after a click: what was declared before this call shows the old value */
    }
    ctx->app_waits = true;
    bare__want_frame_at(ctx, e->last + seconds);
    return now;
}

#define LOADS_TOLD 3   /* frames in a row */

void bare__loading(const char *function, const char *path) {
    BareContext *ctx = bare_ctx_current();
    /* A worker may load while a frame is open. It is not the frame that loads, and must not touch the list: the thread is
     * asked first. errno is one per thread in plain C, with no platform header and no thread-local of our own. */
    if (!ctx || ctx->thread != &errno || !ctx->in_frame || !path) return;   /* before the loop is the right way */
    BareShared *s = ctx->shared;
    if (!s->id_names) return;   /* only `bare test` keeps them: the log of an app that runs as ever has no new line */
    BareLoad load = { bare__hash_str(bare__hash_str(0, function), path), ctx, ctx->frame_index, 1, false };
    int i = 0;
    while (i < s->load_count && !(s->loads[i].key == load.key && s->loads[i].ctx == ctx)) i++;
    if (i < s->load_count) {
        BareLoad *was = &s->loads[i];
        if (was->frame == load.frame) return;   /* twice in a frame is not "every frame" */
        if (was->frame + 1 == load.frame) load.run = was->run + 1;
        load.told = was->told;
    } else if (s->load_count < BARE__LOADS) {
        s->load_count++;
    } else {
        i = BARE__LOADS - 1;
        /* Also the oldest is still being loaded: more files than fit. Those that are counted stay, or a list that loads a
         * picture for each row would push out every one before it came round again. */
        if (s->loads[i].ctx == ctx && s->loads[i].frame + 1 >= load.frame) return;
    }
    bool told = load.told;
    for (int j = 0; j < s->load_count; j++) told |= j != i && s->loads[j].key == load.key && s->loads[j].told;
    if (load.run >= LOADS_TOLD && !told) {
        bare__mistake(ctx, "%s loads \"%s\" again in every frame: load it once, before the loop", function, path);
        load.told = true;
    }
    memmove(&s->loads[1], &s->loads[0], (size_t)i * sizeof s->loads[0]);
    s->loads[0] = load;
}
