/* inspect.c: the list of elements a test sees (inspect.h), and the names behind their IDs. Nothing here runs in an app
 * that isn't being tested. */
#include "inspect.h"
#include "internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- the names of IDs ----------------------------------------------------- */

#define SLOTS (BARE__ID_NAMES * 2)  /* a power of two, at most half full */

typedef struct IdName {
    BareId   id;                    /* 0 = free */
    uint64_t used;                  /* the call it was last given in */
    char    *text;                  /* "#room[1]" */
    size_t   size;
} IdName;

struct BareIdNames {
    IdName  *slots;                 /* open addressing */
    int      count;
    uint64_t calls;
};

static IdName *slot_for(IdName *slots, BareId id) {
    uint32_t s = (uint32_t)(id ^ (id >> 32)) & (SLOTS - 1);
    while (slots[s].id && slots[s].id != id) s = (s + 1) & (SLOTS - 1);
    return &slots[s];
}

static IdName *slots_new(const BareAllocator *a) {
    IdName *s = bare__alloc(a, SLOTS * sizeof *s);
    if (s) memset(s, 0, SLOTS * sizeof *s);
    return s;
}

/* Makes room: a call uses one name, so at most half of them can be of the last BARE__ID_NAMES / 2 calls. */
static bool forget_old(const BareAllocator *a, struct BareIdNames *n) {
    IdName *slots = slots_new(a);
    if (!slots) return false;
    n->count = 0;
    for (int i = 0; i < SLOTS; i++) {
        IdName *e = &n->slots[i];
        if (!e->id) continue;
        if (e->used + BARE__ID_NAMES / 2 > n->calls) {
            *slot_for(slots, e->id) = *e;
            n->count++;
        } else {
            bare__free(a, e->text, e->size);
        }
    }
    bare__free(a, n->slots, SLOTS * sizeof *n->slots);
    n->slots = slots;
    return true;
}

void bare__id_remember(BareContext *ctx, BareId id, const char *name, bool has_index, uint32_t index) {
    const BareAllocator *a = &ctx->shared->alloc;
    struct BareIdNames *n = ctx->shared->id_names;
    n->calls++;
    IdName *e = slot_for(n->slots, id);
    if (e->id) { e->used = n->calls; return; }
    size_t len = strlen(name);
    if (len >= BARE__ID_BYTES) return;
    if (n->count >= BARE__ID_NAMES) {
        if (!forget_old(a, n)) return;
        e = slot_for(n->slots, id);
    }
    char text[BARE__ID_BYTES + 16];     /* '#', "[4294967295]" */
    int size = has_index ? snprintf(text, sizeof text, "#%s[%u]", name, (unsigned)index)
                         : snprintf(text, sizeof text, "#%s", name);
    char *copy = bare__alloc(a, (size_t)size + 1);   /* the app's string may be on its stack */
    if (!copy) return;
    memcpy(copy, text, (size_t)size + 1);
    *e = (IdName){ id, n->calls, copy, (size_t)size + 1 };
    n->count++;
}

void bare__id_names_free(BareShared *s) {
    struct BareIdNames *n = s->id_names;
    if (!n) return;
    for (int i = 0; i < SLOTS; i++) bare__free(&s->alloc, n->slots[i].text, n->slots[i].size);
    bare__free(&s->alloc, n->slots, SLOTS * sizeof *n->slots);
    bare__free(&s->alloc, n, sizeof *n);
    s->id_names = NULL;
}

void bare__name_ids(BareContext *ctx, bool on) {
    if (!ctx || on == (ctx->shared->id_names != NULL)) return;
    BareShared *s = ctx->shared;
    if (!on) { bare__id_names_free(s); return; }
    struct BareIdNames *n = bare__alloc(&s->alloc, sizeof *n);
    IdName *slots = n ? slots_new(&s->alloc) : NULL;
    if (!slots) {
        bare__free(&s->alloc, n, sizeof *n);
        bare__log(ctx, "out of memory for the names of IDs");
        return;
    }
    memset(n, 0, sizeof *n);
    n->slots = slots;
    s->id_names = n;
}

/* ---- the list --------------------------------------------------------------- */

/* The text of an editor, made again only when it changed. */
typedef struct Whole {
    struct Whole *next;
    BareId id;
    char  *text;
    size_t size;
} Whole;

struct BareInspect {
    Whole      *whole;
    BareArena   arena;              /* the list; emptied at each call */
    BareA11yBuf tree;               /* names and values are in its strings */
};

void bare__inspect_free(BareContext *ctx) {
    struct BareInspect *in = ctx->inspect;
    if (!in) return;
    for (Whole *w = in->whole, *next; w; w = next) {
        next = w->next;
        bare__free(&ctx->alloc, w->text, w->size);
        bare__free(&ctx->alloc, w, sizeof *w);
    }
    bare__arena_free(&in->arena);
    bare__a11y_buf_free(ctx, &in->tree);
    bare__free(&ctx->alloc, in, sizeof *in);
    ctx->inspect = NULL;
}

static struct BareInspect *inspect_for(BareContext *ctx) {
    if (!ctx->inspect && (ctx->inspect = bare__alloc(&ctx->alloc, sizeof *ctx->inspect)) != NULL) {
        memset(ctx->inspect, 0, sizeof *ctx->inspect);
        bare__arena_init(&ctx->inspect->arena, ctx->alloc, 0);
    }
    return ctx->inspect;
}

const char *bare__inspect_whole(BareContext *ctx, BareId id, const char *text, int len) {
    struct BareInspect *in = inspect_for(ctx);
    Whole *w = in ? in->whole : NULL;
    size_t size = (size_t)len + 1;
    while (w && w->id != id) w = w->next;
    if (w && w->size == size && !memcmp(w->text, text, size)) return w->text;
    char *copy = in ? bare__alloc(&ctx->alloc, size) : NULL;
    if (copy && !w && (w = bare__alloc(&ctx->alloc, sizeof *w)) != NULL) {
        *w = (Whole){ in->whole, id, NULL, 0 };
        in->whole = w;
    }
    if (!copy || !w) { bare__free(&ctx->alloc, copy, size); return NULL; }
    memcpy(copy, text, size);
    bare__free(&ctx->alloc, w->text, w->size);
    w->text = copy;
    w->size = size;
    return copy;
}

void bare__late_value(BareContext *ctx, BareElem *e, const char *value) {
    const char *had = e->box.a11y.value;
    if (!ctx->names_kept || (had && !strcmp(had, value))) return;
    e->late_value = bare__arena_strdup(&ctx->frame, value);
    e->late |= BARE__LATE_VALUE;
}

/* The dots of a password field say how long it is. */
static bool in_password(const BareContext *ctx, int i) {
    for (; i >= 0; i = ctx->elems[i].parent) if (ctx->elems[i].a11y_password) return true;
    return false;
}

static BareRect visible_part(const BareContext *ctx, int i) {
    BareRect r = ctx->hits[i].rect, c = ctx->hits[i].clip;
    if (ctx->elems[i].opacity < 0.01f) return (BareRect){ r.x, r.y, 0, 0 };
    float x0 = BARE__MAX(BARE__MAX(r.x, c.x), 0), x1 = BARE__MIN(BARE__MIN(r.x + r.w, c.x + c.w), ctx->width);
    float y0 = BARE__MAX(BARE__MAX(r.y, c.y), 0), y1 = BARE__MIN(BARE__MIN(r.y + r.h, c.y + c.h), ctx->height);
    if (x1 <= x0 || y1 <= y0) return (BareRect){ x0, y0, 0, 0 };
    return (BareRect){ x0, y0, x1 - x0, y1 - y0 };
}

/* ---- mistakes in the layout ---- */

/* Where the letters of a text are when it lies at r. Its own rectangle is larger, and nobody misses what is blank: a line has room above and
 * below the letters, and beside them when the text is stretched. Without letters: no size. */
static BareRect letters(const BareText *t, BareRect r) {
    const float above = 0.72f, below = 0.2f;   /* of the size: about a capital, and the tail of a g */
    float at = t->align == BARE_CENTER ? 0.5f : t->align == BARE_END ? 1.0f : 0.0f;
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    for (int i = 0; i < t->line_count; i++) {
        const BareTextLine *l = &t->lines[i];
        if (l->width <= 0) continue;
        float x = r.x + (r.w - l->width) * at, base = r.y + l->y + l->asc;
        if (x1 <= x0) x0 = x, x1 = x + l->width, y0 = base - above * t->size;
        x0 = BARE__MIN(x0, x);
        x1 = BARE__MAX(x1, x + l->width);
        y1 = base + below * t->size;
    }
    return (BareRect){ x0, y0, x1 - x0, y1 - y0 };
}

/* An ellipsis stands for letters, or .max_lines left some out. */
static bool letters_left_out(const BareText *t) {
    for (int i = 0; i < t->line_count; i++) if (t->lines[i].cut) return true;
    if (!t->max_lines || !t->line_count) return false;
    const BareTextLine *last = &t->lines[t->line_count - 1];
    int next = last->first + last->count;
    if (next >= t->glyph_count) return false;
    const char *rest = t->str + t->glyphs[next].cluster;
    return rest[strspn(rest, " \t\r\n")] != 0;
}

/* How much of element i its clipping ancestors and the window leave. Along an axis on which it scrolls nothing counts: a user gets there. */
static void find_cut(const BareContext *ctx, int i, BareSeen *s) {
    const BareElem *e = &ctx->elems[i];
    BareRect r = ctx->hits[i].rect;
    if (e->text) {
        BareRect t = letters(e->text, e->rect);
        r = (BareRect){ t.x * e->vscale + e->vt.x, t.y * e->vscale + e->vt.y, t.w * e->vscale, t.h * e->vscale };
        s->cut_text = letters_left_out(e->text);
    }
    /* Put there on purpose, with nothing to read or use: a glow half behind the window's edge, or the strip of a carousel. What is in a strip
     * is judged for itself. */
    bool slides = e->box.offset.x || e->box.offset.y, glow = e->box.position == BARE_ABSOLUTE && bare__is_leaf(ctx, i);
    if (r.w <= 0 || r.h <= 0 || ((slides || glow) && !e->text && !s->role && !s->clickable)) return;
    if (e->box.scale > 0) {   /* a hover that zooms a picture in its frame cuts nothing off: its place in the layout counts */
        float w = r.w / e->box.scale, h = r.h / e->box.scale;
        r = (BareRect){ r.x + (r.w - w) * e->box.pivot.x, r.y + (r.h - h) * e->box.pivot.y, w, h };
    }
    float at[2] = { r.x, r.y }, size[2] = { r.w, r.h };
    bool scrolls[2] = { false, false };
    for (int p = e->parent; ; p = ctx->elems[p].parent) {
        BareRect c = { 0, 0, ctx->width, ctx->height };
        if (p >= 0) {
            const BareElem *pe = &ctx->elems[p];
            if (!pe->box.clip && !pe->box.scroll) continue;
            c = bare__visual_rect(pe);   /* not bare__clip_rect: what fills a box is under its border by design */
            scrolls[0] = scrolls[0] || (pe->box.scroll & BARE_SCROLL_X);
            scrolls[1] = scrolls[1] || (pe->box.scroll & BARE_SCROLL_Y);
        }
        const float from[2] = { c.x, c.y }, room[2] = { c.w, c.h };
        for (int a = 0; a < 2; a++) {
            float lo = BARE__MAX(at[a], from[a]), hi = BARE__MIN(at[a] + size[a], from[a] + room[a]);
            float left = BARE__MAX(hi - lo, 0.0f);
            if (scrolls[a] || size[a] - left < 1) continue;   /* less than a pixel is rounding */
            if (!a && e->text && size[a] >= room[a] + 1) s->cut_text = true;   /* no place in it would show all */
            s->shown *= left / size[a];
            at[a] = lo;
            size[a] = left;
        }
        if (p < 0 || s->shown <= 0) return;
    }
}

/* The knob of a slider on its track: it sticks out of a thin box as far on both sides. Only across: along the track it would be too long. */
static bool is_knob(const BareContext *ctx, int box, int child, int axis, float before, float after) {
    const float thin = 12;
    const BareElem *e = &ctx->elems[box];
    bool across = e->box.dir != (axis ? BARE_COLUMN : BARE_ROW);
    return across && (axis ? e->target.h : e->target.w) <= thin && fabsf(before - after) <= 1 && !ctx->elems[child].text && bare__is_leaf(ctx, child);
}

/* How far the children of box i stick out of it. Those that the app put somewhere itself, with .position or .offset, are meant to, and a
 * shadow or a .scale isn't part of the layout. */
static float overflow_of(const BareContext *ctx, int i) {
    const BareElem *e = &ctx->elems[i];
    float out[2] = { 0, 0 }, most[2][2] = { { 0, 0 }, { 0, 0 } };
    if (e->text || e->own || e->box.clip || e->box.scroll || ctx->hits[i].rect.w <= 0 || ctx->hits[i].rect.h <= 0) return 0;
    for (int c = e->first_child; c >= 0; c = ctx->elems[c].next_sibling) {
        const BareElem *k = &ctx->elems[c];
        if (k->box.position == BARE_ABSOLUTE || k->box.offset.x || k->box.offset.y || k->opacity < 0.01f) continue;
        BareRect r = k->text ? letters(k->text, k->target) : k->target, b = e->target;
        if (r.w <= 0 || r.h <= 0) continue;
        const float past[2][2] = { { b.x - r.x, r.x + r.w - b.x - b.w }, { b.y - r.y, r.y + r.h - b.y - b.h } };
        for (int a = 0; a < 2; a++) {
            if (is_knob(ctx, i, c, a, past[a][0], past[a][1])) continue;
            most[a][0] = BARE__MAX(most[a][0], past[a][0]);
            most[a][1] = BARE__MAX(most[a][1], past[a][1]);
        }
    }
    for (int a = 0; a < 2; a++) out[a] = most[a][0] + most[a][1];
    float worst = BARE__MAX(out[0], out[1]);
    return worst < 1 ? 0 : worst * e->vscale;
}

/* The element that has the focus: what the app says (a list that moves it itself), else Bare's. -1: none. */
static int focused_elem(const BareContext *ctx, const BareA11yTree *t, const int32_t *elem_of) {
    int e = t->focus >= 0 ? elem_of[t->focus] : -1;
    if (e >= 0 && ctx->elems[e].box.a11y.focused) return e;
    for (int i = 0; ctx->focus_id && i < ctx->elem_count; i++) if (ctx->elems[i].id == ctx->focus_id) return i;
    return -1;
}

BareSeenList bare__inspect(BareContext *ctx, bool all) {
    const BareSeenList none = { NULL, 0 };
    if (!ctx || ctx->in_frame) return none;
    if (!ctx->names_kept) { ctx->a11y_listening = true; return none; }
    int n = ctx->elem_count;
    struct BareInspect *in = inspect_for(ctx);
    if (!in || n <= 0 || ctx->hit_count != n) return none;
    BareArena *arena = &in->arena;
    bare__arena_reset(arena);
    int32_t *elem_of = bare__arena_alloc(arena, (size_t)n * sizeof *elem_of, sizeof *elem_of);
    int32_t *node_at = bare__arena_alloc(arena, (size_t)n * sizeof *node_at, sizeof *node_at);   /* element -> node + 1 */
    int32_t *seen_at = bare__arena_alloc(arena, (size_t)n * sizeof *seen_at, sizeof *seen_at);   /* element -> listed + 1 */
    int32_t *place = bare__arena_alloc(arena, (size_t)n * sizeof *place, sizeof *place);         /* listed -> element */
    int32_t *name_at = bare__arena_alloc(arena, (size_t)n * sizeof *name_at, sizeof *name_at);
    int32_t *end = bare__subtree_ends(ctx, arena);
    if (!elem_of || !node_at || !seen_at || !place || !name_at || !end) return none;
    if (!bare__a11y_build(ctx, &in->tree, arena, elem_of)) return none;
    const BareA11yTree *t = &in->tree.tree;
    for (int k = 0; k < t->count; k++) node_at[elem_of[k]] = k + 1;

    int count = 0;
    for (int i = 0; i < n; i++) {
        const BareElem *e = &ctx->elems[i];
        if (seen_at[i]) continue;   /* an editor's text area: its frame stands for it */
        if (!all && !node_at[i] && !e->area && (e->own || !(e->box.id || bare__reacts(e)))) continue;
        place[count] = i;
        seen_at[i] = ++count;
        if (e->area) seen_at[e->area] = count;
    }
    BareSeen *list = bare__arena_alloc(arena, (size_t)count * sizeof *list, sizeof(BareId));
    if (!list) return none;

    for (int k = 0; k < count; k++) {
        const BareElem *at = &ctx->elems[place[k]];
        int i = at->area ? at->area : place[k];
        const BareElem *e = &ctx->elems[i];
        BareSeen *s = &list[k];
        s->id = e->id;
        s->app_id = at->own ? 0 : at->box.id;
        s->parent = -1;
        for (int p = at->parent; p >= 0; p = ctx->elems[p].parent) if (seen_at[p]) { s->parent = seen_at[p] - 1; break; }
        s->rect = ctx->hits[i].rect;
        s->visible = visible_part(ctx, i);
        s->disabled = e->disabled;
        s->only_a11y_disabled = e->box.a11y.disabled && !e->disabled;
        s->clickable = bare__reacts(e);
        s->text = e->text != NULL;
        s->field = e->field;
        s->own = at->own;
        s->file = e->file;
        s->line = e->line;
        s->hit = i;
        if (s->app_id && ctx->shared->id_names) {
            const IdName *known = slot_for(ctx->shared->id_names->slots, s->app_id);
            if (known->id) s->id_name = bare__arena_strdup(arena, known->text);
        }
        name_at[k] = -1;
        if (node_at[i]) {
            const BareA11yNode *nd = &t->nodes[node_at[i] - 1];
            s->role = nd->role;
            s->checked = e->late & BARE__LATE_CHECKED ? e->late_checked : nd->checked;
            s->mixed = nd->mixed;
            s->selected = nd->selected;
            s->password = nd->password;
            s->now = e->late & BARE__LATE_NOW ? e->late_now : nd->now;
            s->min = nd->min;
            s->max = nd->max;
            name_at[k] = nd->name;
        } else if (e->text) {
            if (!in_password(ctx, i)) name_at[k] = bare__a11y_gather(ctx, &in->tree, arena, end, i, i + 1);
        } else if (s->clickable) {
            name_at[k] = bare__a11y_gather(ctx, &in->tree, arena, end, i + 1, end[i]);
        }
        s->shown = 1;
        if (all && (!s->own || e->text) && e->opacity >= 0.01f) {   /* the text of a field is the app's too */
            find_cut(ctx, i, s);
            s->overflow = overflow_of(ctx, i);
        }
    }
    int f = focused_elem(ctx, t, elem_of);
    while (f >= 0 && !seen_at[f]) f = ctx->elems[f].parent;
    if (f >= 0) list[seen_at[f] - 1].focused = true;

    /* Only now: gathering names moves the strings. */
    const char *strings = in->tree.str;
    for (int k = 0; k < count; k++) {
        BareSeen *s = &list[k];
        const BareElem *e = &ctx->elems[s->hit];
        int node = node_at[s->hit] - 1;
        if (name_at[k] >= 0 && (strings[name_at[k]] || node >= 0)) s->name = strings + name_at[k];
        if (node < 0 || s->password) continue;
        if (e->whole) s->value = bare__arena_strdup(arena, e->whole);
        else if (e->late & BARE__LATE_VALUE) s->value = e->late_value ? bare__arena_strdup(arena, e->late_value) : NULL;
        else if (t->nodes[node].value >= 0) s->value = strings + t->nodes[node].value;
    }
    return (BareSeenList){ list, count };
}
