/* a11y.c: what a screen reader sees (BareA11y in bare.h, BareA11yTree in
 * bare_core.h). After a frame, the elements with a role become a tree of
 * nodes with their names and states; the difference from the last tree
 * becomes events (focus moved, an item selected, a name changed). A bridge
 * on the platform (Windows UI Automation: backend/uia_win32.c) reads it and
 * sends back actions, which happen in the next frame as a click, a focus
 * change or a field's new text. Nothing here runs unless the bridge asks. */
#include "internal.h"
#include "edit.h"
#include <string.h>

#define NAME_MAX_BYTES 1024   /* a name gathered from the text inside a control stops here */
#define MAX_EVENTS 512        /* past this a frame's changes are one STRUCTURE event */

static const BareAllocator *al(BareContext *ctx) { return &ctx->alloc; }

/* ---- strings ------------------------------------------------------------- */

static int str_add(BareContext *ctx, BareA11yBuf *b, const char *s, int n) {
    if (!s) return -1;
    if (n < 0) n = (int)strlen(s);
    if (!bare__grow(al(ctx), (void **)&b->str, &b->str_cap, b->str_len + n + 1, 1)) return -1;
    int at = b->str_len;
    memcpy(b->str + at, s, (size_t)n);
    b->str[at + n] = 0;
    b->str_len += n + 1;
    return at;
}

/* Appends to the string that ends the buffer (the one being gathered). */
static void str_append(BareContext *ctx, BareA11yBuf *b, int at, const char *s, int n) {
    int have = b->str_len - 1 - at;
    if (have >= NAME_MAX_BYTES || n <= 0) return;
    if (have + 1 + n > NAME_MAX_BYTES) n = NAME_MAX_BYTES - have - 1;
    if (n <= 0) return;
    if (!bare__grow(al(ctx), (void **)&b->str, &b->str_cap, b->str_len + n + 1, 1)) return;
    char *end = b->str + b->str_len - 1;   /* the terminator */
    if (have > 0) { *end++ = ' '; b->str_len++; }
    memcpy(end, s, (size_t)n);
    end[n] = 0;
    b->str_len += n;
}

/* Icon fonts draw from the Private Use Area (U+E000-U+F8FF, planes 15 and
 * 16): a screen reader would read those as nothing useful. Copies `s`
 * without them into `out` (at least n + 1 bytes); returns the new length. */
static int no_icons(const char *s, int n, char *out) {
    int o = 0;
    for (int i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        int len = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        if (i + len > n) len = n - i;
        bool icon = (len == 3 && c == 0xEE) ||
                    (len == 3 && c == 0xEF && (unsigned char)s[i + 1] <= 0xA3) ||   /* U+E000-U+F8FF */
                    (len == 4 && c == 0xF3 && (unsigned char)s[i + 1] >= 0xB0) ||   /* planes 15 and 16 */
                    (len == 4 && c == 0xF4);
        if (!icon) { memcpy(out + o, s + i, (size_t)len); o += len; }
        i += len;
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    int start = 0;
    while (start < o && out[start] == ' ') start++;
    if (start) memmove(out, out + start, (size_t)(o - start));
    out[o - start] = 0;
    return o - start;
}

/* ---- the id map ---------------------------------------------------------------- */

static uint32_t slot_of(BareId id, int mask) { return (uint32_t)(id ^ (id >> 29) ^ (id >> 47)) & (uint32_t)mask; }

static bool map_build(BareContext *ctx, BareA11yBuf *b) {
    int need = 16;
    while (need < b->tree.count * 2) need *= 2;
    if (need > b->map_cap) {
        bare__free(al(ctx), b->map, (size_t)b->map_cap * sizeof *b->map);
        b->map = bare__alloc(al(ctx), (size_t)need * sizeof *b->map);
        b->map_cap = b->map ? need : 0;
        if (!b->map) return false;
    }
    int mask = b->map_cap - 1;
    memset(b->map, 0, (size_t)b->map_cap * sizeof *b->map);
    for (int i = 0; i < b->tree.count; i++) {
        uint32_t s = slot_of(b->nodes[i].id, mask);
        while (b->map[s]) s = (s + 1) & (uint32_t)mask;
        b->map[s] = i + 1;
    }
    b->tree.map = b->map;
    b->tree.map_mask = mask;
    return true;
}

int bare_a11y_find(const BareA11yTree *t, BareId id) {
    if (!t || !t->map || !id) return -1;
    uint32_t s = slot_of(id, t->map_mask);
    for (int32_t v; (v = t->map[s]) != 0; s = (s + 1) & (uint32_t)t->map_mask)
        if (t->nodes[v - 1].id == id) return v - 1;
    return -1;
}

/* ---- building -------------------------------------------------------------- */

/* Controls take the text inside them as their name; containers leave it to be
 * read as text of its own. */
static bool takes_text(BareRole r) {
    switch (r) {
    case BARE_ROLE_NONE: case BARE_ROLE_EDIT: case BARE_ROLE_LIST: case BARE_ROLE_TABLE: case BARE_ROLE_HEADER:
    case BARE_ROLE_TREE: case BARE_ROLE_TAB_LIST: case BARE_ROLE_MENU_BAR: case BARE_ROLE_MENU:
    case BARE_ROLE_TOOLBAR: case BARE_ROLE_STATUS_BAR: case BARE_ROLE_GROUP: case BARE_ROLE_PANE:
    case BARE_ROLE_DIALOG: case BARE_ROLE_SEPARATOR:
        return false;
    default:
        return true;
    }
}

static bool is_container(BareRole r) {
    return r == BARE_ROLE_LIST || r == BARE_ROLE_TABLE || r == BARE_ROLE_TREE || r == BARE_ROLE_TAB_LIST ||
           r == BARE_ROLE_MENU || r == BARE_ROLE_MENU_BAR;
}

static bool interactive(BareRole r) {
    switch (r) {
    case BARE_ROLE_BUTTON: case BARE_ROLE_SPLIT_BUTTON: case BARE_ROLE_LINK: case BARE_ROLE_CHECKBOX:
    case BARE_ROLE_RADIO: case BARE_ROLE_EDIT: case BARE_ROLE_COMBO_BOX: case BARE_ROLE_SLIDER:
    case BARE_ROLE_LIST_ITEM: case BARE_ROLE_ROW: case BARE_ROLE_HEADER_ITEM: case BARE_ROLE_TREE_ITEM:
    case BARE_ROLE_TAB: case BARE_ROLE_MENU_ITEM:
        return true;
    default:
        return false;
    }
}

static BareRect clip_rect(BareRect a, BareRect b) {
    float x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    float x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    float y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    BareRect r = { x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0 };
    return r;
}

static BareA11yBuf *buf_for(BareContext *ctx, int which) {
    if (!ctx->a11y[which]) {
        ctx->a11y[which] = bare__alloc(al(ctx), sizeof(BareA11yBuf));
        if (ctx->a11y[which]) memset(ctx->a11y[which], 0, sizeof(BareA11yBuf));
    }
    return ctx->a11y[which];
}

static void event(BareContext *ctx, BareA11yBuf *b, BareA11yEventKind kind, BareId id) {
    if (b->tree.event_count < 0) return;   /* overflowed: one STRUCTURE stands for all */
    if (b->tree.event_count >= MAX_EVENTS) {
        b->events[0] = (BareA11yEvent){ BARE_A11Y_STRUCTURE, 0 };
        b->tree.event_count = -1;
        return;
    }
    if (!bare__grow(al(ctx), (void **)&b->events, &b->event_cap, b->tree.event_count + 1, sizeof *b->events)) return;
    b->events[b->tree.event_count++] = (BareA11yEvent){ kind, id };
}

static bool same_str(const BareA11yTree *a, int x, const BareA11yTree *b, int y) {
    if (x < 0 || y < 0) return x < 0 && y < 0;
    return !strcmp(a->strings + x, b->strings + y);
}

static void diff(BareContext *ctx, BareA11yBuf *b, const BareA11yTree *old) {
    const BareA11yTree *t = &b->tree;
    if (!old || !old->nodes) {
        event(ctx, b, BARE_A11Y_STRUCTURE, 0);
        if (t->focus >= 0) event(ctx, b, BARE_A11Y_FOCUS, t->nodes[t->focus].id);
        return;
    }
    bool structure = old->count != t->count;
    for (int i = 0; i < t->count; i++) {
        const BareA11yNode *n = &t->nodes[i];
        int j = bare_a11y_find(old, n->id);
        if (j < 0) { structure = true; continue; }
        const BareA11yNode *o = &old->nodes[j];
        if ((o->parent < 0) != (n->parent < 0) ||
            (n->parent >= 0 && o->parent >= 0 && old->nodes[o->parent].id != t->nodes[n->parent].id))
            structure = true;
        if (!same_str(old, o->name, t, n->name)) event(ctx, b, BARE_A11Y_NAME, n->id);
        if (!same_str(old, o->value, t, n->value)) event(ctx, b, BARE_A11Y_VALUE, n->id);
        if (o->checked != n->checked || o->mixed != n->mixed) event(ctx, b, BARE_A11Y_TOGGLE, n->id);
        if (o->expand != n->expand) event(ctx, b, BARE_A11Y_EXPAND, n->id);
        if (o->now != n->now) event(ctx, b, BARE_A11Y_RANGE, n->id);
        if (!same_str(old, o->status, t, n->status)) event(ctx, b, BARE_A11Y_STATUS, n->id);
        if (n->caret >= 0 && (o->caret != n->caret || o->anchor != n->anchor)) event(ctx, b, BARE_A11Y_CARET, n->id);
        if (o->selected != n->selected) {
            bool many = n->container >= 0 && t->nodes[n->container].multiple;
            if (n->selected) event(ctx, b, many ? BARE_A11Y_ADDED : BARE_A11Y_SELECTED, n->id);
            else if (many) event(ctx, b, BARE_A11Y_REMOVED, n->id);
        }
    }
    if (structure) event(ctx, b, BARE_A11Y_STRUCTURE, 0);
    BareId was = old->focus >= 0 ? old->nodes[old->focus].id : 0;
    BareId now = t->focus >= 0 ? t->nodes[t->focus].id : 0;
    if (now != was) event(ctx, b, BARE_A11Y_FOCUS, now);
}

int32_t *bare__subtree_ends(const BareContext *ctx, BareArena *scratch) {
    int n = ctx->elem_count;
    int32_t *end = bare__arena_alloc(scratch, (size_t)(n > 0 ? n : 1) * sizeof *end, sizeof *end);
    if (!end) return NULL;
    for (int i = 0; i < n; i++) end[i] = i + 1;
    for (int i = n - 1; i > 0; i--) {
        int p = ctx->elems[i].parent;
        if (p >= 0 && end[i] > end[p]) end[p] = end[i];
    }
    return end;
}

int bare__a11y_gather(BareContext *ctx, BareA11yBuf *b, BareArena *scratch, const int32_t *end, int from, int to) {
    int at = str_add(ctx, b, "", 0);
    if (at < 0) return -1;
    for (int j = from; j < to;) {
        const BareElem *c = &ctx->elems[j];
        if (c->box.a11y.role) { j = end[j]; continue; }
        if (c->text && c->text->len > 0 && c->opacity >= 0.01f) {
            char *m = bare__arena_alloc(scratch, (size_t)c->text->len + 1, 1);
            if (m) str_append(ctx, b, at, m, no_icons(c->text->str, c->text->len, m));
        }
        j++;
    }
    return at;
}

bool bare__a11y_build(BareContext *ctx, BareA11yBuf *b, BareArena *scratch, int32_t *elem_of) {
    int n = ctx->elem_count;
    int32_t *end = bare__subtree_ends(ctx, scratch);
    int32_t *node_of = bare__arena_alloc(scratch, (size_t)(n > 0 ? n : 1) * sizeof *node_of, sizeof *node_of);
    BareRect *clip = bare__arena_alloc(scratch, (size_t)(n > 0 ? n : 1) * sizeof *clip, sizeof(float));
    if (!end || !node_of || !clip) return false;

    b->tree.count = 0;
    b->str_len = 0;
    b->tree.event_count = 0;
    b->tree.focus = -1;
    int explicit_focus = -1, last_top = -1;

    for (int i = 0; i < n; i++) {
        const BareElem *e = &ctx->elems[i];
        BareRect r = e->node >= 0 ? ctx->store.nodes[e->node].rect : e->rect;
        int p = e->parent;
        clip[i] = p >= 0 ? clip[p] : (BareRect){ 0, 0, ctx->width, ctx->height };
        if (e->box.clip || e->box.scroll) clip[i] = clip_rect(clip[i], r);
        int up = p >= 0 ? node_of[p] : -1;      /* nearest ancestor that is a node */
        node_of[i] = up;

        const BareA11y *a = &e->box.a11y;
        BareRole role = a->role;
        bool auto_text = false;
        const char *clean = NULL;
        int clean_len = 0;
        if (!role && e->text) {
            /* Text not inside a control is read on its own, unless it's only icons. */
            if (up >= 0 && takes_text(b->nodes[up].role)) continue;
            if (up >= 0 && b->nodes[up].role == BARE_ROLE_EDIT) continue;
            char *m = bare__arena_alloc(scratch, (size_t)e->text->len + 1, 1);
            if (!m) continue;
            clean_len = no_icons(e->text->str, e->text->len, m);
            if (!clean_len) continue;
            clean = m;
            role = BARE_ROLE_TEXT;
            auto_text = true;
        }
        if (!role) continue;
        if (role >= BARE_ROLE_COUNT) role = BARE_ROLE_GROUP;
        if (!bare__grow(al(ctx), (void **)&b->nodes, &b->node_cap, b->tree.count + 1, sizeof *b->nodes)) break;
        int k = b->tree.count++;
        if (elem_of) elem_of[k] = i;
        BareA11yNode *nd = &b->nodes[k];
        memset(nd, 0, sizeof *nd);
        nd->id = e->id;
        nd->parent = up;
        nd->first_child = nd->last_child = nd->next = nd->prev = -1;
        nd->container = -1;
        nd->role = role;
        nd->rect = r;
        nd->disabled = e->disabled || a->disabled;
        nd->offscreen = e->opacity < 0.01f || clip_rect(r, clip[i]).w <= 0 || clip_rect(r, clip[i]).h <= 0;
        nd->name = nd->value = nd->help = nd->keys = nd->status = -1;
        nd->header = -1;
        nd->caret = nd->anchor = -1;
        if (up >= 0) {
            BareA11yNode *pn = &b->nodes[up];
            if (pn->last_child >= 0) { b->nodes[pn->last_child].next = k; nd->prev = pn->last_child; }
            else pn->first_child = k;
            pn->last_child = k;
            for (int c = up; c >= 0; c = b->nodes[c].parent)
                if (is_container(b->nodes[c].role)) { nd->container = c; break; }
        } else {
            if (last_top >= 0) { b->nodes[last_top].next = k; nd->prev = last_top; }
            last_top = k;
        }
        node_of[i] = k;
        if (role == BARE_ROLE_CELL || role == BARE_ROLE_HEADER_ITEM)   /* its column: like ones before it */
            for (int q = nd->prev; q >= 0; q = b->nodes[q].prev)
                if (b->nodes[q].role == role) nd->column++;

        if (auto_text) {
            nd->name = str_add(ctx, b, clean, clean_len);
            continue;
        }
        nd->selected = a->selected;
        nd->checked = a->checked;
        nd->mixed = a->mixed;
        nd->read_only = a->read_only;
        nd->multiple = a->multiple;
        nd->password = e->a11y_password;
        nd->expand = a->expand;
        nd->index = a->index;
        nd->count = a->count;
        nd->level = a->level;
        nd->now = a->now;
        nd->min = a->min;
        nd->max = a->max;
        nd->focusable = !e->disabled && (e->box.focusable || interactive(role));
        nd->value = str_add(ctx, b, a->value, -1);
        nd->help = str_add(ctx, b, a->help, -1);
        nd->keys = str_add(ctx, b, a->keys, -1);
        nd->status = str_add(ctx, b, a->status, -1);
        nd->virt = e->virt && is_container(role);
        if (role == BARE_ROLE_EDIT && !e->a11y_password && e->node >= 0) {
            const BareEditState *ed = ctx->store.nodes[e->node].edit;
            if (ed && ed->focused) { nd->caret = ed->caret; nd->anchor = ed->anchor; }
        }
        if (a->label) {
            nd->name = str_add(ctx, b, a->label, -1);
        } else if (takes_text(role)) {
            /* The text inside it, skipping controls of its own. */
            nd->name = bare__a11y_gather(ctx, b, scratch, end, i + 1, end[i]);
        } else if (role == BARE_ROLE_DIALOG) {
            /* Named by its first text, as a window by its title. */
            for (int j = i + 1; j < end[i]; j++) {
                const BareElem *c = &ctx->elems[j];
                if (!c->text || c->text->len <= 0 || c->opacity < 0.01f) continue;
                char *m = bare__arena_alloc(scratch, (size_t)c->text->len + 1, 1);
                int len = m ? no_icons(c->text->str, c->text->len, m) : 0;
                if (len) { nd->name = str_add(ctx, b, m, len); break; }
            }
        }
        if (a->focused) explicit_focus = k;
        if (e->id == ctx->focus_id && ctx->focus_id) b->tree.focus = k;
    }

    /* How many items each list holds (the rows not declared too), and a table's header: its first child
     * or the element just before it. */
    for (int k = 0; k < b->tree.count; k++) {
        BareA11yNode *nd = &b->nodes[k];
        if (nd->container >= 0 && nd->index > 0) {
            BareA11yNode *c = &b->nodes[nd->container];
            int total = nd->count > nd->index ? nd->count : nd->index;
            if (total > c->items) c->items = total;
        }
        if (nd->role == BARE_ROLE_TABLE) {
            if (nd->first_child >= 0 && b->nodes[nd->first_child].role == BARE_ROLE_HEADER) nd->header = nd->first_child;
            else if (nd->prev >= 0 && b->nodes[nd->prev].role == BARE_ROLE_HEADER) nd->header = nd->prev;
        }
    }

    /* Focus: what the app says, else Bare's focused element or the control around it. */
    if (explicit_focus >= 0) {
        b->tree.focus = explicit_focus;
    } else if (b->tree.focus < 0 && ctx->focus_id) {
        for (int i = 0; i < n; i++)
            if (ctx->elems[i].id == ctx->focus_id) { b->tree.focus = node_of[i]; break; }
    }

    b->tree.nodes = b->nodes;
    b->tree.strings = b->str ? b->str : "";   /* diff compares names through it */
    b->tree.width = ctx->width;
    b->tree.height = ctx->height;
    return true;
}

const BareA11yTree *bare_ctx_a11y_update(BareContext *ctx) {
    if (!ctx) return NULL;
    if (!ctx->a11y_listening) {
        /* Names weren't kept this frame: listen first, and the next frame has them. */
        ctx->a11y_listening = true;
        const BareA11yBuf *have = ctx->a11y[ctx->a11y_cur];
        return have ? &have->tree : NULL;
    }
    const BareA11yBuf *prev = ctx->a11y[ctx->a11y_cur];
    int which = prev ? 1 - ctx->a11y_cur : ctx->a11y_cur;
    BareA11yBuf *b = buf_for(ctx, which);
    /* Scratch for the walk is the frame arena: reset at the next begin. */
    if (!b || !bare__a11y_build(ctx, b, &ctx->frame, NULL)) return prev ? &prev->tree : NULL;
    map_build(ctx, b);
    diff(ctx, b, prev ? &prev->tree : NULL);
    if (b->tree.event_count < 0) b->tree.event_count = 1;
    b->tree.events = b->events;

    int said = -1;
    if (ctx->announce && ctx->announce[0]) {
        said = str_add(ctx, b, ctx->announce, -1);
        b->tree.interrupt = ctx->announce_interrupt;
        ctx->announce[0] = 0;
    }
    b->tree.strings = b->str ? b->str : "";   /* after the last str_add: it may move */
    b->tree.announce = said >= 0 ? b->tree.strings + said : NULL;
    ctx->a11y_cur = which;
    return &b->tree;
}

/* Names may live in the app's stack (a label formatted in a loop); the tree
 * is built after the frame, so they're copied as they're declared. */
static const char *keep(BareContext *ctx, const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *m = bare__arena_alloc(&ctx->frame, n, 1);
    if (m) memcpy(m, s, n);
    return m;
}

void bare__a11y_keep(BareContext *ctx, BareA11y *a) {
    a->label = keep(ctx, a->label);
    a->value = keep(ctx, a->value);
    a->help = keep(ctx, a->help);
    a->keys = keep(ctx, a->keys);
    a->status = keep(ctx, a->status);
}

void bare_ctx_a11y_listen(BareContext *ctx, bool on) { if (ctx) ctx->a11y_listening = on; }

/* ---- actions and announcements ---------------------------------------------------------------- */

static bool copy_text(BareContext *ctx, char **dst, size_t *size, const char *text) {
    size_t n = text ? strlen(text) + 1 : 1;
    if (n > *size) {
        char *m = bare__alloc(al(ctx), n);
        if (!m) return false;
        bare__free(al(ctx), *dst, *size);
        *dst = m;
        *size = n;
    }
    memcpy(*dst, text ? text : "", n);
    return true;
}

void bare_ctx_a11y_act(BareContext *ctx, BareId id, BareA11yAction action, const char *text) {
    if (!ctx || !id) return;
    switch (action) {
    case BARE_A11Y_CLICK:     ctx->a11y_click = id; ctx->a11y_double = false; break;
    case BARE_A11Y_DOUBLE:    ctx->a11y_click = id; ctx->a11y_double = true; break;
    case BARE_A11Y_SET_FOCUS:   /* a disabled one leaves the focus where it is */
        for (int i = 0; i < ctx->hit_count; i++)
            if (ctx->hits[i].id == id && ctx->hits[i].disabled) return;
        bare__focus_set(ctx, id, 3);
        break;
    case BARE_A11Y_SET_TEXT:
        if (copy_text(ctx, &ctx->a11y_text, &ctx->a11y_text_size, text)) ctx->a11y_text_id = id;
        break;
    case BARE_A11Y_SET_VALUE: break;   /* it has a number: bare_ctx_a11y_set_value */
    case BARE_A11Y_SHOW:   /* the hits are still last frame's */
        for (int i = 0; i < ctx->hit_count; i++)
            if (ctx->hits[i].id == id) { bare__scroll_into_view(ctx, i); bare__want_frame_at(ctx, ctx->time); break; }
        break;
    }
}

void bare_ctx_a11y_set_value(BareContext *ctx, BareId id, double value) {
    if (!ctx || !id || value != value) return;   /* NaN */
    ctx->a11y_value_id = id;
    ctx->a11y_value = value;
    bare__want_frame_at(ctx, ctx->time);
}

void bare_ctx_a11y_select_text(BareContext *ctx, BareId id, int anchor, int caret) {
    if (!ctx || !id) return;
    ctx->a11y_sel_id = id;
    ctx->a11y_sel_anchor = anchor;
    ctx->a11y_sel_caret = caret;
    bare__want_frame_at(ctx, ctx->time);
}

bool bare_a11y_value(BareId id, float *value) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !ctx->in_frame || !ctx->a11y_value_id) return false;
    const BareElem *e = NULL;
    if (!id && ctx->depth > 0) e = &ctx->elems[ctx->stack[ctx->depth - 1]];
    else for (int i = 0; i < ctx->elem_count && !e; i++) if (ctx->elems[i].id == id) e = &ctx->elems[i];
    if (!e || e->disabled || e->id != ctx->a11y_value_id) return false;
    if (value) *value = e->box.a11y.role == BARE_ROLE_SLIDER ? e->box.a11y.now : (float)ctx->a11y_value;
    return true;
}

void bare_ctx_set_focus_ring(BareContext *ctx, BareFocusRing ring) {
    if (ctx) ctx->focus_ring = ring;
}

void bare_set_focus_ring(BareFocusRing ring) { bare_ctx_set_focus_ring(bare_ctx_current(), ring); }

void bare_set_corner_limit(float radius) {
    BareContext *ctx = bare_ctx_current();
    if (ctx) ctx->corner_limit = radius > 0 ? radius : 0;
}

/* The end of element i's descendants in the last frame (they follow it). */
static int subtree_end(const BareContext *ctx, int i) {
    int j = i + 1;
    while (j < ctx->elem_count) {
        int p = ctx->elems[j].parent;
        while (p > i) p = ctx->elems[p].parent;
        if (p != i) break;
        j++;
    }
    return j;
}

void bare_ctx_a11y_show_item(BareContext *ctx, BareId list, int index) {
    if (!ctx || !list || index < 1) return;
    int li = -1;
    for (int i = 0; i < ctx->elem_count; i++)
        if (ctx->elems[i].id == list) { li = i; break; }
    if (li < 0) return;
    const BareElem *e = &ctx->elems[li];
    if (!e->virt || e->node < 0 || !(e->virt_stride > 0)) return;
    int m = e->box.dir == BARE_ROW ? 0 : 1;
    /* Which run element holds which items: one declared run element and the items in it (a row of tiles
     * holds several). Run elements are the box's children from lead_at, the first at `first`. */
    int first = (int)(e->lead / e->virt_stride + 0.5f);
    int at = 0, base = 1, per = 1, ord = 0;   /* no item says its index: they are what bare_visible counts */
    bool found = false;
    for (int c = li + 1, end = subtree_end(ctx, li); c < end && !found; c = subtree_end(ctx, c), ord++) {
        if (ord < e->lead_at || (e->tail_at >= 0 && ord >= e->tail_at)) continue;
        int lo = 0, n = 0;
        for (int j = c, cend = subtree_end(ctx, c); j < cend; j++) {
            const BareA11y *a = &ctx->elems[j].box.a11y;
            if (!a->role || a->index < 1 || a->role == BARE_ROLE_CELL) continue;
            if (!lo || a->index < lo) lo = a->index;
            n++;
        }
        if (n) { at = first + (ord - e->lead_at); base = lo; per = n; found = true; }
    }
    int d = index - base;
    int pos = at + (d >= 0 ? d / per : -((-d + per - 1) / per));
    if (pos < 0) pos = 0;
    if (pos > e->virt_count - 1) pos = e->virt_count - 1;
    float to = ctx->store.nodes[e->node].virt_start + (float)pos * e->virt_stride;
    ctx->scroll_req_id = list;
    ctx->scroll_req = m ? (BareVec2){ -1, to } : (BareVec2){ to, -1 };
    ctx->scroll_req_instant = true;
    ctx->scroll_req_wait = 3;
    bare__want_frame_at(ctx, ctx->time);
}

void bare_announce(const char *text, bool interrupt) {
    BareContext *ctx = bare_ctx_current();
    if (!ctx || !text) return;
    if (copy_text(ctx, &ctx->announce, &ctx->announce_size, text)) ctx->announce_interrupt = interrupt;
}

void bare__a11y_frame_end(BareContext *ctx) {
    ctx->a11y_click = 0;
    ctx->a11y_double = false;
    ctx->a11y_text_id = 0;
    ctx->a11y_value_id = 0;
}

void bare__a11y_buf_free(BareContext *ctx, BareA11yBuf *b) {
    bare__free(al(ctx), b->nodes, (size_t)b->node_cap * sizeof *b->nodes);
    bare__free(al(ctx), b->str, (size_t)b->str_cap);
    bare__free(al(ctx), b->events, (size_t)b->event_cap * sizeof *b->events);
    bare__free(al(ctx), b->map, (size_t)b->map_cap * sizeof *b->map);
}

void bare__a11y_free(BareContext *ctx) {
    for (int i = 0; i < 2; i++) {
        BareA11yBuf *b = ctx->a11y[i];
        if (!b) continue;
        bare__a11y_buf_free(ctx, b);
        bare__free(al(ctx), b, sizeof *b);
        ctx->a11y[i] = NULL;
    }
    bare__free(al(ctx), ctx->a11y_text, ctx->a11y_text_size);
    bare__free(al(ctx), ctx->announce, ctx->announce_size);
}
