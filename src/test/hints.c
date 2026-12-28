#include "hints.h"
#include "aim.h"
#include "run.h"
#include "read.h"
#include "sight.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdio.h>
#include <string.h>

#define USED 32   /* the newest ones: a longer test has long moved on from what is before them */

static struct {
    struct { void *window; BareId id; } used[USED];
    int   count;                   /* all that were ever added */
    void *window;                  /* of the key */
    int   key;                     /* BARE_KEY_NONE: none is watched, and none was swallowed */
    bool  swallowed, submits;      /* submits: it was Enter in a one-line field of the app's */
    bool  field;                   /* a field took it, so it had the focus to type with */
    bool  clock;                   /* bare__hints_clock */
    char  word[24];                /* the key, as the script says it */
    char  who[BARE_SHOWN + 160];   /* what took it */
} h;

void bare__hints_begin(const BareCommand *c) {
    BareCommandKind k = c->kind;
    /* What only looks or waits leaves the key as the last thing that was done to the app. */
    if (k != BARE_CMD_EXPECT && k != BARE_CMD_EXPECT_EXIT && k != BARE_CMD_WAIT && k != BARE_CMD_SHOT && k != BARE_CMD_TREE &&
        k != BARE_CMD_WINDOW)
        h.swallowed = false, h.key = 0;
    h.clock = false;
}

void bare__hints_passed(const BareCommand *c) {
    if (c->kind == BARE_CMD_EXPECT) h.swallowed = false, h.key = 0;   /* the app did what was expected of the key, or needn't */
}

void bare__hints_clock(void) { h.clock = true; }

/* The find and go-to bars of bare_editor are Bare's: the app has no .submitted of theirs to read. */
static bool bares_field(const BareContext *ctx, int elem) {
    const char *file = ctx->elems[elem].file;
    size_t n = file ? strlen(file) : 0;
    return n >= 15 && !strcmp(file + n - 10, "doc_view.c") && !strncmp(file + n - 15, "core", 4);
}

void bare__hints_used(void *window, BareId id) {
    for (int i = 0; i < h.count && i < USED; i++) if (h.used[i].window == window && h.used[i].id == id) return;
    h.used[h.count % USED].window = window;
    h.used[h.count++ % USED].id = id;
}

void bare__hints_key_sends(void *window, const BareCommand *c, int mods) {
    int key = c->key;
    if (key == BARE_KEY_TAB) return;   /* it moves the focus on, and bare_focus(0) wouldn't give it to the app */
    BareContext *ctx = bare__window_ctx(window);
    BareSeenList l = bare__inspect(ctx, false);
    for (int i = 0; i < l.count; i++) {
        const BareSeen *s = &l.at[i];
        if (!s->focused) continue;
        if (s->name && s->name[0]) {
            static char name[BARE_SEEN_LINE];
            bare__quote(s->name, name, sizeof name);
            snprintf(h.who, sizeof h.who, "%s %.150s", bare__role_name(s->role), name);
        } else {
            char id[BARE_SHOWN];
            bare__seen_short(s, id, sizeof id);
            snprintf(h.who, sizeof h.who, "%s%s%s", bare__role_name(s->role), id[0] == '#' ? " " : "", id[0] == '#' ? id : "");
        }
        h.window = window;
        h.key = key;
        h.field = ctx->focus_kind & BARE__FOCUS_FIELD;
        h.submits = key == BARE_KEY_ENTER && !mods && (ctx->focus_kind & BARE__FOCUS_LINE) && !bares_field(ctx, s->hit);
        const char *word = c->source + strlen(c->source);   /* the last word, and of ctrl+s the s */
        while (word > c->source && word[-1] != ' ' && word[-1] != '\t' && word[-1] != '+') word--;
        snprintf(h.word, sizeof h.word, "%s", word);
        ctx->watch_key = key;
        ctx->watch = 0;
        return;
    }
}

void bare__hints_key_ran(void) {
    if (!h.key || !bare__aim_open(h.window)) return;
    BareContext *ctx = bare__window_ctx(h.window);
    h.swallowed = ctx->watch == (BARE__WATCH_TAKEN | BARE__WATCH_DENIED);
    ctx->watch_key = 0;
}

/* A key's name as the keyboard has it. */
static const char *key_name(int key) {
    static char one[4];
    if (key >= BARE_KEY_A && key <= BARE_KEY_Z) return one[0] = (char)('A' + key - BARE_KEY_A), one[1] = 0, one;
    if (key >= BARE_KEY_0 && key <= BARE_KEY_9) return one[0] = (char)('0' + key - BARE_KEY_0), one[1] = 0, one;
    switch (key) {
    case BARE_KEY_ENTER:     return "Enter";
    case BARE_KEY_ESCAPE:    return "Escape";
    case BARE_KEY_SPACE:     return "Space";
    case BARE_KEY_TAB:       return "Tab";
    case BARE_KEY_BACKSPACE: return "Backspace";
    case BARE_KEY_DELETE:    return "Delete";
    case BARE_KEY_HOME:      return "Home";
    case BARE_KEY_END:       return "End";
    case BARE_KEY_LEFT:      return "Left";
    case BARE_KEY_RIGHT:     return "Right";
    case BARE_KEY_UP:        return "Up";
    case BARE_KEY_DOWN:      return "Down";
    default:                 return h.word;
    }
}

/* The line about element id of window, if it got no room. false: it has room, or is gone. */
static bool tell_cramped(void *window, BareId id) {
    if (!bare__aim_open(window)) return false;
    const BareContext *ctx = bare__window_ctx(window);
    BareSeenList l = bare__inspect(bare__window_ctx(window), false);
    static char why[BARE_SHOWN + 200], line[BARE_SEEN_LINE];
    for (int i = 0; i < l.count; i++) {
        if (l.at[i].id != id || !bare__cramped(ctx, &l, i, false, why, sizeof why)) continue;
        bare__seen_short(&l.at[i], line, sizeof line);
        if (line[0] == '#') bare__test_line("  hint     %s %s %s", bare__role_name(l.at[i].role), line, why);
        else bare__test_line("  hint     %s %s", line, why);
        return true;
    }
    return false;
}

/* The elements that the failing command itself points at. */
static bool tell_target(const BareCommand *c) {
    void *window = bare__aim_window();
    /* What should be gone and isn't has a size that is beside the point. */
    bool gone = c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT);
    if (gone || !c->has_target || !window || !bare__aim_open(window)) return false;
    BareSeenList l = bare__inspect(bare__window_ctx(window), false);
    int at[4], n = bare__find(&l, &c->target, at, 4);
    BareId ids[4];
    for (int i = 0; i < n && i < 4; i++) ids[i] = l.at[at[i]].id;   /* the list is made anew below */
    for (int i = 0; i < n && i < 4; i++) if (tell_cramped(window, ids[i])) return true;
    return false;
}

void bare__hints_tell(const BareCommand *c) {
    bool told = tell_target(c);
    for (int i = 0; !told && i < h.count && i < USED; i++) told = tell_cramped(h.used[i].window, h.used[i].id);
    bool key = h.swallowed && (c->kind == BARE_CMD_EXPECT || c->kind == BARE_CMD_EXPECT_EXIT);
    if (key && h.submits)
        bare__test_line("  hint     the app asked for the Enter key, but %s took it. Use .submitted of that bare_input, and "
                        "call it only once in a frame: bool enter = bare_input(...).submitted;", h.who);
    else if (key)
        bare__test_line("  hint     the app asked for the %s key, but %s had the focus and took it%s", key_name(h.key), h.who,
                        h.field ? ". A field keeps the keys it types with: use another key or a button"
                                : ": call bare_focus(0) after the click");
    if (h.clock && !told && !key)
        bare__test_line("  hint     only the numbers differ, and the app slept while this waited. If time should change them, call "
                        "bare_every(1) in each frame; if not, the number itself is wrong");
}
