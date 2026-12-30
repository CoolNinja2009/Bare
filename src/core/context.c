/* context.c: BareContext and the frame begin/end pair (ARCHITECTURE §3). */
#include "internal.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The core's only global: which context the public bare_* calls act on. */
static BareContext *current;

static void log_stderr(void *user, const char *message) {
    (void)user;
    fprintf(stderr, "bare: %s\n", message);
}

static void write_log(BareContext *ctx, const char *message) {
    if (ctx && ctx->log) ctx->log(ctx->log_user, message);
    else log_stderr(NULL, message);
}

void bare__log(BareContext *ctx, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    write_log(ctx, buf);
}

void bare__mistake(BareContext *ctx, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (ctx && ctx->mistake) ctx->mistake(ctx->mistake_user, buf);
    write_log(ctx, buf);
}

static BareContext *create(const BareConfig *config, BareShared *shared) {
    BareAllocator alloc = bare__default_allocator();
    size_t block = 0;
    if (config) {
        if (config->allocator.alloc) alloc = config->allocator;
        block = config->frame_arena_block;
    }
    const BareFontBackend *fonts = config ? config->fonts : NULL;
    BareContext *ctx = bare__alloc(&alloc, sizeof *ctx);
    if (!ctx) return NULL;
    memset(ctx, 0, sizeof *ctx);
    ctx->alloc = alloc;
    if (!shared) {
        shared = bare__alloc(&alloc, sizeof *shared);
        if (!shared) { bare__free(&alloc, ctx, sizeof *ctx); return NULL; }
        memset(shared, 0, sizeof *shared);
        shared->alloc = alloc;
        shared->font_backend = fonts;
        if (config && config->map_file && config->unmap_file) {
            shared->map_file = config->map_file;
            shared->unmap_file = config->unmap_file;
        }
        shared->theme = *bare_theme_dark();
#ifdef __APPLE__
        shared->mac_keys = true;
#endif
    }
    shared->refs++;
    ctx->shared = shared;
    bare__arena_init(&ctx->frame, alloc, block);
    ctx->store.free_head = -1;
    ctx->anim_free = -1;
    ctx->clear = ctx->shared->theme.background;
    ctx->scale = 1.0f;
    ctx->log = log_stderr;
    ctx->wake_at = -1;
    ctx->window_focused = true;
    ctx->para_elem = -1;
    return ctx;
}

BareContext *bare_ctx_create(const BareConfig *config) { return create(config, NULL); }

BareContext *bare_ctx_create_shared(BareContext *with) {
    if (!with) return NULL;
    BareConfig config;
    memset(&config, 0, sizeof config);
    config.allocator = with->alloc;
    BareContext *ctx = create(&config, with->shared);
    if (ctx) {
        ctx->log = with->log;
        ctx->log_user = with->log_user;
        ctx->mistake = with->mistake;
        ctx->mistake_user = with->mistake_user;
    }
    return ctx;
}

static void shared_release(BareContext *ctx) {
    BareShared *s = ctx->shared;
    if (--s->refs > 0) return;   /* what this window queued goes to the renderer with another window's frame */
    bare__fonts_free(ctx);
    bare__gpu_free(ctx);
    bare__id_names_free(s);
    bare__free(&s->alloc, s->binds, sizeof *s->binds * (size_t)s->bind_cap);
    BareAllocator alloc = s->alloc;
    bare__free(&alloc, s, sizeof *s);
}

void bare_ctx_destroy(BareContext *ctx) {
    if (!ctx) return;
    BareContext *was = current;
    current = ctx;             /* denoisers free their canvases through the public API */
    bare__denoise_free(ctx);
    current = was == ctx ? NULL : was;
    bare__arena_free(&ctx->frame);
    bare__store_free(ctx);
    bare__anim_free(ctx);
    bare__text_free(ctx);
    bare__focus_free(ctx);
    bare__a11y_free(ctx);
    bare__inspect_free(ctx);
    bare__free(&ctx->alloc, ctx->elems, (size_t)ctx->elem_cap * sizeof *ctx->elems);
    bare__free(&ctx->alloc, ctx->cmds, (size_t)ctx->cmd_cap * sizeof *ctx->cmds);
    bare__free(&ctx->alloc, ctx->hits, (size_t)ctx->hit_cap * sizeof *ctx->hits);
    bare__free(&ctx->alloc, ctx->every, (size_t)ctx->every_cap * sizeof *ctx->every);
    shared_release(ctx);
    BareAllocator alloc = ctx->alloc;
    bare__free(&alloc, ctx, sizeof *ctx);
}

void bare_ctx_make_current(BareContext *ctx) { current = ctx; }
BareContext *bare_ctx_current(void) { return current; }

void bare_ctx_set_clear(BareContext *ctx, BareColor color) {
    ctx->clear = color;
    ctx->clear_set = true;
}

void bare_ctx_set_log(BareContext *ctx, BareLogFn fn, void *user) {
    ctx->log = fn ? fn : log_stderr;
    ctx->log_user = user;
}

void bare_ctx_begin(BareContext *ctx, float width, float height, float scale, double time) {
    if (ctx->in_frame) {
        bare__mistake(ctx, "bare_ctx_begin called twice without bare_ctx_end");
        bare_ctx_end(ctx, NULL);
    }
    bare__arena_reset(&ctx->frame);
    ctx->resized = width != ctx->width || height != ctx->height;
    ctx->width = width;
    ctx->height = height;
    ctx->scale = scale > 0 ? scale : 1.0f;
    ctx->time = time;
    ctx->in_frame = true;
    /* Written only when it changes, as other threads read it (bare__loading). */
    if (ctx->thread != &errno) ctx->thread = &errno;
    bare__scroll_begin(ctx);  /* this frame's scroll offsets, before anyone reads them */
    bare__input_begin(ctx);   /* before any element asks whether it's hovered */
    bare__focus_begin(ctx);   /* Tab and Escape; what the focused field gets this frame */
    ctx->focus_begun = ctx->focus_id;
    bare__tree_begin(ctx);
}

const BareDrawList *bare_ctx_end(BareContext *ctx, bool *still_animating) {
    if (still_animating) *still_animating = false;
    if (!ctx->in_frame) {
        bare__mistake(ctx, "bare_ctx_end called without bare_ctx_begin");
        return &ctx->list;
    }
    bare__tree_end(ctx);
    bare__layout(ctx);        /* targets */
    bare__fields_layout(ctx); /* the focused field scrolls to its caret */
    bare__animate(ctx);       /* what's drawn this frame */
    bare__transforms(ctx);
    bare__emit(ctx);
    bare__gpu_publish(ctx);   /* images, shaders and passes called since the last frame */

    /* Remember where everything was drawn: BareState.rect and the input that
     * arrives before the next frame both use it. Then forget elements that
     * weren't declared this frame. */
    bare__hits_build(ctx);
    for (int i = 0; i < ctx->elem_count; i++) {
        const BareElem *e = &ctx->elems[i];
        if (e->node >= 0) ctx->store.nodes[e->node].rect = bare__visual_rect(e);
    }
    ctx->follow_up = bare__input_end(ctx);
    bool more = ctx->follow_up || ctx->anim_active || ctx->text_redraw || ctx->scroll_active;
    /* Typing, a press, a drag: as after a click, elements may have been declared before the app reacted. Not in follow_up,
     * which redraws every window. */
    if (ctx->in_take > 0 || ctx->acted) more = true;
    ctx->acted = false;
    bare__focus_end(ctx);
    if (ctx->focus_id != ctx->focus_begun) more = true;   /* it moved while elements were declared: some show the old one */
    bare__a11y_frame_end(ctx);
    if (ctx->in_count > 0) more = true;   /* keys after a Tab go to the next field, next frame */
    ctx->text_redraw = false;
    if (more && still_animating) *still_animating = true;
    bare__store_evict(ctx, ctx->frame_index);
    bare__denoise_evict(ctx);
    ctx->in_frame = false;
    ctx->frame_index++;
    return &ctx->list;
}

void bare_ctx_tick(BareContext *ctx, double time) {
    if (!ctx || ctx->in_frame) return;
    /* Without a frame nothing else empties the arena, and bare_fmt's texts would pile up turn after turn. With one, the
     * draw list is in it until the next begins. */
    if (ctx->frame_index == 0) bare__arena_reset(&ctx->frame);
    ctx->time = time;
    ctx->wake_at = -1;
}

bool bare_ctx_rect(const BareContext *ctx, BareId id, BareRect *out) {
    int i = ctx && id ? bare__store_find(ctx, id) : -1;
    if (i < 0) return false;
    *out = ctx->store.nodes[i].rect;
    return true;
}

bool bare_ctx_follow_up(const BareContext *ctx) { return ctx && ctx->follow_up; }

/* A frame later on, for something timed (a message that fades after a while). */
void bare_wake_in(float seconds) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx) return;
    ctx->app_waits = true;
    bare__want_frame_at(ctx, ctx->time + (seconds > 0 ? seconds : 0));
}
