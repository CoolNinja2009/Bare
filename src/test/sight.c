/* sight.c: see sight.h. */
#include "sight.h"
#include "run.h"
#include "../core/internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- what covers it ----------------------------------------------------------------- */

static float corner_of(const BareContext *ctx, int i) {
    BareRect r = ctx->hits[i].rect;
    float s = ctx->scale;
    return bare__corner(ctx, &ctx->elems[i], (BareRect){ r.x * s, r.y * s, r.w * s, r.h * s }) / s;
}

/* Is the point in what box i paints? Its edges are drawn on whole pixels, so a small part of one doesn't count. */
static bool paints(const BareContext *ctx, int i, float radius, BareVec2 p) {
    const float play = 0.25f;
    BareRect r = ctx->hits[i].rect, c = ctx->hits[i].clip;
    if (p.x < r.x - play || p.y < r.y - play || p.x > r.x + r.w + play || p.y > r.y + r.h + play) return false;
    if (p.x < c.x - play || p.y < c.y - play || p.x > c.x + c.w + play || p.y > c.y + c.h + play) return false;
    float x = fabsf(p.x - (r.x + r.w * 0.5f)) - (r.w * 0.5f - radius), y = fabsf(p.y - (r.y + r.h * 0.5f)) - (r.h * 0.5f - radius);
    return x <= 0 || y <= 0 || x * x + y * y <= (radius + play) * (radius + play);
}

/* Box j hides all of i that is in view. What a box paints has no dents, so the outermost points of i are enough: the corners of its part in
 * view, or some points along a round corner of its own. */
static bool hides(const BareContext *ctx, int j, int i, BareRect v) {
    const BareElem *e = &ctx->elems[j];
    if (e->text || e->glass || e->box.color.a < 255 || e->opacity < 0.999f) return false;
    BareRect r = ctx->hits[i].rect;
    float radius = corner_of(ctx, j), own = ctx->elems[i].text ? 0 : corner_of(ctx, i);
    for (int k = 0; k < 4; k++) {
        bool right = k & 1, low = k & 2;
        BareVec2 p = { right ? v.x + v.w : v.x, low ? v.y + v.h : v.y }, q = { right ? r.x + r.w : r.x, low ? r.y + r.h : r.y };
        if (own <= 0 || fabsf(p.x - q.x) > 0.01f || fabsf(p.y - q.y) > 0.01f || v.w < own || v.h < own) {
            if (!paints(ctx, j, radius, p)) return false;
            continue;
        }
        for (int a = 0; a <= 8; a++) {
            float turn = (float)a * 0.19634954f, x = own * (1 - cosf(turn)), y = own * (1 - sinf(turn));   /* a quarter in 8 steps */
            if (!paints(ctx, j, radius, (BareVec2){ right ? q.x - x : q.x + x, low ? q.y - y : q.y + y })) return false;
        }
    }
    return true;
}

/* The box that covers hit i, -1: none. It is painted later, isn't in i, and hides it alone. Not judged, so that nothing a user sees is called
 * covered: translucent boxes, glass, images, and several boxes that hide it together. */
static int cover_of(const BareContext *ctx, int i, BareRect visible) {
    int j = i + 1;
    while (j < ctx->elem_count && ctx->elems[j].parent >= i) j++;   /* its own children: the order is that of the tree */
    for (; j < ctx->elem_count; j++) if (hides(ctx, j, i, visible)) return j;
    return -1;
}

static void name_cover(const BareContext *ctx, const BareSeenList *l, int j, int i, char *out, size_t size) {
    for (int h = j; h >= 0; h = ctx->elems[h].parent) {
        int around = i;
        while (around >= 0 && around != h) around = ctx->elems[around].parent;
        if (around == h) break;   /* both are in it */
        if (ctx->hits[h].bar) { snprintf(out, size, "a scrollbar"); return; }
        for (int k = 0; k < l->count; k++) {
            if (l->at[k].hit != h || !bare__seen_listed(&l->at[k])) continue;
            bare__seen_print(l, k, false, out, size);
            return;
        }
    }
    const BareElem *e = &ctx->elems[j];
    BareRect r = ctx->hits[j].rect;
    const char *file = e->file ? e->file : "?";
    for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
    snprintf(out, size, "box [%.0f,%.0f %.0fx%.0f] from %s:%d", (double)r.x, (double)r.y, (double)r.w, (double)r.h, file, e->line);
}

/* ---- what is in view of it ------------------------------------------------------------- */

/* A hair of a row isn't the row: half of it has to be in view, or 8 pixels, or all that the box around it can show. */
static bool enough(float seen, float size, float room) {
    return seen > 0 && seen + 0.01f >= BARE__MIN(BARE__MIN(size * 0.5f, 8.0f), room);
}

const char *bare__unseen(const BareContext *ctx, const BareSeenList *l, int i, bool mark) {
    static char why[BARE_SEEN_LINE + 100], by[BARE_SEEN_LINE];
    const BareSeen *s = &l->at[i];
    if (ctx->elems[s->hit].opacity < 0.01f) return mark ? "fully transparent" : "it is fully transparent";
    if (!(s->rect.w > 0 && s->rect.h > 0)) return mark ? "has no size" : "it has no size";

    BareVec2 room = { ctx->width, ctx->height };
    bool scrolls = false, clips = false;
    for (int p = ctx->elems[s->hit].parent; p >= 0; p = ctx->elems[p].parent) {
        const BareElem *e = &ctx->elems[p];
        scrolls = scrolls || e->box.scroll;
        if (clips || !(e->box.scroll || e->box.clip)) continue;
        BareRect c = bare__clip_rect(e);
        room = (BareVec2){ c.w, c.h };
        clips = true;
    }
    bool wide = enough(s->visible.w, s->rect.w, room.x), high = enough(s->visible.h, s->rect.h, room.y);
    const char *how = scrolls ? ". A hover of it in the line before scrolls to it" : "";
    if (!wide || !high) {
        float strip = !wide && (high || s->visible.w < s->visible.h) ? s->visible.w : s->visible.h;
        if (!(s->visible.w > 0 && s->visible.h > 0)) {
            if (mark) return "out of sight";
            snprintf(why, sizeof why, "it is out of sight%s", scrolls ? how : ": outside the window, or cut off by what it is in");
        } else {
            int tenths = (int)(strip * 10);
            snprintf(why, sizeof why, tenths % 10 ? "only a %d.%d px strip " : "only a %d px strip ", tenths / 10, tenths % 10);
            size_t n = strlen(why);
            snprintf(why + n, sizeof why - n, mark ? "in view" : "of it is in view%s", how);
        }
        return why;
    }
    int j = cover_of(ctx, s->hit, s->visible);
    if (j < 0) return NULL;
    name_cover(ctx, l, j, s->hit, by, sizeof by);
    snprintf(why, sizeof why, "covered by %s", by);
    return why;
}

void bare__sight_mark(const BareContext *ctx, const BareSeenList *l, int i, char *out, size_t size) {
    const char *why = bare__unseen(ctx, l, i, true);
    snprintf(out, size, "%s%s", why ? "   ! " : "", why ? why : "");
}

static bool has_letters(const BareText *t) {
    for (int i = 0; i < t->line_count; i++) if (t->lines[i].width > 0) return true;
    return false;
}

/* The box around everything: what covers a part of it is a dialog more likely than another layer. */
static bool is_page(const BareContext *ctx, int i) {
    const BareElem *e = &ctx->elems[i];
    if (i > 0 && e->parent > 0) return false;
    return i <= 0 || ctx->elems[0].child_count == 1 || (e->rect.w >= ctx->width && e->rect.h >= ctx->height);
}

/* Does the box lie under another layer of the same thing? Like the track of a slider under what fills it: both are in one element that a target can
 * mean, or side by side in one box. */
static bool is_layer(const BareContext *ctx, const BareSeenList *l, int i) {
    int hit = l->at[i].hit, in = ctx->elems[hit].parent, thing = l->at[i].parent;
    int by = cover_of(ctx, hit, l->at[i].visible);
    bool beside = in >= 0 && bare__is_leaf(ctx, hit) && !is_page(ctx, in);
    while (thing >= 0 && !bare__seen_listed(&l->at[thing])) thing = l->at[thing].parent;
    for (; by >= 0; by = ctx->elems[by].parent)
        if ((thing >= 0 && by == l->at[thing].hit) || (beside && ctx->elems[by].parent == in)) return true;
    return false;
}

/* Bare's own scrollbar that is hidden now, a box that only makes room, a text without letters (an empty line of an editor) and the layers of one
 * thing are as they should be. Apart from the text, that is only for boxes that no target can mean. */
static bool on_purpose(const BareContext *ctx, const BareSeenList *l, int i, bool covered) {
    const BareSeen *s = &l->at[i];
    if (s->text && !has_letters(ctx->elems[s->hit].text)) return true;
    if (bare__seen_listed(s)) return false;
    if (s->own) return true;
    const BareElem *e = &ctx->elems[s->hit];
    if (e->opacity < 0.01f || e->text) return false;
    if (!(s->rect.w > 0 && s->rect.h > 0)) return bare__is_leaf(ctx, s->hit);
    return covered && is_layer(ctx, l, i);
}

/* What is wrong with where it is, for a list of all elements. size: BARE_SEEN_LINE + 100 holds them all. */
static void layout_marks(const BareContext *ctx, const BareSeenList *l, int i, char *out, size_t size) {
    const BareSeen *s = &l->at[i];
    const char *why = bare__unseen(ctx, l, i, true);
    bool covered = why && !strncmp(why, "covered", 7);
    int n = 0;
    out[0] = 0;
    if (why && !on_purpose(ctx, l, i, covered)) n = snprintf(out, size, "   ! %s", why);
    if (s->cut_text) n += snprintf(out + n, size - (size_t)n, "   ! cut");
    else if (s->shown < 1 && (!why || covered)) {
        int percent = (int)((1 - s->shown) * 100 + 0.5f);
        n += snprintf(out + n, size - (size_t)n, "   ! clipped %d%%", percent < 1 ? 1 : percent > 99 ? 99 : percent);
    }
    if (s->overflow > 0) snprintf(out + n, size - (size_t)n, "   ! overflows by %.0f px", (double)s->overflow);
}

/* A row or column that is as large as its content has nothing to give to a .width = BARE_GROW in it. Only said when that is
 * what happened: the parent has no .width, and nothing around it made it wider than the content. */
static const BareElem *gave_no_room(const BareContext *ctx, const BareElem *e) {
    if (e->box.width != BARE_GROW || e->parent < 0) return NULL;
    const BareElem *p = &ctx->elems[e->parent];
    return p->box.width == 0 && !p->box.scroll && fabsf(p->target.w - p->fit[0]) < 0.5f ? p : NULL;
}

bool bare__cramped(const BareContext *ctx, const BareSeenList *l, int i, bool mark, char *out, size_t size) {
    out[0] = 0;
    const BareElem *e = &ctx->elems[l->at[i].hit];
    if (e->rect.w <= 0 || e->rect.h <= 0) return false;
    bool slider = e->slider && e->rect.w <= BARE__KNOB;
    /* A field grows with what is typed into it: only an empty one is certain to be no larger than its padding. */
    bool field = (e->focus & BARE__FOCUS_FIELD) && !(e->focus & BARE__FOCUS_EDITOR) &&
                 e->rect.w - e->box.pad.left - e->box.pad.right < 1;
    const BareElem *p = slider || field ? gave_no_room(ctx, e) : NULL;
    if (!slider && !p) return false;
    int n = snprintf(out, size, "%sonly %.0f wide%s", mark ? "" : "is ", (double)e->rect.w,
                     slider ? (mark ? ", can't be moved" : ", so it can't be moved")
                            : (mark ? " while empty" : " while it is empty"));
    if (!p || n < 0 || (size_t)n >= size) return true;
    const char *file = p->file ? p->file : "?";
    for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
    const char *kind = p->box.dir == BARE_ROW ? "row" : p->box.dir == BARE_COLUMN ? "column" : "box";
    snprintf(out + n, size - (size_t)n, ": %s.width = BARE_GROW needs a %s with a .width too (%s:%d)", mark ? "" : "its ",
             kind, file, p->line);
    return true;
}

static float side(const BareBox *b, int a) { return a ? b->height : b->width; }

static float pads(const BareElem *e, int a) { return a ? e->box.pad.top + e->box.pad.bottom : e->box.pad.left + e->box.pad.right; }
static bool fits(float side) { return side == 0 && !signbit(side); }   /* -0 is BARE_ZERO */
static bool along(const BareElem *e, int a) { return e->box.dir == (a ? BARE_COLUMN : BARE_ROW); }

/* What the content of a box can't do without along an axis. The box's own .minc is less if it has a size of its own, and the root's is the
 * size of the window. */
static float least_room(const BareContext *ctx, int i, int a) {
    const BareElem *e = &ctx->elems[i];
    bool sum = along(e, a);
    float room = sum && e->child_count > 1 ? e->box.gap * (float)(e->child_count - 1) : 0;
    if (sum && e->virt) room += e->lead + e->tail;
    for (int c = e->first_child; c >= 0; c = ctx->elems[c].next_sibling) {
        float least = ctx->elems[c].minc[a];
        room = sum ? room + least : BARE__MAX(room, least);
    }
    return room + pads(e, a);
}

/* Its content sticks out of it, however much room there is around it. */
static bool too_small(const BareContext *ctx, int i, int a) { return least_room(ctx, i, a) > ctx->elems[i].minc[a] + 0.5f; }

/* A larger window would have room for it: nothing in the layout grows along with the window by more than its content asks for. */
static bool window_would_do(const BareContext *ctx, int target, int a, float window, float end) {
    if (least_room(ctx, 0, a) + 0.5f < end) return false;   /* something is larger than its content, as with BARE_PERCENT */
    for (int p = ctx->elems[target].parent; p > 0; p = ctx->elems[p].parent) if (too_small(ctx, p, a)) return false;
    for (int i = 1; i < ctx->elem_count; i++) {
        const BareElem *e = &ctx->elems[i];
        float s = side(&e->box, a);
        if (e->own || e->box.position == BARE_ABSOLUTE) continue;
        if (s <= -2 || fabsf(s - window) < 0.5f) return false;   /* a percentage, or bare_window_size() */
    }
    return true;
}

/* The box that surely shows the target after a .scroll along an axis, 0: none does. outer: the outermost one around it, with the window for
 * itself. A child that fills its parent across is never larger than the parent, so there is nothing to scroll in the parent: then it is
 * the child that has to. */
static int box_to_scroll(const BareContext *ctx, int target, int outer, int a, float window) {
    const BareElem *el = ctx->elems;
    int path[BARE__MAX_DEPTH + 1], n = 0, at;   /* from the target out */
    for (int p = target; p > 0; p = el[p].parent) {
        if (n > BARE__MAX_DEPTH) return 0;
        path[n++] = p;
    }
    for (int i = 1; i < ctx->elem_count; i++) if (side(&el[i].box, a) <= -2) return 0;   /* a percentage: of what, changes with the .scroll */
    float own = side(&el[outer].box, a), view = window - pads(&el[0], a) - pads(&el[outer], a);
    if (!fits(own) && own != BARE_GROW) return 0;
    for (at = n - 1; at > 0; at--) {
        const BareElem *e = &el[path[at]], *child = &el[path[at - 1]];
        float s = side(&child->box, a);
        if (along(e, a) || (s != BARE_GROW && !(fits(s) && e->box.align == BARE_STRETCH))) break;
        view -= pads(child, a);
    }
    if (at <= 0) return 0;
    int box = path[at];
    const BareElem *b = &el[box];
    if (box != outer && own != BARE_GROW) return 0;   /* as large as what else is in it */
    /* The start of a child in the middle or at the end is before that of the box, where no scrolling gets to. */
    if (!along(b, a) && b->box.align != BARE_START && b->box.align != BARE_STRETCH && b->box.align != 0) return 0;
    for (int k = 1; k < at; k++) if (too_small(ctx, path[k], a)) return 0;
    if (view < (a ? el[target].rect.h : el[target].rect.w)) return 0;

    /* With it the boxes around it have to fit into the window. */
    float least = 0;
    for (int k = at; k < n; k++) {
        const BareElem *e = &el[path[k]];
        if (k > at && along(&el[0], a))   /* across the root the outermost box has the window's size anyway */
            for (int c = e->first_child; c >= 0; c = el[c].next_sibling) if (c != path[k - 1]) least = BARE__MAX(least, el[c].minc[a]);
        least = BARE__MAX(least + pads(e, a), a ? e->box.min_height : e->box.min_width);
    }
    return least <= window - pads(&el[0], a) + 0.5f ? box : 0;
}

static float room_in(const BareElem *e, int a) { return (a ? e->rect.h : e->rect.w) - pads(e, a); }

/* A box that scrolls can be squeezed on both axes. True: it keeps its size on this one, as its content isn't what held it there, or as
 * there is room for all. */
static bool keeps_size(const BareContext *ctx, int i, int a) {
    const BareElem *e = &ctx->elems[i], *parent = &ctx->elems[e->parent];
    float s = side(&e->box, a), size = a ? e->rect.h : e->rect.w;
    if (!fits(s) && s != BARE_GROW) return true;
    if (!along(parent, a)) return s == BARE_GROW || size <= room_in(parent, a) + 0.5f;
    if (s == BARE_GROW) return size > e->minc[a] + 0.5f;
    float all = parent->child_count > 1 ? parent->box.gap * (float)(parent->child_count - 1) : 0;
    for (int c = parent->first_child; c >= 0; c = ctx->elems[c].next_sibling) {
        const BareElem *k = &ctx->elems[c];
        float now = a ? k->rect.h : k->rect.w;
        if (fits(side(&k->box, a)) && now < k->fit[a] - 0.5f) return false;
        all += now;
    }
    return all <= room_in(parent, a) + 0.5f;
}

bool bare__outgrown(const BareContext *ctx, const BareSeenList *l, int i, int *w, int *h, char *scroll, size_t size) {
    const float window[2] = { ctx->width, ctx->height };
    BareRect r = l->at[i].rect;
    const float end[2] = { r.x + r.w, r.y + r.h };
    bool past[2] = { end[0] > window[0] + 0.5f, end[1] > window[1] + 0.5f };
    int target = l->at[i].hit, outer = target, needs[2];
    scroll[0] = 0;
    *w = *h = 0;
    if ((!past[0] && !past[1]) || r.x < -0.5f || r.y < -0.5f) return false;   /* before the window's start neither way out gets to it */
    /* Cut off by a box around it, or put there on purpose. */
    for (int p = outer; p > 0; p = ctx->elems[p].parent) {
        const BareBox *b = &ctx->elems[p].box;
        if (b->position == BARE_ABSOLUTE || b->offset.x || b->offset.y || b->scale != 1 || (p != target && (b->clip || b->scroll))) return false;
        outer = p;
    }
    bool would = true;
    for (int a = 0; a < 2; a++) {
        if (past[a]) would = would && window_would_do(ctx, target, a, window[a], end[a]);
        needs[a] = (int)ceilf(past[a] ? least_room(ctx, 0, a) - 0.01f : window[a]);
    }
    if (would) *w = needs[0], *h = needs[1];

    int box = -1;
    char grow[64] = "", where[128] = "";
    for (int a = 0; a < 2; a++) {
        if (!past[a]) continue;
        int one = outer != target && ctx->elems[0].child_count == 1 ? box_to_scroll(ctx, target, outer, a, window[a]) : 0;
        box = box < 0 || box == one ? one : 0;
        if (side(&ctx->elems[outer].box, a) == 0) snprintf(grow + strlen(grow), sizeof grow - strlen(grow), "%s = BARE_GROW, ", a ? ".height" : ".width");
    }
    for (int a = 0; a < 2 && box > 0; a++) {   /* a .scroll clips on both axes */
        if (past[a]) continue;
        BareRect b = ctx->elems[box].rect;
        float from = a ? b.y : b.x, to = from + (a ? b.h : b.w);
        bool in = (a ? r.y : r.x) > from - 0.5f && end[a] < to + 0.5f;
        for (int p = box; p > 0 && in; p = ctx->elems[p].parent) in = keeps_size(ctx, p, a);
        if (!in) box = 0;
    }
    if (box > 0) {
        const BareElem *e = &ctx->elems[box];
        if (ctx->elems[target].parent != box && e->file) {   /* there are more boxes around it */
            const char *file = e->file;
            for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
            snprintf(where, sizeof where, " (%.100s:%d)", file, e->line);
        }
        snprintf(scroll, size, "give the %s around it%s %s.scroll = BARE_SCROLL_%s", e->box.dir == BARE_ROW ? "row" : e->box.dir == BARE_COLUMN ? "column" : "box",
                 where, grow, past[0] && past[1] ? "BOTH" : past[0] ? "X" : "Y");
    }
    return would || box > 0;
}

void bare__tree_line(const BareContext *ctx, const BareSeenList *l, int i, bool all, char *out, size_t size) {
    static char line[BARE_SEEN_LINE], more[BARE_SEEN_LINE], hidden[BARE_SEEN_LINE + 100];
    const BareSeen *s = &l->at[i];
    (all ? layout_marks : bare__sight_mark)(ctx, l, i, hidden, sizeof hidden);
    static char room[256];
    if (bare__cramped(ctx, l, i, true, room, sizeof room)) {
        size_t at = strlen(hidden);
        snprintf(hidden + at, sizeof hidden - at, "   ! %s", room);
    }
    if (bare__seen_listed(s)) {
        bare__seen_print(l, i, true, line, sizeof line);
        bare__seen_hint(l, i, more, sizeof more);
        snprintf(out, size, "%s%s%s", line, hidden, more);
        return;
    }
    /* In brackets, as no target can mean it: only the source says what it is. */
    size_t in = 0;
    for (int p = s->parent; p >= 0 && in + 3 < sizeof more; p = l->at[p].parent) more[in++] = ' ', more[in++] = ' ';
    more[in] = 0;
    const char *file = s->file ? s->file : "?";
    for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
    bare__seen_print(l, i, false, line, sizeof line);
    const char *place = strrchr(line, '[');
    snprintf(out, size, "%s(box) %s   from %s:%d%s", more, place ? place : "", file, s->line, hidden);
}

int bare__pick(const BareContext *ctx, const BareSeenList *l, const BareTarget *t, bool seen, int *out, int max) {
    int n = bare__find(l, t, out, max), count = 0;
    int *at = n > 1 ? malloc((size_t)n * sizeof *at) : NULL;
    if (!at) return n;
    bare__find(l, t, at, n);
    for (int k = 0; k < n; k++) {
        const BareSeen *s = &l->at[at[k]];
        bool counts = seen ? !bare__unseen(ctx, l, at[k], true) : ctx->elems[s->hit].opacity >= 0.01f && s->rect.w > 0 && s->rect.h > 0;
        if (counts) at[count++] = at[k];
    }
    if (count == 1 || (count && !seen)) {   /* a check that can't tell lists all of them, with what hides some */
        n = count;
        for (int k = 0; k < n && k < max; k++) out[k] = at[k];
    }
    free(at);
    return n;
}

/* ---- long lists ----------------------------------------------------------------------------- */

static bool in_elem(const BareContext *ctx, int i, int of) {
    while (i > of) i = ctx->elems[i].parent;
    return i == of;
}

static bool leaves_out(const BareElem *e) { return e->virt && (e->lead > 0 || e->tail > 0); }

bool bare__rows_left_out(const BareContext *ctx) {
    for (int e = 0; e < ctx->elem_count; e++) if (leaves_out(&ctx->elems[e])) return true;
    return false;
}

/* #row[4000] may be a row when there is a #row[3], and #anna when there is a #bob. */
static bool like_it(const BareSeen *s, const BareTarget *t) {
    size_t n = strlen(t->id);
    if (!s->id_name) return false;
    if (!t->has_index && !strchr(s->id_name, '[')) return true;
    return !strncmp(s->id_name + 1, t->id, n) && (!s->id_name[n + 1] || s->id_name[n + 1] == '[');
}

/* The rows of e may have t. *list: the element of the list that has a line of its own, -1 if there is none. */
static bool may_have(const BareContext *ctx, const BareSeenList *l, const BareTarget *t, int e, int *list) {
    bool may = !t->id[0];
    *list = -1;
    for (int k = 0; k < l->count; k++) {
        int of = e;
        if (l->at[k].hit != e && in_elem(ctx, l->at[k].hit, e) && like_it(&l->at[k], t)) may = true;
        while (of >= 0 && of != l->at[k].hit) of = ctx->elems[of].parent;
        if (of >= 0 && bare__seen_listed(&l->at[k])) *list = k;   /* the last one is the nearest */
    }
    return may;
}

/* A number is only a guess at the place: a list can be sorted or filtered. */
void bare__say_rows(const BareContext *ctx, const BareSeenList *l, const BareTarget *t) {
    static char name[BARE_SEEN_LINE];
    int list = -1, at = -1;
    bool place = false;
    for (int e = 0; e < ctx->elem_count && !place; e++) {
        int of;
        if (!leaves_out(&ctx->elems[e]) || !may_have(ctx, l, t, e, &of)) continue;
        place = t->has_index && t->index < (uint32_t)ctx->elems[e].virt_count;
        if (at < 0 || place) at = e, list = of;
    }
    if (at < 0) return;
    if (list < 0) {   /* scroll ... to needs a target for the list; for pixels, a row in it will do */
        int row = 0;
        while (row < l->count && !(in_elem(ctx, l->at[row].hit, at) && !bare__unseen(ctx, l, row, true))) row++;
        name[0] = 0;
        if (row < l->count) bare__seen_short(&l->at[row], name, sizeof name);
        bare__test_line("  a long list has only the rows in view, and this may be another: scroll it by pixels on a row%s%s%s", name[0] ? ", as in scroll " : "",
                        name, name[0] ? " 500" : "");
        if (place) bare__test_line("  or give the list an .id: if the row's number is its place in it, scroll #ID to %u gets there", (unsigned)t->index);
        return;
    }
    bare__seen_short(&l->at[list], name, sizeof name);
    if (place) {
        bare__test_line("  a long list has only the rows in view. If its number is its place in the list, write this in the line before: scroll %s to %u", name,
                        (unsigned)t->index);
        bare__test_line("  if not, scroll the list by pixels, or filter it");
    } else if (t->id[0]) {
        bare__test_line("  a long list has only the rows in view, and this may be another: scroll %s by pixels, as in scroll %s 500, or filter it", name, name);
    } else {
        bare__test_line("  a long list has only the rows in view. If it is one of them, write this in the line before, with its place from 0: scroll %s to N", name);
    }
}
