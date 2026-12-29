/* check.c: see check.h. An expect looks at once, then lets 5 virtual seconds pass at full speed, which is enough for animations and
 * timers. If the app waits for a thread of its own only real time helps, so it gets 5 real seconds at the clock's real speed. absent doesn't
 * wait: what is there now would be missed. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* clock_gettime */
#endif
#include "check.h"
#include "hints.h"
#include "aim.h"
#include "clock.h"
#include "events.h"
#include "numbers.h"
#include "run.h"
#include "sight.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_S (1.0 / 60)
#define FAST_S  5.0     /* virtual */
#define REAL_S  5.0
#define GRACE_S 0.05    /* real */
#define SHOWN   5       /* elements in a list of a failure */
#define IN_WINDOW 8     /* and of a window that should be gone */

enum { START, FAST, REAL };

/* The target of a check that says that something isn't there was seen in this window. */
typedef struct Past {
    int   command;
    void *window;           /* never another one's address, also when it is closed */
    bool  recent;           /* since the last command that did something */
} Past;

static struct {
    const BareScript *script;
    Past   *past;
    int     past_count, past_room;
    bool    all, acted;     /* acted: there was one */
    bool    just_acted;     /* the last command was one, and not wait */
    double  wait;           /* what the app would sleep for, at this turn (bare__headless_drive) */
    bool    slept;          /* no frame was wanted since the last wait command started */
    bool    quiet;          /* none since the running expect started */
    int    *at, room;       /* the elements that match */
    /* the running expect */
    const BareCommand *c;
    int     phase;
    bool    settled;        /* it was called after a settling, not after a frame */
    bool    drawn;          /* the last frame was */
    double  until;          /* of the virtual clock */
    double  end, last;      /* of the real one */
    /* What a user would never see: a frame came though nothing in the app asked for one. */
    bool    unasked;        /* in the running expect */
    int     wakes;          /* bare__headless_wakes, just before that frame */
    int     checks;         /* the first check after a wait that ended with such a frame */
    uint64_t untrue;        /* from there on, a bit each: it wasn't true before that frame */
} k;

/* It says that something isn't there. That passes for a wrong target too, unless it was seen before. */
static bool says_gone(const BareCommand *c) {
    return c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT || (c->want == BARE_WANT_COUNT && c->x == 0));
}

void bare__check_script(const BareScript *s, bool all) {
    bare__check_free();
    k.script = s;
    k.all = all;
    k.acted = k.just_acted = false;
}

static bool only_looks(const BareCommand *c) {
    return c->kind == BARE_CMD_EXPECT || c->kind == BARE_CMD_SHOT || c->kind == BARE_CMD_TREE || c->kind == BARE_CMD_WINDOW;
}

void bare__check_turn(double wait) {
    k.wait = wait;
    if (wait >= 0) k.slept = k.quiet = false;
}

void bare__check_starts(const BareCommand *c) {
    if (c->kind == BARE_CMD_WAIT) k.slept = k.wait < 0;
    if (!only_looks(c)) k.untrue = 0;
}

void bare__check_free(void) {
    free(k.past);
    free(k.at);
    k.past = NULL, k.at = NULL, k.room = k.past_count = k.past_room = 0, k.script = NULL;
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

/* false: the elements can't be known now, so nothing may be concluded from an empty list. */
static bool look_at(void *w, BareContext **ctx, BareSeenList *l) {
    *ctx = w ? bare__window_ctx(w) : NULL;
    if (!*ctx) return false;
    *l = bare__inspect(*ctx, false);
    return l->count > 0 || bare__inspect(*ctx, true).count > 0;
}

/* That of the window that commands are for. */
static bool look(BareContext **ctx, BareSeenList *l) { return look_at(bare__aim_window(), ctx, l); }

static void sighted(int command, void *window) {
    for (int i = 0; i < k.past_count; i++)
        if (k.past[i].command == command && k.past[i].window == window) { k.past[i].recent = true; return; }
    if (k.past_count == k.past_room) {
        int room = k.past_room ? k.past_room * 2 : 16;
        Past *more = realloc(k.past, (size_t)room * sizeof *more);
        if (!more) return;   /* the check fails later, and doesn't pass wrongly */
        k.past = more, k.past_room = room;
    }
    k.past[k.past_count++] = (Past){ command, window, true };
}

/* Every window, for all the checks to come: which one each of them will be for isn't known yet. */
void bare__check_watch(int from) {
    void *w;
    bool any = false;
    for (int i = from; k.script && i < k.script->count; i++) any = any || says_gone(&k.script->at[i]);
    for (int n = 0; any && (w = bare__headless_window(n)) != NULL; n++) {
        BareContext *ctx;
        BareSeenList l;
        if (!bare__headless_shown(w) || !look_at(w, &ctx, &l)) continue;
        for (int i = from; i < k.script->count; i++)
            if (says_gone(&k.script->at[i]) && count_there(ctx, &l, &k.script->at[i].target) > 0) sighted(i, w);
    }
}

/* It was there where a user would miss it now: in the window that commands are for, or in one that has closed since. */
static const Past *past_of(const BareCommand *c) {
    const Past *found = NULL;
    for (int i = 0; i < k.past_count; i++) {
        const Past *p = &k.past[i];
        if (p->command != (int)(c - k.script->at) || (p->window != bare__aim_window() && bare__aim_open(p->window))) continue;
        if (!found || p->recent) found = p;
    }
    return found;
}

/* The other window that has had it and is still open, NULL: none. */
static void *still_has_window(const BareCommand *c) {
    for (int i = 0; i < k.past_count; i++)
        if (k.past[i].command == (int)(c - k.script->at) && k.past[i].window != bare__aim_window() && bare__aim_open(k.past[i].window)) return k.past[i].window;
    return NULL;
}

/* It isn't in this window, so is it gone? The sighting in a closed one says so only if no other had it that is still open, also hidden: the
 * window may have been opened again. */
static bool has_gone(const BareCommand *c) {
    for (int i = 0; i < k.past_count; i++)
        if (k.past[i].command == (int)(c - k.script->at) && k.past[i].window == bare__aim_window()) return true;
    return past_of(c) && !still_has_window(c);
}

void bare__check_acted(const BareCommand *c) {
    k.just_acted = false;
    if (c->kind == BARE_CMD_EXPECT || c->kind == BARE_CMD_TREE || c->kind == BARE_CMD_WINDOW || c->kind == BARE_CMD_SHOT ||
        c->kind == BARE_CMD_ANSWER) return;
    for (int i = 0; i < k.past_count; i++) k.past[i].recent = false;
    k.acted = true;
    k.just_acted = c->kind != BARE_CMD_WAIT;
}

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
    for (int j = i + 1; j < l->count; j++) if (in_elem(l, j, i) && !bare__unseen(ctx, l, j, true) && holds(&l->at[j], text)) return true;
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

/* Something says that a user can use it. Bare can't know who reads .clicked. Of all the rest "enabled" would be true, and say nothing. */
static bool can_be_used(const BareSeen *s) {
    if (s->clickable) return true;
    switch (s->role) {
    case BARE_ROLE_BUTTON: case BARE_ROLE_SPLIT_BUTTON: case BARE_ROLE_LINK: case BARE_ROLE_CHECKBOX: case BARE_ROLE_RADIO: case BARE_ROLE_EDIT:
    case BARE_ROLE_COMBO_BOX: case BARE_ROLE_SLIDER: case BARE_ROLE_LIST_ITEM: case BARE_ROLE_TREE_ITEM: case BARE_ROLE_TAB:
    case BARE_ROLE_MENU_ITEM:
        return true;
    default:
        return false;
    }
}

/* Why it isn't in the state, NULL: it is. "": its line says it. */
static const char *not_so(const BareContext *ctx, const BareSeenList *l, int i, const BareCommand *c) {
    const BareSeen *s = &l->at[i];
    const char *hidden = bare__unseen(ctx, l, i, false);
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
        if (s->disabled) return c->want == BARE_WANT_DISABLED ? NULL : "";
        if (!can_be_used(s)) return "nothing shows that it can be used, so it is neither enabled nor disabled. If it can be clicked, the app has to say so: .a11y.role";
        return c->want == BARE_WANT_DISABLED ? "it isn't disabled" : NULL;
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
    if (c->kind == BARE_CMD_EXPECT_EXIT) return false;   /* else nobody would be here to ask */
    if (!look(&ctx, &l)) return false;
    if (says_gone(c) || c->want == BARE_WANT_COUNT) {
        int n = count_there(ctx, &l, &c->target);
        if (c->want == BARE_WANT_COUNT) return n == (int)c->x;
        return n == 0 && (c->want == BARE_WANT_ABSENT || has_gone(c));
    }
    return bare__pick(ctx, &l, &c->target, true, &i, 1) == 1 && !not_so(ctx, &l, i, c);
}

static const char *printed(const BareSeenList *l, int i) {
    static char text[BARE_SEEN_LINE];
    bare__seen_print(l, i, false, text, sizeof text);
    return text;
}

static void list(const BareContext *ctx, const BareSeenList *l, int n) {
    static char mark[BARE_SEEN_LINE + 100];
    for (int i = 0; i < n && i < SHOWN; i++) {
        bare__sight_mark(ctx, l, k.at[i], mark, sizeof mark);
        bare__test_line("  found    %s%s", printed(l, k.at[i]), mark);
    }
    if (n > SHOWN) bare__test_line("  and %d more", n - SHOWN);
}

/* Not the one that is wanted: how many are there. */
static void say_count(BareContext *ctx, const BareSeenList *l) {
    const BareCommand *c = k.c;
    int n = count_there(ctx, l, &c->target);
    if (c->want == BARE_WANT_COUNT) {
        if (n == 1) bare__test_fail("1 element matches");
        else bare__test_fail("%d elements match", n);
        list(ctx, l, n);
        if (!n) bare__say_rows(ctx, l, &c->target);
        else if (bare__rows_left_out(ctx)) bare__test_line("  a long list has only the rows in view, and no others are counted");
        if (!n) bare__test_near(&c->target, -1);
    } else if (n > 0 && c->want == BARE_WANT_ABSENT) {
        bare__test_fail("it is there. absent looks at once: for what should leave, use gone");
        list(ctx, l, n);
    } else if (n > 0) {
        const char *why = NULL;
        for (int i = 0; i < n; i++) if ((why = bare__unseen(ctx, l, k.at[i], true)) == NULL) break;
        if (why && !strncmp(why, "only ", 5)) why += 5;
        bare__test_fail("it is still there%s%s", why ? ", only " : "", why ? why : "");
        list(ctx, l, n);
    } else if ((n = bare__find(l, &c->target, k.at, k.room)) > 0) {
        bare__test_fail("it is there, but %s, and was so all the time", bare__unseen(ctx, l, k.at[0], true));
        list(ctx, l, n);
    } else if (still_has_window(c)) {
        void *w = still_has_window(c);
        bare__test_fail("it was in the window %s, which is %s", bare__aim_title(w), bare__headless_shown(w) ? "still open" : "hidden, but not closed");
    } else {
        bare__test_fail("was never there: is the target right? For something that should never appear, use absent");
        bare__say_rows(ctx, l, &c->target);
        bare__test_near(&c->target, -1);
    }
}

/* What the user of an app that should be gone still sees. */
static void still_open(void) {
    void *w;
    bare__test_fail(bare__headless_window(0) ? "the app is still open" : "the app is still running, without a window");
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        BareContext *ctx;
        BareSeenList l;
        int n = 0, more = 0;
        bare__test_line("  window   %s%s", bare__aim_title(w), bare__headless_shown(w) ? "" : "   ! hidden");
        if (!bare__headless_shown(w) || !look_at(w, &ctx, &l)) continue;
        for (int j = 0; j < l.count; j++) {
            if (bare__unseen(ctx, &l, j, true)) continue;
            if (n < IN_WINDOW) bare__test_line("    %s", printed(&l, j)), n++;
            else more++;
        }
        if (more) bare__test_line("    and %d more", more);
    }
}

/* A check in vain right after wait, in an app that slept all the time: whoever wrote it may have counted on a clock of
 * the app's own. Called only where a later frame could have brought what was missing. */
static bool say_slept(void) {
    int at = (int)(k.c - k.script->at);
    if (!k.slept || at == 0 || k.script->at[at - 1].kind != BARE_CMD_WAIT) return false;
    bare__test_line("  hint     nothing asked for a frame while the script waited: an app sleeps until there is input. "
                    "bare_every(1) or bare_wake_in(1) wakes it, and bare_time() is its clock, not time()");
    bare__hints_slept();
    return true;
}

/* A text with another number is near: why may that be? */
static void see_number(void) {
    const BareTarget *t = &k.c->target;
    void *w = bare__aim_window();
    if (!w || t->role != BARE_ROLE_TEXT || !t->has_name) return;
    BareSeenList l = bare__inspect(bare__window_ctx(w), false);
    int at[BARE_NEAR], n = bare__near(&l, t, -1, at, BARE_NEAR);
    for (int i = 0; i < n; i++) {
        const BareSeen *s = &l.at[at[i]];
        if (s->role != BARE_ROLE_TEXT || !s->name || !strcmp(s->name, t->name) || !bare__same_but_digits(s->name, t->name)) continue;
        bare__hints_number(bare__numbers_hint(w, s, k.quiet));
        return;
    }
}

/* It shows something else than what was asked for, and could show that later. */
static bool may_still_say(const BareContext *ctx, const BareSeenList *l, int i) {
    const BareSeen *s = &l->at[i];
    char number[32];
    if (s->password || bare__unseen(ctx, l, i, false)) return false;
    if (k.c->want == BARE_WANT_CONTAINS) return true;
    return k.c->want == BARE_WANT_VALUE && (s->value || is_field(s) || bare__seen_number(s, number, sizeof number));
}

static BareActResult fail(void) {
    const BareCommand *c = k.c;
    BareActResult r = k.drawn ? BARE_ACT_FAILED_DRAWN : BARE_ACT_FAILED;
    BareContext *ctx = NULL;
    BareSeenList l;
    void *window;
    int i;
    if (c->kind == BARE_CMD_EXPECT_EXIT) { still_open(); return r; }
    if (!bare__aim_window()) { bare__aim_no_window(); return r; }
    if (!look(&ctx, &l)) { bare__test_fail("the elements of the window can't be read"); return r; }
    if (says_gone(c) || c->want == BARE_WANT_COUNT) {
        say_count(ctx, &l);
        if (!says_gone(c) && count_there(ctx, &l, &c->target) < (int)c->x && !bare__hints_sure(c)) say_slept();
        return r;
    }
    if (!bare__aim_find(&c->target, true, BARE_HOLDS, &window, &l, &i)) {
        /* Beside a word about what is wrong in the script it would lead away from that. */
        if (c->want != BARE_WANT_ABSENT && bare__aim_plain_miss() && !bare__hints_sure(c) && !say_slept()) see_number();
        return r;
    }
    const char *why = not_so(ctx, &l, i, c);
    if (why && *why) {
        bare__test_fail("%s", why);
        bare__test_line("  found    %s", printed(&l, i));
    } else {
        bare__test_fail("found    %s", printed(&l, i));
    }
    for (int j = i + 1, n = 0; c->want == BARE_WANT_CONTAINS && j < l.count && n < SHOWN; j++) {
        if (!in_elem(&l, j, i) || bare__unseen(ctx, &l, j, true) || !((l.at[j].name && l.at[j].name[0]) || l.at[j].value)) continue;
        bare__test_line("  in it    %s", printed(&l, j));
        n++;
    }
    if (c->want == BARE_WANT_FOCUSED) {
        const char *has = bare__aim_focused(ctx);
        bare__test_line("  focus    %s", has ? has : "nothing has it");
    }
    if (may_still_say(ctx, &l, i) && !bare__hints_sure(c)) say_slept();
    return r;
}

void bare__check_begin(const BareCommand *c) {
    k.c = c;
    k.phase = START;
    k.quiet = k.wait < 0;
    k.settled = true;
    k.drawn = k.unasked = false;
}

void bare__check_unasked(const BareCommand *wait) {
    const BareCommand *running = k.c, *at = k.script->at;
    k.checks = (int)(wait - at) + 1;
    k.wakes = bare__headless_wakes();
    k.untrue = 0;
    bare__aim_ahead();
    for (int i = 0; i < 64 && k.checks + i < k.script->count && only_looks(&at[k.checks + i]); i++) {
        k.c = &at[k.checks + i];
        if (k.c->kind == BARE_CMD_WINDOW) {   /* the checks after it are for that one */
            int count;
            bool hidden;
            void *w = bare__aim_titled(k.c->text, &count, &hidden);
            if (count != 1) break;            /* it comes later, or has another title now: what is in it isn't known */
            bare__aim_pick(w);
        }
        if (k.c->kind == BARE_CMD_EXPECT && !is_true()) k.untrue |= (uint64_t)1 << i;
    }
    bare__aim_back();
    k.c = running;
}

/* It came true in a frame that only the test drew. A thread of the app's may have done its part and be about to wake it. */
static bool only_here(void) {
    int i = (int)(k.c - k.script->at) - k.checks;
    bool waited = k.phase == START && i >= 0 && i < 64 && (k.untrue >> i & 1);
    if (!waited && !k.unasked) return false;
    return bare__headless_wakes() == k.wakes && !bare__headless_rest(GRACE_S);
}

/* What a passed check doesn't prove. */
static BareActResult pass(void) {
    const BareCommand *c = k.c;
    if (only_here())
        bare__test_line("note only the test drew the frame that shows this: a user would still see the old picture. Call bare_every(1) in each frame: %s", c->source);
    BareContext *ctx = NULL;
    BareSeenList l;
    if ((!says_gone(c) && c->want != BARE_WANT_COUNT) || !look(&ctx, &l)) return BARE_ACT_DONE;
    const Past *p = past_of(c);
    int i;
    if (!says_gone(c)) {
        if (bare__rows_left_out(ctx)) bare__test_line("note rows of a long list that are out of view aren't counted: %s", c->source);
        return BARE_ACT_DONE;
    }
    if (bare__find(&l, &c->target, &i, 1))
        bare__test_line("note it is there, but %s: %s", bare__unseen(ctx, &l, i, true), c->source);
    else if (c->want != BARE_WANT_GONE && p && p->recent)
        bare__test_line("note it was there after %s and went away: use gone if that is right: %s", k.acted ? "the last command" : "the start", c->source);
    else if (!p)
        bare__test_line("note it was never there in this test, so make sure that the target is right: %s", c->source);
    if (c->want == BARE_WANT_ABSENT && k.just_acted)
        bare__test_line("note absent looked only once, right after the action. For what must not appear later, put wait 3 before it: %s", c->source);
    if (bare__rows_left_out(ctx))   /* always: what was seen elsewhere says nothing about rows that nobody saw */
        bare__test_line("note rows of a long list that are out of view aren't looked for, so this proves nothing about them: %s", c->source);
    return BARE_ACT_DONE;
}

/* In real time every frame is drawn: when the time is up, the picture has to be that of the last one, not of one more. */
static BareActResult drawn_frame(BareActEvents *e) {
    bare__headless_draw_next();
    bare__event_frame(e);
    k.drawn = true;
    return BARE_ACT_FRAME;
}

BareActResult bare__check(double wait, BareActEvents *e) {
    bool settled = k.settled;
    k.settled = false;
    if (k.c->kind == BARE_CMD_EXPECT && bare__aim_picked_closed()) return fail();   /* waiting doesn't bring it back */
    if (is_true()) {
        if (settled || !says_gone(k.c)) return pass();
        k.settled = true;   /* it may only be between two places */
        k.drawn = false;
        return BARE_ACT_SETTLE;
    }
    BareContext *ctx;
    BareSeenList l;
    if (k.c->want == BARE_WANT_ABSENT && look(&ctx, &l)) {   /* waiting until it leaves would hide what the last command brought */
        if (settled) return fail();
        k.settled = true;   /* there was nothing to look at before */
        return BARE_ACT_SETTLE;
    }
    double now = bare__headless_clock();
    if (k.phase == START) k.until = now + FAST_S, k.phase = FAST;
    if (k.phase == FAST) {
        double left = k.until - now, step = wait < 0 ? left : wait > 0 ? wait : FRAME_S;
        if (wait < 0 && !k.unasked) k.unasked = true, k.wakes = bare__headless_wakes();
        if (left > 1e-6) {
            bare__headless_advance(step < left ? step : left);
            return BARE_ACT_FRAME;
        }
        k.phase = REAL;
        bare__numbers_real();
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
    if (woken) k.slept = k.quiet = false;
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
    static char line[BARE_TREE_LINE];
    void *w = bare__aim_window();
    BareContext *ctx = w ? bare__window_ctx(w) : NULL;
    BareSeenList l = bare__inspect(ctx, k.all);
    bare__test_line("tree");
    if (!l.count) bare__test_line("  (%s)", w ? "nothing" : bare__aim_no_window_short());
    for (int i = 0; i < l.count; i++) {
        bare__tree_line(ctx, &l, i, k.all, line, sizeof line);
        bare__test_line("  %s", line);
    }
}
