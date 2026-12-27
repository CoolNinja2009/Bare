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

struct BareInspect {
    BareArena   arena;              /* the list; emptied at each call */
    BareA11yBuf tree;               /* names and values are in its strings */
};

void bare__inspect_free(BareContext *ctx) {
    struct BareInspect *in = ctx->inspect;
    if (!in) return;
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

/* Bare's own elements have IDs too, but not from the app: the root, scrollbars, the text a field shows. */
static bool bares_own(const BareContext *ctx, int i) {
    const BareElem *e = &ctx->elems[i];
    if (e->parent < 0 || e->overlay || ctx->elems[e->parent].overlay) return true;
    return e->text && ctx->elems[e->parent].box.a11y.role == BARE_ROLE_EDIT;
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
    int32_t *name_at = bare__arena_alloc(arena, (size_t)n * sizeof *name_at, sizeof *name_at);
    int32_t *end = bare__subtree_ends(ctx, arena);
    if (!elem_of || !node_at || !seen_at || !name_at || !end) return none;
    if (!bare__a11y_build(ctx, &in->tree, arena, elem_of)) return none;
    const BareA11yTree *t = &in->tree.tree;
    for (int k = 0; k < t->count; k++) node_at[elem_of[k]] = k + 1;

    int count = 0;
    for (int i = 0; i < n; i++) {
        const BareElem *e = &ctx->elems[i];
        if (all || node_at[i] || ((e->box.id || bare__reacts(e)) && !bares_own(ctx, i))) seen_at[i] = ++count;
    }
    BareSeen *list = bare__arena_alloc(arena, (size_t)count * sizeof *list, sizeof(BareId));
    if (!list) return none;

    for (int i = 0; i < n; i++) {
        if (!seen_at[i]) continue;
        const BareElem *e = &ctx->elems[i];
        BareSeen *s = &list[seen_at[i] - 1];
        s->id = e->id;
        s->parent = -1;
        for (int p = e->parent; p >= 0; p = ctx->elems[p].parent) if (seen_at[p]) { s->parent = seen_at[p] - 1; break; }
        s->rect = ctx->hits[i].rect;
        s->visible = visible_part(ctx, i);
        s->disabled = e->disabled;
        s->only_a11y_disabled = e->box.a11y.disabled && !e->disabled;
        s->clickable = bare__reacts(e);
        s->text = e->text != NULL;
        s->file = e->file;
        s->line = e->line;
        s->hit = i;
        if (e->box.id && ctx->shared->id_names) {
            const IdName *known = slot_for(ctx->shared->id_names->slots, e->id);
            if (known->id) s->id_name = bare__arena_strdup(arena, known->text);
        }
        name_at[i] = -1;
        if (node_at[i]) {
            const BareA11yNode *nd = &t->nodes[node_at[i] - 1];
            s->role = nd->role;
            s->checked = nd->checked;
            s->mixed = nd->mixed;
            s->selected = nd->selected;
            s->password = nd->password;
            s->now = nd->now;
            s->min = nd->min;
            s->max = nd->max;
            name_at[i] = nd->name;
        } else if (e->text) {
            if (!in_password(ctx, i)) name_at[i] = bare__a11y_gather(ctx, &in->tree, arena, end, i, i + 1);
        } else if (s->clickable) {
            name_at[i] = bare__a11y_gather(ctx, &in->tree, arena, end, i + 1, end[i]);
        }
    }
    int f = focused_elem(ctx, t, elem_of);
    while (f >= 0 && !seen_at[f]) f = ctx->elems[f].parent;
    if (f >= 0) list[seen_at[f] - 1].focused = true;

    /* Only now: gathering names moves the strings. */
    const char *strings = in->tree.str;
    for (int i = 0; i < n; i++) {
        if (!seen_at[i]) continue;
        BareSeen *s = &list[seen_at[i] - 1];
        if (name_at[i] >= 0 && (strings[name_at[i]] || node_at[i])) s->name = strings + name_at[i];
        int value = node_at[i] ? t->nodes[node_at[i] - 1].value : -1;
        if (value >= 0 && !s->password) s->value = strings + value;
    }
    return (BareSeenList){ list, count };
}
