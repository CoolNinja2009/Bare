/* inspect.c: the list of elements a test sees (inspect.h), and the names behind their IDs. Nothing here runs in an app
 * that isn't being tested. */
#include "inspect.h"
#include "internal.h"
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
