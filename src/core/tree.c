/* tree.c: the per-frame element tree, built while the app declares UI
 * (ARCHITECTURE §4). Elements are stored in pre-order, so walking the array
 * backwards visits children before parents. */
#include "internal.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Element IDs (ARCHITECTURE §4).
 *   explicit: the app's .id, made unique (and reported once) if it repeats;
 *   automatic: parent + call site + how many times that site ran under this
 *   parent, so an element from another line appearing or vanishing doesn't
 *   shift it. */
static BareId make_id(BareContext *ctx, int index, uint64_t parent_id) {
    BareElem *e = &ctx->elems[index];
    uint64_t id;
    if (e->box.id) {
        id = e->box.id;
    } else {
        uint64_t site = bare__hash_u64(parent_id, (uint64_t)(uintptr_t)e->file);
        site = bare__hash_u64(site, (uint64_t)e->line);
        int32_t *seen = bare__map_slot(&ctx->sites, site, NULL);
        int32_t n = seen ? (*seen)++ : 0;
        id = bare__hash_u64(site, (uint64_t)n);
    }
    if (!id) id = 1;

    bool found = false;
    int32_t *owner = bare__map_slot(&ctx->ids, id, &found);
    if (found && owner) {
        const BareElem *first = &ctx->elems[*owner - 1];
        int node = first->node;
        if (node >= 0 && !ctx->store.nodes[node].dup_warned) {
            ctx->store.nodes[node].dup_warned = true;
            bare__mistake(ctx, "duplicate element id at %s:%d (first used at %s:%d); give list items an id of their own, BARE_IDI(name, item.id), "
                               "and call one element only once in a frame: keep what it returns in a variable",
                          e->file, e->line, first->file, first->line);
        }
        /* Keep going with a derived, unique id so state doesn't get shared. */
        for (uint64_t salt = 1;; salt++) {
            uint64_t alt = bare__hash_u64(id, salt);
            int32_t *slot = bare__map_slot(&ctx->ids, alt ? alt : 1, &found);
            if (!found) { if (slot) *slot = index + 1; return alt ? alt : 1; }
        }
    }
    if (owner) *owner = index + 1;
    return id;
}

void bare__tree_begin(BareContext *ctx) {
    ctx->elem_count = 0;
    ctx->depth = 0;
    ctx->para_elem = -1;
    ctx->para_depth = 0;
    ctx->overflow = 0;
    ctx->names_kept = ctx->a11y_listening || ctx->shared->id_names;
    int expect = BARE__MAX(ctx->elem_cap, 64);
    bare__map_init(&ctx->sites, &ctx->frame, expect);
    bare__map_init(&ctx->ids, &ctx->frame, expect);
    /* The root: the whole window, a column with no padding. */
    BareBox root = { .width = ctx->width, .height = ctx->height, .id = bare_id("bare.root") };
    int i = bare__tree_push(ctx, &root, "bare", 0);
    if (i >= 0) ctx->elems[i].own = true;
    ctx->stack[ctx->depth++] = i;
}

/* Disabled this frame: what it had goes. Its focus, and the presses that went
 * down on it or in it, so letting go doesn't click it even if it's enabled
 * again by then. */
static void drop_input(BareContext *ctx, BareId id) {
    if (id == ctx->focus_id) bare__focus_drop(ctx);
    for (int s = 0; s < BARE__PRESS_COUNT; s++)
        if (bare__chain_has(&ctx->press[s], id)) ctx->press[s].count = 0;
    if (bare__chain_has(&ctx->press_began, id)) ctx->press_began.count = 0;
}

/* Appends an element under the innermost open container; returns its index. */
int bare__tree_push(BareContext *ctx, const BareBox *in, const char *file, int line) {
    if (!bare__grow(&ctx->alloc, (void **)&ctx->elems, &ctx->elem_cap, ctx->elem_count + 1, sizeof *ctx->elems)) {
        bare__log(ctx, "out of memory adding an element at %s:%d", file, line);
        return -1;
    }
    int index = ctx->elem_count++;
    BareElem *e = &ctx->elems[index];
    memset(e, 0, sizeof *e);
    bare__style_box(ctx, in, &e->box, file, line);   /* its style chain under it */
    if (e->box.label) {   /* .label = "Back" says all of .a11y that most elements need; what .a11y has itself stays */
        if (!e->box.a11y.label) e->box.a11y.label = e->box.label;
        if (!e->box.a11y.role) e->box.a11y.role = bare__reacts(e) ? BARE_ROLE_BUTTON : BARE_ROLE_GROUP;
        e->box.label = NULL;   /* the app's string, which may be gone when the frame ends: a11y.label is the one that is kept */
    }
    if (e->box.a11y.role) {
        if (ctx->a11y_listening || ctx->shared->id_names) bare__a11y_keep(ctx, &e->box.a11y);
        else ctx->names_kept = false;   /* also when it's switched off in the middle of a frame */
    }
    const BareBox *box = &e->box;
    const BareLook hover = box->hover, press = box->press, focus = box->focus;
    const BareCursor cursor = box->cursor;
    e->file = file;
    e->line = line;
    e->first_child = e->last_child = e->next_sibling = -1;
    e->node = -1;
    e->parent = ctx->depth ? ctx->stack[ctx->depth - 1] : -1;

    uint64_t parent_id = BARE__FNV_OFFSET;
    if (e->parent >= 0) {
        BareElem *p = &ctx->elems[e->parent];
        parent_id = p->id;
        e->disabled = p->disabled;
        /* Absolute children stay out of the sibling chain, so the flex passes
         * never see them; layout sizes and places them on their parent. */
        if (e->box.position != BARE_ABSOLUTE) {
            if (p->last_child >= 0) ctx->elems[p->last_child].next_sibling = index;
            else p->first_child = index;
            p->last_child = index;
            p->child_count++;
        }
    }
    e->id = make_id(ctx, index, parent_id);
    if (box->disabled) e->disabled = true;
    if (e->disabled) drop_input(ctx, e->id);
    if (ctx->a11y_value_id && e->id == ctx->a11y_value_id && e->box.a11y.role == BARE_ROLE_SLIDER &&
        !e->disabled && !e->box.a11y.disabled && !e->box.a11y.read_only) {   /* a screen reader set it: the node has it now */
        double v = ctx->a11y_value, a = BARE__MIN(e->box.a11y.min, e->box.a11y.max);
        double z = BARE__MAX(e->box.a11y.min, e->box.a11y.max);
        e->box.a11y.now = (float)(v < a ? a : v > z ? z : v);
    }
    e->node = bare__store_get(ctx, e->id, NULL);
    if (e->node >= 0) {
        ctx->store.nodes[e->node].last_frame = ctx->frame_index;
        ctx->store.nodes[e->node].disabled = e->disabled;
    }

    /* Focus: a focusable element tells focus.c it's still there. */
    if (e->id == ctx->focus_wish && !e->disabled) bare__focus_set(ctx, e->id, 3);
    bool focused = e->id == ctx->focus_id;
    if (box->focusable && !e->disabled) {
        e->focus = BARE__FOCUS_ABLE;
        if (focused) { ctx->focus_declared = true; ctx->focus_kind = e->focus; }
    }

    /* Looks apply in the same frame the state is known: hover, focus, then press on top. */
    bool hovered = !e->disabled && bare__chain_has(&ctx->hover, e->id);
    if (hovered) bare__apply_look(&e->box, &hover);
    if (focused) bare__apply_look(&e->box, &focus);
    if (bare__chain_has(&ctx->press[BARE__PRESS_LEFT], e->id)) bare__apply_look(&e->box, &press);
    /* The innermost hovered element with a cursor wins; it's declared last. */
    if (hovered && cursor != BARE_CURSOR_DEFAULT) ctx->cursor = cursor;

    bare__resolve_box(&e->box);
    e->glass = bare__resolve_glass(&e->box.glass);
    e->glass_amount = e->glass ? 1.0f : 0.0f;   /* animation may fade it (anim.c) */
    e->opacity = e->box.opacity * (e->parent >= 0 ? ctx->elems[e->parent].opacity : 1.0f);
    return index;
}

void bare__tree_end(BareContext *ctx) {
    if (ctx->para_elem >= 0) {
        bare__mistake(ctx, "bare_paragraph opened at %s:%d was never closed", ctx->para_file, ctx->para_line);
        ctx->para_depth = 0;
        bare_paragraph_end_();
    }
    /* Everything but the root should be closed by now. */
    while (ctx->depth > 1) {
        BareElem *e = &ctx->elems[ctx->stack[ctx->depth - 1]];
        bare__mistake(ctx, "container opened at %s:%d was never closed (break/return inside its block?)",
                  e->file, e->line);
        bare__scroll_close(ctx, ctx->stack[ctx->depth - 1]);
        ctx->depth--;
    }
    bare__pan_mark(ctx);
    ctx->depth = 0;
}

/* ---- public element calls ----------------------------------------------- */

static BareContext *need_frame(const char *what, const char *file, int line) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !ctx->in_frame) {
        bare__mistake(ctx, "%s at %s:%d called outside a frame (call bare_window, then bare_frame)", what, file, line);
        return NULL;
    }
    return ctx;
}

BareState bare__state_of(BareContext *ctx, int index) {
    BareState s;
    memset(&s, 0, sizeof s);
    if (index < 0) return s;
    const BareElem *e = &ctx->elems[index];
    s.id = e->id;
    if (!e->disabled) {
        s.hovered = bare__chain_has(&ctx->hover, e->id);
        s.pressed = bare__chain_has(&ctx->press[BARE__PRESS_LEFT], e->id);
        s.clicked = bare__chain_has(&ctx->clicked[BARE__PRESS_LEFT], e->id);
        s.double_clicked = s.clicked && ctx->click_count == 2;
        s.right_clicked = bare__chain_has(&ctx->clicked[BARE__PRESS_RIGHT], e->id);
        s.right_pressed = bare__chain_has(&ctx->press[BARE__PRESS_RIGHT], e->id);
        s.middle_clicked = bare__chain_has(&ctx->clicked[BARE__PRESS_MIDDLE], e->id);
        s.focused = e->id == ctx->focus_id;
        if (ctx->a11y_click && e->id == ctx->a11y_click) {   /* a screen reader pressed it */
            s.clicked = true;
            s.double_clicked = ctx->a11y_double;
        }
    }
    if (e->node >= 0) {
        s.rect = ctx->store.nodes[e->node].rect;   /* last frame's */
        s.scroll = ctx->store.nodes[e->node].scroll;
    }
    return s;
}

BareState bare_box_(const BareBox *box, const char *file, int line) {
    BareContext *ctx = need_frame("bare_box", file, line);
    if (!ctx) { BareState s; memset(&s, 0, sizeof s); return s; }
    int i = bare__tree_push(ctx, box, file, line);
    return bare__state_of(ctx, i);
}

/* Text is a leaf element sized by its content; its colour comes from the
 * nearest .text_color unless the style sets one (emit.c). Returns its index. */
int bare__text_push(BareContext *ctx, const char *str, int len, const BareTextStyle *in, const char *file, int line) {
    BareTextStyle merged;
    bare__style_text(ctx, in, &merged, file, line);
    const BareTextStyle *style = &merged;
    BareBox box;
    memset(&box, 0, sizeof box);
    box.id = style->id;
    box.text_color = style->color;
    box.animate = style->animate;
    box.animate_layout = BARE_INSTANT;   /* text glides with its parent, never on its own */
    box.opacity = style->opacity;
    box.position = style->position;
    box.anchor = style->anchor;
    box.x = style->x;
    box.y = style->y;
    int i = bare__tree_push(ctx, &box, file, line);
    if (i >= 0) ctx->elems[i].text = bare__text_new(ctx, str, len, style);
    return i;
}

BareState bare_text_(const char *text, const BareTextStyle *style, const char *file, int line) {
    BareContext *ctx = need_frame("bare_text", file, line);
    if (!ctx) { BareState s; memset(&s, 0, sizeof s); return s; }
    if (!text) text = "";
    return bare__state_of(ctx, bare__text_push(ctx, text, (int)strlen(text), style, file, line));
}

BareState bare_textf_(const char *file, int line, const char *fmt, ...) {
    BareContext *ctx = need_frame("bare_textf", file, line);
    BareState none;
    memset(&none, 0, sizeof none);
    if (!ctx || !fmt) return none;
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *buf = n >= 0 ? bare__arena_alloc(&ctx->frame, (size_t)n + 1, 1) : NULL;
    if (buf) vsnprintf(buf, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    BareTextStyle style;
    memset(&style, 0, sizeof style);
    return bare__state_of(ctx, bare__text_push(ctx, buf ? buf : "", buf ? n : 0, &style, file, line));
}

int bare_open_(const BareBox *box, const char *file, int line) {
    BareContext *ctx = need_frame("bare_row/bare_column", file, line);
    if (!ctx) return 1;   /* still run the block once; its children log too */
    int i = bare__tree_push(ctx, box, file, line);
    if (i < 0 || ctx->depth >= BARE__MAX_DEPTH) {
        if (ctx->depth >= BARE__MAX_DEPTH)
            bare__mistake(ctx, "containers nested deeper than %d at %s:%d", BARE__MAX_DEPTH, file, line);
        ctx->overflow++;
        return 1;
    }
    ctx->stack[ctx->depth++] = i;
    return 1;
}

int bare_close_(void) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !ctx->in_frame) return 0;
    if (ctx->overflow) { ctx->overflow--; return 0; }
    if (ctx->depth > 1) {
        bare__scroll_close(ctx, ctx->stack[ctx->depth - 1]);   /* its scrollbars go on top of its children */
        ctx->depth--;
    }
    return 0;
}

bool bare__disabled_here(const BareContext *ctx) {
    return ctx && ctx->depth > 0 && ctx->elems[ctx->stack[ctx->depth - 1]].disabled;
}

BareElem *bare__open_elem(BareContext *ctx) {
    if (!ctx || !ctx->in_frame || ctx->overflow || ctx->depth < 1) return NULL;
    return &ctx->elems[ctx->stack[ctx->depth - 1]];
}

/* On the pushed element, not through the widget's options: there .disabled and
 * .opacity may still sit in a style. Only the widget itself is dimmed, never the
 * box that disabled it, so a widget in a disabled panel isn't dimmed twice. */
void bare__dim_disabled(BareContext *ctx) {
    BareElem *e = bare__open_elem(ctx);
    if (!e || !e->disabled) return;
    e->box.opacity *= 0.5f;
    e->opacity *= 0.5f;
}

BareState bare_this(void) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !ctx->in_frame || ctx->depth < 1) { BareState s; memset(&s, 0, sizeof s); return s; }
    return bare__state_of(ctx, ctx->stack[ctx->depth - 1]);
}
