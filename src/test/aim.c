/* aim.c: see aim.h. */
#include "aim.h"
#include "run.h"
#include "sight.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define STILL_FRAMES 300    /* 5 s of the virtual clock for something to stop moving */
#define QUOTED       1100   /* a title of 255 bytes, each as \xNN */
#define MATCHES      5      /* so many are printed */

/* ---- windows ------------------------------------------------------------------ */

static struct Picked { void *window; char title[256]; } picked, kept;

/* A user sees it, and it has had a frame. */
static bool usable(const void *w) {
    const BareContext *ctx = w && bare__headless_shown(w) ? bare__window_ctx((void *)w) : NULL;
    return ctx && ctx->hit_count > 0;
}

static void keep_title(void) {
    const char *title = bare__window_title(picked.window);
    if (title) snprintf(picked.title, sizeof picked.title, "%s", title);
}

void bare__aim_pick(void *window) {
    picked.window = window;
    keep_title();
}

void bare__aim_ahead(void) { kept = picked; }
void bare__aim_back(void) { picked = kept; }

void *bare__aim_titled(const char *title, int *count, bool *hidden) {
    void *w, *found = NULL;
    *count = 0;
    *hidden = false;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        const char *has = bare__window_title(w);
        if (!has || strcmp(has, title)) continue;
        if (!bare__headless_shown(w)) *hidden = true;
        else found = w, ++*count;
    }
    return found;
}

void *bare__aim_window(void) {
    void *w;
    if (picked.window) {
        keep_title();   /* the one that a message names when it is gone */
        return bare__aim_open(picked.window) && usable(picked.window) ? picked.window : NULL;
    }
    if (usable(w = bare__window_main())) return w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) if (usable(w)) return w;
    return NULL;
}

const char *bare__aim_title(void *window) {
    static char text[2][QUOTED];
    static int at;
    const char *title = bare__window_title(window);
    at = !at;
    bare__quote(title ? title : "", text[at], QUOTED);
    return text[at];
}

bool bare__aim_picked_closed(void) { return picked.window && !bare__aim_open(picked.window); }

const char *bare__aim_no_window_short(void) {
    if (picked.window) return bare__aim_picked_closed() ? "the window closed" : "the window is hidden";
    return bare__headless_window(0) ? "no window is on the screen" : "no window is open";
}

void bare__aim_list_windows(void) {
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++)
        bare__test_line("  open     %s%s", bare__aim_title(w), bare__headless_shown(w) ? "" : "   ! hidden");
}

bool bare__aim_no_window(void) {
    char title[QUOTED];
    bare__quote(picked.title, title, sizeof title);
    if (picked.window) bare__test_fail("the window %s %s: pick another with window \"title\"", title,
                                       bare__aim_picked_closed() ? "closed" : "is hidden now");
    else bare__test_fail("%s", bare__aim_no_window_short());
    bare__aim_list_windows();
    return false;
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

static bool plain_miss;   /* bare__aim_plain_miss */

bool bare__aim_plain_miss(void) { return plain_miss; }

static bool no_match(const BareContext *ctx, const BareSeenList *l, const BareTarget *t, BareHold lost) {
    if (lost == BARE_GONE) { bare__test_fail("it went away when the mouse was over it"); return false; }
    int at[MATCHES], n;
    const BareTarget *outer = NULL;   /* the outermost of what follows in that isn't there */
    for (const BareTarget *in = t->in; in; in = in->in) if (!bare__find(l, in, at, 1)) outer = in;
    if (outer) {
        bare__test_fail("no element matches what follows in");
        bare__say_rows(ctx, l, outer);
        bare__test_near(outer, -1);
        return false;
    }
    BareTarget anywhere = *t;
    anywhere.in = NULL;
    if (t->in && (n = bare__find(l, &anywhere, at, MATCHES)) > 0) {
        bare__test_fail("no element matches in there, only elsewhere");
        for (int i = 0; i < n && i < MATCHES; i++) bare__test_line("  found    %s", printed(l, at[i]));
        return false;
    }
    bare__test_fail("no element matches");
    bare__test_near(t, -1);
    for (int i = 0; t->role == BARE_ROLE_TEXT && t->has_name && i < l->count; i++) {
        const BareSeen *s = &l->at[i];
        if (!s->name || strcmp(s->name, t->name)) continue;
        bare__test_line("  instead  %s", printed(l, i));
        bare__test_near(t, i);
        bare__test_line("  the text in a control is its name, so write %s and that name", bare__role_name(s->role));
        return false;
    }
    bare__say_rows(ctx, l, t);
    plain_miss = true;
    return false;
}

bool bare__aim_find(const BareTarget *t, bool seen, BareHold lost, void **window, BareSeenList *l, int *found) {
    int at[MATCHES];
    char mark[BARE_SEEN_LINE + 100];
    plain_miss = false;
    *window = bare__aim_window();
    if (!*window) return bare__aim_no_window();
    BareContext *ctx = bare__window_ctx(*window);
    *l = bare__inspect(ctx, false);
    int n = bare__pick(ctx, l, t, seen, at, MATCHES);
    if (n == 1) { *found = at[0]; return true; }
    if (!n) return no_match(ctx, l, t, lost);
    bare__test_fail("%d elements match, and it must be one: add an #id or in and what it is in", n);
    for (int i = 0; i < n && i < MATCHES; i++) {
        char hint[BARE_SEEN_LINE];
        bare__seen_hint(l, at[i], hint, sizeof hint);
        bare__sight_mark(ctx, l, at[i], mark, sizeof mark);
        const char *write = strstr(hint, ": ");   /* without how many are alike: that can be another number than n */
        bare__test_line("  match    %s%s%s%s", printed(l, at[i]), mark, write ? "   ! " : "", write ? write + 2 : "");
    }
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
    if (s->window && !bare__aim_open(s->window)) {   /* not on in another window, which can have the same IDs */
        bare__test_fail(s->id ? "the window closed when the mouse was on it" : "the window closed");
        bare__aim_list_windows();
        return BARE_ACT_FAILED;
    }
    s->window = bare__aim_window();
    if (!s->window) { bare__aim_no_window(); return BARE_ACT_FAILED; }
    if (bare__headless_flags(s->window) & BARE_WINDOW_CLICK_THROUGH) {
        bare__test_fail("the mouse goes through this window: it is .click_through");
        return BARE_ACT_FAILED;
    }
    l = bare__inspect(bare__window_ctx(s->window), false);
    if ((i = known(s, &l)) < 0 && !bare__aim_find(s->target, false, s->lost, &s->window, &l, &i)) return BARE_ACT_FAILED;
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

/* ---- the end of a drag ------------------------------------------------------------------ */

#define NUDGE 3.0f

static bool differs(BareVec2 a, BareVec2 b) { return fabsf(a.x - b.x) >= 0.01f || fabsf(a.y - b.y) >= 0.01f; }

static int hit_of(const BareContext *ctx, BareId id) {
    int i = ctx->hit_count - 1;
    while (i >= 0 && ctx->hits[i].id != id) i--;
    return i;
}

/* What was under the mouse before the nudge, with all that it is in. More than fits isn't known, and so not carried. */
static struct { BareId id; float x, y; bool carried; } before[256];
static int before_count;
static BareVec2 nudged_from;

/* What the dragged element is in, as it was at the press. */
static struct { BareId id; BareRect rect; } around[BARE__MAX_DEPTH + 1];
static int around_count;

void bare__aim_hold(const BareSpot *dragged) {
    const BareContext *ctx = bare__window_ctx(dragged->window);
    around_count = 0;
    for (int h = hit_of(ctx, dragged->id); h >= 0 && around_count < BARE__MAX_DEPTH + 1; h = ctx->hits[h].parent) {
        around[around_count].id = ctx->hits[h].id;
        around[around_count++].rect = ctx->hits[h].rect;
    }
}

static bool with_mouse(float d, float mouse) { return fabsf(d) < 1 || (d * mouse > 0 && fabsf(d) <= fabsf(mouse) + 1); }

/* It is in something that the dragged element is in too, and that has gone with the mouse as a whole since the press: the row of a grip. No
 * nudge can tell that when the row is held at the end of its list. What stayed or only changed its size is a panel, and covers; so does what
 * went against the mouse or further than it. */
static bool held_along(const BareContext *ctx, int h, const BareSpot *dragged) {
    BareVec2 by = { ctx->mouse.x - dragged->at.x, ctx->mouse.y - dragged->at.y };
    for (; h >= 0; h = ctx->hits[h].parent) {
        for (int k = 0; k < around_count; k++) {
            BareRect was = around[k].rect, r = ctx->hits[h].rect;
            if (around[k].id != ctx->hits[h].id || fabsf(r.w - was.w) > 1 || fabsf(r.h - was.h) > 1) continue;
            float dx = r.x - was.x, dy = r.y - was.y;
            if ((fabsf(dx) >= 1 || fabsf(dy) >= 1) && with_mouse(dx, by.x) && with_mouse(dy, by.y)) return true;
        }
    }
    return false;
}

static void note_chain(const BareContext *ctx, int h) {
    for (; h >= 0; h = ctx->hits[h].parent) {
        int k = 0;
        while (k < before_count && before[k].id != ctx->hits[h].id) k++;
        if (k < before_count || k == (int)(sizeof before / sizeof before[0])) continue;
        before[k].id = ctx->hits[h].id;
        before[k].x = ctx->hits[h].rect.x, before[k].y = ctx->hits[h].rect.y;
        before[k].carried = false;
        before_count++;
    }
}

void bare__aim_note(const BareSpot *s) {
    const BareContext *ctx = bare__window_ctx(s->window);
    before_count = 0;
    for (int h = bare__hit_find(ctx, ctx->mouse); h >= 0; h = bare__hit_below(ctx, ctx->mouse, h)) note_chain(ctx, h);
}

/* A press at p would get to s if nothing lay over it: its part in view and its shape count, not its rect. */
static bool on_spot(const BareContext *ctx, const BareSpot *s, BareVec2 p) {
    for (int h = bare__hit_find(ctx, p); h >= 0; h = bare__hit_below(ctx, p, h)) if (in_chain(ctx, h, s->id)) return true;
    return false;
}

/* The next nudge that can tell something new: along an axis in a way that wasn't tried. What is carried may go along one axis only, or be
 * at its limit on one side. The mouse stays on s, or goes anywhere if s made room. false: there is none. */
static bool next_nudge(const BareContext *ctx, const BareSpot *s, BareVec2 *by, int *tells) {
    static const signed char ways[8][2] = { { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    bool free = !on_spot(ctx, s, nudged_from);
    for (int k = 0; k < 8; k++) {
        int x = ways[k][0], y = ways[k][1];
        *tells = (x > 0 ? 1 : x < 0 ? 2 : 0) | (y > 0 ? 4 : y < 0 ? 8 : 0);
        *by = (BareVec2){ (float)x * NUDGE, (float)y * NUDGE };
        if ((*tells & ~s->tried) && (free || on_spot(ctx, s, (BareVec2){ nudged_from.x + by->x, nudged_from.y + by->y }))) return true;
    }
    return false;
}

BareVec2 bare__aim_nudge(BareSpot *s) {
    const BareContext *ctx = bare__window_ctx(s->window);
    BareVec2 by;
    int tells;
    for (int k = 0; k < before_count && !s->nudged; k++) {
        int h = hit_of(ctx, before[k].id);
        if (h < 0 || differs((BareVec2){ before[k].x, before[k].y }, (BareVec2){ ctx->hits[h].rect.x, ctx->hits[h].rect.y })) before[k].id = 0;
    }
    if (!s->nudged) nudged_from = ctx->mouse;
    s->nudged = true;
    if (!next_nudge(ctx, s, &by, &tells)) return ctx->mouse;
    s->nudge = by;
    s->tried |= tells;
    return (BareVec2){ nudged_from.x + by.x, nudged_from.y + by.y };
}

/* It, or something it is in, went along with the mouse on an axis, in this nudge or an earlier one. A pixel of play, as apps round. */
static bool went_along(const BareContext *ctx, int h, BareVec2 nudge) {
    for (; h >= 0; h = ctx->hits[h].parent) {
        for (int k = 0; k < before_count; k++) {
            if (before[k].id != ctx->hits[h].id) continue;
            if (nudge.x != 0 && fabsf(ctx->hits[h].rect.x - before[k].x - nudge.x) <= 1) before[k].carried = true;
            if (nudge.y != 0 && fabsf(ctx->hits[h].rect.y - before[k].y - nudge.y) <= 1) before[k].carried = true;
            if (before[k].carried) return true;
        }
    }
    return false;
}

static bool is_around(const BareContext *ctx, int h, int of) {
    while (of >= 0 && of != h) of = ctx->hits[of].parent;
    return of >= 0 && of == h;
}

/* What lies over s at p that isn't known to be carried: -1 if nothing does. *carried: something carried is there. *open: s itself is hit there, or
 * would be without what is carried. What the dragged element is in has no say: a panel that stays put covers what is under it. */
static int over(const BareContext *ctx, const BareSpot *s, BareVec2 p, const BareSpot *dragged, bool *carried, bool *open) {
    int own = hit_of(ctx, s->id);
    *carried = *open = false;
    for (int h = bare__hit_find(ctx, p); h >= 0; h = bare__hit_below(ctx, p, h)) {
        if (in_chain(ctx, h, s->id)) { *open = true; return -1; }
        if (is_around(ctx, h, own)) return -1;   /* what it is in: nothing lies over it here */
        if (!in_chain(ctx, h, dragged->id) && !held_along(ctx, h, dragged) && !(s->nudged && went_along(ctx, h, s->nudge))) return h;
        *carried = true;
    }
    return -1;
}

/* It, by its ID or as the target says. */
static bool end_now(BareSpot *s, BareSeenList *l, int *i) {
    *l = bare__inspect(bare__window_ctx(s->window), false);
    *i = known(s, l);
    return *i >= 0 || bare__pick(bare__window_ctx(s->window), l, s->target, false, i, 1) == 1;
}

static bool end_refused(BareSpot *s, const BareSeenList *l, int i, BareVec2 *at) {
    if (l->at[i].disabled) return !refuse(l, i, "what it is dragged to became disabled");
    if (!point_of(&l->at[i], at)) return !refuse(l, i, "the two ends of the drag can't be seen at the same time");
    take(s, l, i, *at);
    return false;
}

static bool end_covered(BareContext *ctx, const BareSpot *s, int by) {
    refuse_covered(ctx, s, by);
    if (s->nudged && (!(s->tried & 3) || !(s->tried & 12))) bare__test_line("  it is too small to find out if the mouse carries that");
    bare__test_line("  or say how far instead, drag ... by X Y");
    return false;
}

bool bare__aim_end(BareSpot *s, const BareSpot *dragged) {
    BareSeenList l;
    int i;
    BareVec2 at;
    bool carried, open;
    if (s->window != dragged->window || !end_now(s, &l, &i)) { bare__test_fail("what it is dragged to went away"); return false; }
    if (end_refused(s, &l, i, &at)) return false;
    BareContext *ctx = bare__window_ctx(s->window);
    around_count = 0;   /* nothing is held yet */
    int by = over(ctx, s, at, dragged, &carried, &open);
    return (by < 0 && (open || carried)) || end_covered(ctx, s, by >= 0 ? by : bare__hit_find(ctx, at));
}

void bare__aim_track(BareSpot *s) {
    BareSeenList l;
    int i;
    BareVec2 at;
    const BareContext *ctx = bare__window_ctx(s->window);
    if (s->reached || !end_now(s, &l, &i) || !point_of(&l.at[i], &at) || !differs(at, s->at)) return;   /* gone: that is said at the end */
    if (inside(s->rect, ctx->mouse)) s->reached = true;
    else take(s, &l, i, at);
}

BareDrop bare__aim_drop(BareSpot *s, const BareSpot *dragged) {
    BareSeenList l;
    int i;
    BareVec2 at;
    bool carried, open;
    int tells;
    if (!end_now(s, &l, &i)) { bare__test_fail("what it is dragged to went away"); return BARE_DROP_FAILED; }
    BareContext *ctx = bare__window_ctx(s->window);
    BareVec2 mouse = ctx->mouse;
    bool moved = !point_of(&l.at[i], &at) || differs((BareVec2){ at.x + s->nudge.x, at.y + s->nudge.y }, mouse);
    s->id = l.at[i].id;
    int by = over(ctx, s, mouse, dragged, &carried, &open);
    if (by >= 0 && (!s->nudged || next_nudge(ctx, s, &at, &tells))) return BARE_DROP_ASK;
    /* It made room, and what is dragged has its place. With something else under the mouse it was only passed over. A list that makes
     * room and a thing that dodges look the same from here, so the report says it. */
    if (moved && carried && by < 0 && !open) {
        bare__test_line("note %s moved out of the way: let go where it was", printed(&l, i));
        return BARE_DROP_HERE;
    }
    if (end_refused(s, &l, i, &at)) return BARE_DROP_FAILED;
    if (moved) {
        s->nudged = false;
        s->nudge = (BareVec2){ 0, 0 };
        s->tried = 0;
        return BARE_DROP_MOVED;
    }
    if (by < 0 && open) return BARE_DROP_HERE;
    if (by >= 0) end_covered(ctx, s, by);
    else refuse(&l, i, "the mouse would let go beside it: say how far instead, drag ... by X Y");   /* only what is carried is there */
    return BARE_DROP_FAILED;
}

bool bare__aim_lost(const BareSpot *s) {
    bare__test_fail(s->lost == BARE_GONE ? "it went away when the mouse was over it"
                    : s->lost == BARE_MOVED ? "it moved away when the mouse was over it"
                                            : "something else covers it when the mouse is over it");
    return false;
}
