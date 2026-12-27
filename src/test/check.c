/* check.c: see check.h. An expect looks at once, then lets 5 virtual seconds pass at full speed, which is enough for animations and
 * timers. If the app waits for a thread of its own only real time helps, so it gets 5 real seconds at the clock's real speed. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime */
#endif
#include "check.h"
#include "aim.h"
#include "clock.h"
#include "run.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_S (1.0 / 60)
#define FAST_S  5.0     /* virtual */
#define REAL_S  5.0
#define SHOWN   5       /* elements in a list of a failure */

enum { START, FAST, REAL };

static struct {
    const BareScript *script;
    bool   *sighted;        /* by command: what must be gone was there */
    bool    all, said_long;
    int    *at, room;       /* the elements that match */
    /* the running expect */
    const BareCommand *c;
    int     phase;
    bool    settled;        /* it was called after a settling, not after a frame */
    bool    drawn;          /* the last frame was */
    double  until;          /* of the virtual clock */
    double  end, last;      /* of the real one */
} k;

/* It says that something isn't there. That passes for a wrong target too, unless it was seen before. */
static bool says_gone(const BareCommand *c) {
    return c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT || (c->want == BARE_WANT_COUNT && c->x == 0));
}

void bare__check_script(const BareScript *s, bool all) {
    bare__check_free();
    k.script = s;
    k.all = all;
    k.said_long = false;
    k.sighted = s->count ? calloc((size_t)s->count, sizeof *k.sighted) : NULL;
}

void bare__check_free(void) {
    free(k.sighted);
    free(k.at);
    k.sighted = NULL, k.at = NULL, k.room = 0, k.script = NULL;
}

/* ---- what is there --------------------------------------------------------------- */

/* A user could see it, here or after scrolling. Something transparent or without a size is as good as gone. */
static bool is_there(const BareContext *ctx, const BareSeen *s) { return ctx->elems[s->hit].opacity >= 0.01f && s->rect.w > 0 && s->rect.h > 0; }

/* The first k.room of them are in k.at. -1: out of memory. */
static int count_there(const BareContext *ctx, const BareSeenList *l, const BareTarget *t) {
    if (k.room < l->count) {
        int *more = realloc(k.at, (size_t)l->count * sizeof *more);
        if (!more) return -1;
        k.at = more;
        k.room = l->count;
    }
    int n = bare__find(l, t, k.at, k.room), there = 0;
    for (int i = 0; i < n; i++) if (is_there(ctx, &l->at[k.at[i]])) k.at[there++] = k.at[i];
    return there;
}

/* The elements of the window that commands are for. false: they can't be known now, so nothing may be concluded from an empty list. */
static bool look(BareContext **ctx, BareSeenList *l) {
    void *w = bare__aim_window();
    if (!w) return false;
    *ctx = bare__window_ctx(w);
    *l = bare__inspect(*ctx, false);
    return l->count > 0 || bare__inspect(*ctx, true).count > 0;
}

void bare__check_watch(int from) {
    BareContext *ctx = NULL;
    BareSeenList l;
    for (int i = from; k.sighted && i < k.script->count; i++) {
        if (k.sighted[i] || !says_gone(&k.script->at[i])) continue;
        if (!ctx && !look(&ctx, &l)) return;
        k.sighted[i] = count_there(ctx, &l, &k.script->at[i].target) > 0;
    }
}

/* Why a user can't see it now, NULL: he can. */
static const char *unseen(const BareContext *ctx, const BareSeen *s, bool brief) {
    if (ctx->elems[s->hit].opacity < 0.01f) return brief ? "fully transparent" : "it is fully transparent";
    if (!(s->rect.w > 0 && s->rect.h > 0)) return brief ? "has no size" : "it has no size";
    float w = BARE__MIN(s->rect.w, 1), h = BARE__MIN(s->rect.h, 1);   /* a hair of a row isn't the row */
    if (s->visible.w >= w * 0.99f && s->visible.h >= h * 0.99f) return NULL;
    if (brief) return "out of sight";
    for (int i = ctx->elems[s->hit].parent; i >= 0; i = ctx->elems[i].parent)
        if (ctx->elems[i].box.scroll) return "it is out of sight. A hover of it in the line before scrolls to it";
    return "it is out of sight: outside the window, or cut off by what it is in";
}

/* bare_visible declares only the rows in view, so the others can't be found. */
static bool rows_left_out(const BareContext *ctx) {
    for (int i = 0; i < ctx->elem_count; i++) if (ctx->elems[i].virt && (ctx->elems[i].lead > 0 || ctx->elems[i].tail > 0)) return true;
    return false;
}
#define LONG_LIST "a long list has only the rows in view, and expect finds no others: scroll to them"

/* ---- one element's state --------------------------------------------------------------- */

static bool in_elem(const BareSeenList *l, int i, int of) {
    while (i > of) i = l->at[i].parent;
    return i == of;
}

static bool is_field(const BareSeen *s) { return s->role == BARE_ROLE_EDIT || s->role == BARE_ROLE_COMBO_BOX; }

/* Its name says what it is for, and isn't on the screen. */
static bool only_holds(BareRole r) {
    switch (r) {
    case BARE_ROLE_LIST: case BARE_ROLE_TABLE: case BARE_ROLE_TREE: case BARE_ROLE_TAB_LIST: case BARE_ROLE_MENU_BAR: case BARE_ROLE_MENU:
    case BARE_ROLE_TOOLBAR: case BARE_ROLE_STATUS_BAR: case BARE_ROLE_GROUP: case BARE_ROLE_PANE: case BARE_ROLE_DIALOG:
        return true;
    default:
        return false;
    }
}

static bool holds(const BareSeen *s, const char *text) {
    char number[32];
    if (s->value && strstr(s->value, text)) return true;
    if (bare__seen_number(s, number, sizeof number) && strstr(number, text)) return true;
    return !is_field(s) && !only_holds(s->role) && s->name && strstr(s->name, text);
}

static bool contains(const BareContext *ctx, const BareSeenList *l, int i, const char *text) {
    if (holds(&l->at[i], text)) return true;
    for (int j = i + 1; j < l->count; j++) if (in_elem(l, j, i) && !unseen(ctx, &l->at[j], true) && holds(&l->at[j], text)) return true;
    return false;
}

static bool can_be_selected(const BareSeen *s) {
    switch (s->role) {
    case BARE_ROLE_LIST_ITEM: case BARE_ROLE_ROW: case BARE_ROLE_TREE_ITEM: case BARE_ROLE_TAB: case BARE_ROLE_MENU_ITEM: case BARE_ROLE_CELL:
        return true;
    default:
        return false;
    }
}

/* Nobody can use it, so "enabled" would be true of all of them. */
static bool is_only_shown(const BareSeen *s) {
    return !s->clickable && (s->role == BARE_ROLE_TEXT || s->role == BARE_ROLE_IMAGE || s->role == BARE_ROLE_SEPARATOR ||
                             s->role == BARE_ROLE_PROGRESS || s->role == BARE_ROLE_TOOLTIP);
}

/* Why it isn't in the state, NULL: it is. "": its line says it. */
static const char *not_so(const BareContext *ctx, const BareSeenList *l, int i, const BareCommand *c) {
    const BareSeen *s = &l->at[i];
    const char *hidden = unseen(ctx, s, false);
    char number[32];
    if (hidden) return hidden;
    switch (c->want) {
    case BARE_WANT_CHECKED:
        if (s->checked && !s->mixed) return NULL;
        return s->mixed || s->role == BARE_ROLE_CHECKBOX || s->role == BARE_ROLE_RADIO ? "" :
               "it isn't checked. If it can be, the app has to say so: .a11y.checked";
    case BARE_WANT_UNCHECKED:
        if (s->mixed || s->checked) return "";
        return s->role == BARE_ROLE_CHECKBOX || s->role == BARE_ROLE_RADIO ? NULL :
               "only a checkbox and a radio can be unchecked: nothing says that this one could be checked";
    case BARE_WANT_SELECTED:
        if (s->selected) return NULL;
        return can_be_selected(s) ? "it isn't selected" : "it isn't selected. Items of a list, rows and tabs can be: .a11y.selected";
    case BARE_WANT_FOCUSED: return s->focused ? NULL : "it doesn't have the focus";
    case BARE_WANT_ENABLED: case BARE_WANT_DISABLED:
        if (s->only_a11y_disabled) return "it says that it is disabled, but clicks still go through: the app has to use .disabled";
        if (c->want == BARE_WANT_DISABLED) return s->disabled ? NULL : "it isn't disabled";
        if (s->disabled) return "";
        return is_only_shown(s) ? "nobody can use it, so it is neither enabled nor disabled: check what is around it" : NULL;
    case BARE_WANT_VALUE:
        if (s->password) return "a password field never shows its value: check what the app does with it";
        if (s->value && !strcmp(s->value, c->text)) return NULL;
        if (bare__seen_number(s, number, sizeof number)) return strcmp(number, c->text) ? "" : NULL;
        if (s->value) return "";
        if (is_field(s)) return c->text[0] ? "it is empty" : NULL;
        return "it has no value. The text in it is its name: write that after its role, or use contains";
    case BARE_WANT_CONTAINS:
        if (s->password) return "a password field never shows its value: check what the app does with it";
        return contains(ctx, l, i, c->text) ? NULL : "that text isn't in it";
    default: return NULL;
    }
}

/* ---- the check --------------------------------------------------------------------------- */

static bool is_true(void) {
    BareContext *ctx = NULL;
    BareSeenList l;
    const BareCommand *c = k.c;
    int i;
    if (!look(&ctx, &l)) return false;
    if (says_gone(c) || c->want == BARE_WANT_COUNT) {
        int n = count_there(ctx, &l, &c->target);
        if (c->want == BARE_WANT_COUNT) return n == (int)c->x;
        return n == 0 && (c->want == BARE_WANT_ABSENT || (k.sighted && k.sighted[c - k.script->at]));
    }
    return bare__find(&l, &c->target, &i, 1) == 1 && !not_so(ctx, &l, i, c);
}

static const char *printed(const BareSeenList *l, int i) {
    static char text[BARE_SEEN_LINE];
    bare__seen_print(l, i, false, text, sizeof text);
    return text;
}

static void list(const BareSeenList *l, int n) {
    for (int i = 0; i < n && i < SHOWN; i++) bare__test_line("  found    %s", printed(l, k.at[i]));
    if (n > SHOWN) bare__test_line("  and %d more", n - SHOWN);
}

/* Not the one that is wanted: how many are there. */
static void say_count(BareContext *ctx, const BareSeenList *l) {
    const BareCommand *c = k.c;
    int n = count_there(ctx, l, &c->target);
    if (c->want == BARE_WANT_COUNT) {
        if (n == 1) bare__test_fail("1 element matches");
        else bare__test_fail("%d elements match", n);
        list(l, n);
        if (rows_left_out(ctx)) bare__test_line("  " LONG_LIST);
        if (!n) bare__test_near(&c->target, -1);
    } else if (n <= 0) {
        bare__test_fail("was never there: is the target right? For something that should never appear, use absent");
        bare__test_near(&c->target, -1);
    } else {
        bool hidden = true;
        for (int i = 0; i < n; i++) hidden = hidden && unseen(ctx, &l->at[k.at[i]], true);
        const char *still = c->want == BARE_WANT_GONE ? "still " : "";
        if (hidden) bare__test_fail("it is %sthere, only out of sight", still);
        else bare__test_fail("it is %sthere", still);
        list(l, n);
    }
}

static BareActResult fail(void) {
    const BareCommand *c = k.c;
    BareActResult r = k.drawn ? BARE_ACT_FAILED_DRAWN : BARE_ACT_FAILED;
    BareContext *ctx = NULL;
    BareSeenList l;
    void *window;
    int i;
    if (!look(&ctx, &l)) { bare__test_fail(bare__aim_window() ? "the elements of the window can't be read" : "no window is open"); return r; }
    if (says_gone(c) || c->want == BARE_WANT_COUNT) { say_count(ctx, &l); return r; }
    if (!bare__aim_find(&c->target, BARE_HOLDS, &window, &l, &i)) return r;
    const char *why = not_so(ctx, &l, i, c);
    if (why && *why) {
        bare__test_fail("%s", why);
        bare__test_line("  found    %s", printed(&l, i));
    } else {
        bare__test_fail("found    %s", printed(&l, i));
    }
    for (int j = i + 1, n = 0; c->want == BARE_WANT_CONTAINS && j < l.count && n < SHOWN; j++) {
        if (!in_elem(&l, j, i) || unseen(ctx, &l.at[j], true) || !((l.at[j].name && l.at[j].name[0]) || l.at[j].value)) continue;
        bare__test_line("  in it    %s", printed(&l, j));
        n++;
    }
    if (c->want == BARE_WANT_FOCUSED) {
        const char *has = bare__aim_focused(ctx);
        bare__test_line("  focus    %s", has ? has : "nothing has it");
    }
    bare__test_near(&c->target, i);
    return r;
}

void bare__check_begin(const BareCommand *c) {
    k.c = c;
    k.phase = START;
    k.settled = true;
    k.drawn = false;
}

static BareActResult pass(void) {
    const BareCommand *c = k.c;
    void *w = bare__aim_window();
    if (says_gone(c) && k.sighted && !k.sighted[c - k.script->at])
        bare__test_line("note it was never there in this test, so make sure that the target is right: %s", c->source);
    if ((says_gone(c) || c->want == BARE_WANT_COUNT) && !k.said_long && w && rows_left_out(bare__window_ctx(w))) {
        bare__test_line("note " LONG_LIST);
        k.said_long = true;
    }
    return BARE_ACT_DONE;
}

/* In real time every frame is drawn: when the time is up, the picture has to be that of the last one, not of one more. */
static BareActResult drawn_frame(BareActEvents *e) {
    bare__headless_draw_next();
    if (e->count < e->max) {
        e->out[e->count] = (BareEvent){ .kind = BARE_EVENT_EXPOSE };
        e->windows[e->count++] = NULL;
    }
    k.drawn = true;
    return BARE_ACT_FRAME;
}

BareActResult bare__check(double wait, BareActEvents *e) {
    bool settled = k.settled;
    k.settled = false;
    if (is_true()) {
        if (settled || !says_gone(k.c)) return pass();
        k.settled = true;   /* it may only be between two places */
        k.drawn = false;
        return BARE_ACT_SETTLE;
    }
    double now = bare__headless_clock();
    if (k.phase == START) k.until = now + FAST_S, k.phase = FAST;
    if (k.phase == FAST) {
        double left = k.until - now, step = wait < 0 ? left : wait > 0 ? wait : FRAME_S;
        if (left > 1e-6) {
            bare__headless_advance(step < left ? step : left);
            return BARE_ACT_FRAME;
        }
        k.phase = REAL;
        k.last = bare__clock();
        k.end = k.last + REAL_S;
        return drawn_frame(e);
    }
    double t = bare__clock(), left = k.end - t;
    if (left <= 0) return fail();
    bool asleep = wait < 0 || wait > left;   /* the app draws nothing more in time, unless something wakes it */
    double rest = asleep ? left : wait > 0 ? wait : FRAME_S - (t - k.last);
    bool woken = rest > 0 && bare__headless_rest(rest);
    if (asleep && !woken) return fail();     /* a frame now would show what no user gets to see */
    t = bare__clock();
    bare__headless_advance(t - k.last);
    k.last = t;
    if (wait == 0 || woken) return drawn_frame(e);
    bare__headless_draw_next();              /* the timer brings the frame */
    k.drawn = true;
    return BARE_ACT_FRAME;
}

/* ---- the tree ------------------------------------------------------------------------------ */

void bare__show_tree(void) {
    static char line[BARE_SEEN_LINE], more[BARE_SEEN_LINE];
    void *w = bare__aim_window();
    BareContext *ctx = w ? bare__window_ctx(w) : NULL;
    BareSeenList l = bare__inspect(ctx, k.all);
    bare__test_line("tree");
    if (!l.count) bare__test_line("  (%s)", w ? "nothing" : "no window is open");
    for (int i = 0; i < l.count; i++) {
        const BareSeen *s = &l.at[i];
        const char *hidden = unseen(ctx, s, true);
        if (bare__seen_listed(s)) {
            bare__seen_print(&l, i, true, line, sizeof line);
            bare__seen_hint(&l, i, more, sizeof more);
            bare__test_line("  %s%s%s%s", line, hidden ? "   ! " : "", hidden ? hidden : "", more);
            continue;
        }
        /* In brackets, as no target can mean it: only the source says what it is. */
        size_t in = 0;
        for (int p = s->parent; p >= 0 && in + 3 < sizeof more; p = l.at[p].parent) more[in++] = ' ', more[in++] = ' ';
        more[in] = 0;
        const char *file = s->file ? s->file : "?";
        for (const char *c = file; *c; c++) if (*c == '/' || *c == '\\') file = c + 1;
        const char *place = strrchr(printed(&l, i), '[');
        bare__test_line("  %s(box) %s   from %s:%d%s%s", more, place ? place : "", file, s->line, hidden ? "   ! " : "", hidden ? hidden : "");
    }
}
