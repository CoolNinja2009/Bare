/* aim.c: see aim.h. */
#include "aim.h"
#include "run.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define STILL_FRAMES 300    /* 5 s of the virtual clock for something to stop moving */
#define MATCHES      5      /* so many are printed */

/* ---- windows ------------------------------------------------------------------ */

void *bare__aim_window(void) {
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        const BareContext *ctx = bare__window_ctx(w);
        if (ctx && ctx->hit_count > 0) return w;
    }
    return NULL;
}

bool bare__aim_open(const void *window) {
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) if (w == window) return true;
    return false;
}

/* ---- finding ------------------------------------------------------------------- */

static const char *printed(const BareSeenList *l, int i) {
    static char text[BARE_SEEN_LINE];
    bare__seen_print(l, i, false, text, sizeof text);
    return text;
}

static bool refuse(const BareSeenList *l, int i, const char *why) {
    bare__test_fail("%s", why);
    bare__test_line("  found    %s", printed(l, i));
    return false;
}

static bool no_match(const BareSeenList *l, const BareTarget *t, BareHold lost) {
    if (lost == BARE_GONE) { bare__test_fail("it went away when the mouse was over it"); return false; }
    bare__test_fail("no element matches");
    for (int i = 0; t->role == BARE_ROLE_TEXT && t->has_name && i < l->count; i++) {
        const BareSeen *s = &l->at[i];
        if (!s->name || strcmp(s->name, t->name)) continue;
        bare__test_line("  instead  %s", printed(l, i));
        bare__test_line("  the text in a control is its name, so write %s and that name", bare__role_name(s->role));
        break;
    }
    return false;
}

bool bare__aim_find(const BareTarget *t, BareHold lost, void **window, BareSeenList *l, int *found) {
    int at[MATCHES];
    *window = bare__aim_window();
    if (!*window) { bare__test_fail("no window is open"); return false; }
    *l = bare__inspect(bare__window_ctx(*window), false);
    int n = bare__find(l, t, at, MATCHES);
    if (n == 1) { *found = at[0]; return true; }
    if (!n) return no_match(l, t, lost);
    bare__test_fail("%d elements match, and it must be one: add an #id or in and what it is in", n);
    for (int i = 0; i < n && i < MATCHES; i++) bare__test_line("  match    %s", printed(l, at[i]));
    if (n > MATCHES) bare__test_line("  and %d more", n - MATCHES);
    return false;
}

const char *bare__aim_focused(BareContext *ctx) {
    BareSeenList l = bare__inspect(ctx, false);
    for (int i = 0; i < l.count; i++) if (l.at[i].focused) return printed(&l, i);
    return NULL;
}

/* ---- what the mouse hits ------------------------------------------------------------ */

static bool inside(BareRect r, BareVec2 p) { return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h; }
static BareVec2 middle(BareRect r) { return (BareVec2){ r.x + r.w * 0.5f, r.y + r.h * 0.5f }; }

static bool same_rect(BareRect a, BareRect b) {
    return fabsf(a.x - b.x) < 0.01f && fabsf(a.y - b.y) < 0.01f && fabsf(a.w - b.w) < 0.01f && fabsf(a.h - b.h) < 0.01f;
}

static bool in_chain(const BareContext *ctx, int hit, BareId id) {
    BareChain c;
    bare__hit_chain(ctx, hit, &c);
    return bare__chain_has(&c, id);
}

/* What a user would name when hit i is in the way of element `of`: the nearest thing around the hit that a test can see, a text only
 * when there is nothing better. A box that nothing is known about is found by its line in the source. */
static void name_hit(BareContext *ctx, int i, int of, char *out, size_t size) {
    out[0] = 0;
    for (int bar = i; bar >= 0; bar = ctx->hits[bar].parent)
        if (ctx->hits[bar].bar) { snprintf(out, size, "a scrollbar"); return; }
    for (int texts = 0; texts < 2; texts++) {
        BareSeenList l = bare__inspect(ctx, false);
        for (int h = i; h >= 0; h = ctx->hits[h].parent) {
            int around = of;
            while (around >= 0 && around != h) around = ctx->hits[around].parent;
            if (around == h) break;   /* both are in it */
            for (int k = 0; k < l.count; k++) {
                if (l.at[k].hit != h || (l.at[k].text && !texts)) continue;
                bare__seen_print(&l, k, false, out, size);
                return;
            }
        }
        if (texts) break;
        l = bare__inspect(ctx, true);
        for (int k = 0; k < l.count; k++) {
            if (l.at[k].hit != i || l.at[k].text) continue;
            bare__seen_print(&l, k, false, out, size);
            const char *file = l.at[k].file ? l.at[k].file : "?";
            for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
            size_t n = strlen(out);
            snprintf(out + n, size - n, " from %s:%d", file, l.at[k].line);
            return;
        }
    }
}

/* The hit at the point has the element in its chain, and a press would get to it. *top: that hit. */
static bool hits(const BareContext *ctx, const BareSpot *s, int *top) {
    *top = bare__hit_find(ctx, s->at);
    return *top >= 0 && in_chain(ctx, *top, s->id) && !(s->presses && ctx->hits[*top].disabled);
}

static bool refuse_covered(BareContext *ctx, const BareSpot *s, int top) {
    static char by[BARE_SEEN_LINE], why[BARE_SEEN_LINE + 100];
    BareSeenList l = bare__inspect(ctx, false);
    int i = 0;
    while (i < l.count && l.at[i].id != s->id) i++;
    if (i == l.count) { bare__test_fail("it went away"); return false; }
    int hit = l.at[i].hit, around = hit;
    while (around >= 0 && around != top) around = ctx->hits[around].parent;   /* what it is in doesn't cover it */
    by[0] = 0;
    if (top >= 0 && around < 0) name_hit(ctx, top, hit, by, sizeof by);       /* l is gone after it */
    if (top >= 0 && in_chain(ctx, top, s->id)) snprintf(why, sizeof why, "its middle is %s, which takes the click and does nothing", by);
    else if (ctx->hits[hit].passthrough) snprintf(why, sizeof why, "the mouse goes through it: it is .passthrough");
    else if (by[0]) snprintf(why, sizeof why, "covered by %s", by);
    else snprintf(why, sizeof why, "the mouse doesn't hit it in its middle");
    l = bare__inspect(ctx, false);   /* name_hit asked for another list */
    return refuse(&l, i, why);
}

/* Where to point at it: its middle, or that of the part in view when it is larger than what it is in, or half of it can't be reached. */
static bool point_of(const BareSeen *e, BareVec2 *at) {
    *at = middle(e->rect);
    if (inside(e->visible, *at)) return true;
    *at = middle(e->visible);
    return e->visible.w > 0 && e->visible.h > 0;
}

/* Can the ID only be this element's? The app gave it, or it is the only element that its source line declares. Bare counts the others of a
 * line, and when one goes away its number is the next one's: a click would then land on another button. */
static bool sure_id(const BareSeenList *l, int i) {
    const BareSeen *e = &l->at[i];
    if (e->app_id) return true;
    for (int k = 0; k < l->count; k++) {
        const BareSeen *o = &l->at[k];
        if (k != i && o->line == e->line && (!o->file || !e->file || !strcmp(o->file, e->file))) return false;
    }
    return true;
}

/* The element that was aimed at before, by its ID: a click or the mouse can change its name. It must still fit the target if the ID isn't
 * sure; and if exactly one other element fits it, that one is meant. -1: gone, or never aimed at. */
static int known(const BareSpot *s, const BareSeenList *l) {
    int i = 0, at[8];
    if (!s->id) return -1;
    while (i < l->count && l->at[i].id != s->id) i++;
    if (i == l->count || l->at[i].role != s->role) return -1;
    int n = bare__find(l, s->target, at, 8);
    for (int k = 0; k < n && k < 8; k++) if (at[k] == i) return i;
    return s->sure && n != 1 ? i : -1;
}

/* It is the one to follow from now on. */
static void take(BareSpot *s, const BareSeenList *l, int i, BareVec2 at) {
    s->id = l->at[i].id;
    s->role = l->at[i].role;
    s->sure = sure_id(l, i);
    s->rect = l->at[i].rect;
    s->at = at;
}

/* ---- aiming --------------------------------------------------------------------------- */

BareActResult bare__aim(BareSpot *s) {
    BareSeenList l;
    int i, top;
    s->window = bare__aim_window();
    l = bare__inspect(bare__window_ctx(s->window), false);
    if ((i = known(s, &l)) < 0 && !bare__aim_find(s->target, s->lost, &s->window, &l, &i)) return BARE_ACT_FAILED;
    BareContext *ctx = bare__window_ctx(s->window);
    const BareSeen *e = &l.at[i];
    const char *why = NULL;
    BareVec2 at;
    if (e->disabled) why = "disabled";
    else if (ctx->elems[e->hit].opacity < 0.01f) why = "it is fully transparent";
    else if (!(e->rect.w > 0 && e->rect.h > 0)) why = "it has no size";
    if (why) { refuse(&l, i, why); return BARE_ACT_FAILED; }
    bool seen = point_of(e, &at);
    if (!inside(e->visible, middle(e->rect))) {
        if (!s->shown) {
            s->shown = true;
            s->aimed = false;
            bare_ctx_a11y_act(ctx, e->id, BARE_A11Y_SHOW, NULL);
            return BARE_ACT_FRAME_SETTLE;
        }
        if (!seen) {
            BareRect r = e->rect;
            bool out = r.x >= ctx->width || r.y >= ctx->height || r.x + r.w <= 0 || r.y + r.h <= 0;
            refuse(&l, i, out ? "it is outside the window, and nothing scrolls to it"
                              : "it is cut off by what it is in, and nothing scrolls to it");
            return BARE_ACT_FAILED;
        }
    }
    bool still = s->aimed && e->id == s->id && same_rect(e->rect, s->rect);
    s->aimed = true;
    take(s, &l, i, at);
    if (!still) {
        if (++s->frames <= STILL_FRAMES) return BARE_ACT_FRAME;
        refuse(&l, i, "it never stops moving");
        return BARE_ACT_FAILED;
    }
    if (s->loose || hits(ctx, s, &top)) return BARE_ACT_DONE;
    refuse_covered(ctx, s, top);
    return BARE_ACT_FAILED;
}

BareHold bare__aim_holds(const BareSpot *s, bool same_place) {
    int top;
    if (!bare__aim_open(s->window)) return BARE_GONE;
    BareContext *ctx = bare__window_ctx(s->window);
    BareSeenList l = bare__inspect(ctx, false);
    int i = known(s, &l);
    if (i < 0) return BARE_GONE;
    if (same_place && !same_rect(l.at[i].rect, s->rect)) return BARE_MOVED;
    return !l.at[i].disabled && hits(ctx, s, &top) ? BARE_HOLDS : BARE_COVERED;
}

bool bare__aim_end(BareSpot *s, const BareSpot *dragged, bool *moved) {
    int top;
    BareVec2 at;
    BareContext *ctx = bare__window_ctx(s->window);
    BareSeenList l = bare__inspect(ctx, false);
    int i = known(s, &l);
    if (s->window != dragged->window || (i < 0 && bare__find(&l, s->target, &i, 1) != 1)) { bare__test_fail("what it is dragged to went away"); return false; }
    if (l.at[i].disabled) return refuse(&l, i, "what it is dragged to became disabled");
    if (!point_of(&l.at[i], &at)) return refuse(&l, i, "the two ends of the drag can't be seen at the same time");
    bool other = fabsf(at.x - s->at.x) >= 0.01f || fabsf(at.y - s->at.y) >= 0.01f;
    take(s, &l, i, at);
    if (moved && (*moved = other)) return true;
    return hits(ctx, s, &top) || (top >= 0 && in_chain(ctx, top, dragged->id)) || refuse_covered(ctx, s, top);
}

bool bare__aim_lost(const BareSpot *s) {
    bare__test_fail(s->lost == BARE_GONE ? "it went away when the mouse was over it"
                    : s->lost == BARE_MOVED ? "it moved away when the mouse was over it"
                                            : "something else covers it when the mouse is over it");
    return false;
}
