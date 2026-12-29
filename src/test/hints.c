#include "hints.h"
#include "aim.h"
#include "flash.h"
#include "run.h"
#include "read.h"
#include "sight.h"
#include "why.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdio.h>
#include <string.h>

#define WHO  (BARE_SHOWN + 640)   /* a name of 150 bytes, each written as \x00 */
#define SENT 128
#define USED 32   /* the newest ones: a longer test has long moved on from what is before them */

static struct {
    struct { void *window; BareId id; } used[USED];
    int   count;                   /* all that were ever added */
    void *last_window;             /* the one that the last command which did something used. last 0: none */
    BareId last;
    void *window;                  /* of the key */
    int   key;                     /* BARE_KEY_NONE: none is watched, and none was swallowed */
    bool  swallowed, submits;      /* submits: it was Enter in a one-line field of the app's */
    bool  field;                   /* a field took it, so it had the focus to type with */
    const char *number;            /* bare__hints_number */
    bool  slept;                   /* bare__hints_slept */
    bool  resized;                 /* the script gave the window another size */
    char  word[24];                /* the key, as the script says it */
    char  who[WHO];                /* what took it */
    BareId field_id;
    char  text[SENT];              /* what was in the field then, "": nothing, or too much */
    /* An Enter that was lost, after which more was typed behind the text that it should have sent. */
    bool  lost_maybe, lost;        /* maybe: it was the last thing that was done */
    bool  lost_before;             /* something else was done since: it may be the reason, or that. Nothing uncertain is said then */
} h;

void bare__hints_begin(const BareCommand *c) {
    BareCommandKind k = c->kind;
    /* What only looks or waits leaves the key as the last thing that was done to the app. */
    if (k != BARE_CMD_EXPECT && k != BARE_CMD_EXPECT_EXIT && k != BARE_CMD_WAIT && k != BARE_CMD_SHOT && k != BARE_CMD_TREE &&
        k != BARE_CMD_WINDOW) {
        h.swallowed = false, h.key = 0, h.last = 0;
        if (k != BARE_CMD_TYPE) h.lost_before = h.lost_before || h.lost, h.lost = h.lost_maybe = false;
    }
    h.number = NULL;
    h.slept = false;
    h.resized = h.resized || k == BARE_CMD_RESIZE;
}

void bare__hints_passed(const BareCommand *c) {
    /* The app did what was expected of the key, or needn't. */
    if (c->kind == BARE_CMD_EXPECT) h.swallowed = false, h.key = 0, h.lost_maybe = h.lost = h.lost_before = false;
}

void bare__hints_number(const char *line) { h.number = line; }
void bare__hints_slept(void) { h.slept = true; }

/* The find and go-to bars of bare_editor are Bare's: the app has no .submitted of theirs to read. */
static bool bares_field(const BareContext *ctx, int elem) {
    const char *file = ctx->elems[elem].file;
    size_t n = file ? strlen(file) : 0;
    return n >= 15 && !strcmp(file + n - 10, "doc_view.c") && !strncmp(file + n - 15, "core", 4);
}

/* The text of field id, "" if there is none or it is too long to keep. */
static void text_of(void *window, BareId id, char out[SENT]) {
    BareSeenList l = bare__inspect(bare__window_ctx(window), false);
    out[0] = 0;
    for (int i = 0; i < l.count; i++)
        if (l.at[i].id == id && l.at[i].value && strlen(l.at[i].value) < SENT) strcpy(out, l.at[i].value);
}

void bare__hints_used(void *window, BareId id) {
    h.last_window = window, h.last = id;
    if (h.lost && (window != h.window || id != h.field_id)) h.lost = false, h.lost_before = true;
    if (h.lost_maybe) {   /* it is typed into: is this the field, with its text still in it? */
        char now[SENT];
        text_of(window, id, now);
        if (window == h.window && id == h.field_id && !strcmp(now, h.text)) h.lost = true;
        h.lost_maybe = false;
    }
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
            static char name[WHO - 32];
            bare__quote_start(s->name, 150, name, sizeof name);
            snprintf(h.who, sizeof h.who, "%s %s", bare__role_name(s->role), name);
        } else {
            char id[BARE_SHOWN];
            bare__seen_short(s, id, sizeof id);
            snprintf(h.who, sizeof h.who, "%s%s%s", bare__role_name(s->role), id[0] == '#' ? " " : "", id[0] == '#' ? id : "");
        }
        h.window = window;
        h.field_id = s->id;
        h.text[0] = 0;
        if (s->value && strlen(s->value) < SENT) strcpy(h.text, s->value);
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
    h.lost_maybe = h.swallowed && h.submits && h.text[0];
    ctx->watch_key = 0;
}

void bare__hints_key_shown(void) {
    /* .submitted is true whether the app reads it or not. When the screen changed, it probably does, and asks for the key as well. */
    if (h.swallowed && h.submits && !bare__why_enter_unseen()) h.swallowed = h.lost_maybe = false;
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

/* It points at an element that should be there. What should be gone and isn't has a size that is beside the point. */
static bool wants(const BareCommand *c) {
    return c->has_target && !(c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT));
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

#define WIDE 1600   /* a larger window doesn't fit on an ordinary screen */
#define TALL 900

/* The window has no room for what the command points at. One way out is said: a larger window shows everything at once, so .scroll is only
 * for when that can't be. */
static bool tell_outgrown(const BareCommand *c) {
    void *window = bare__aim_window();
    bool looks = c->kind == BARE_CMD_EXPECT;
    if (!wants(c) || !window || (looks && c->want == BARE_WANT_COUNT)) return false;
    BareContext *ctx = bare__window_ctx(window);
    const BareTarget *targets[2] = { &c->target, c->kind == BARE_CMD_DRAG_TO ? &c->to : NULL };
    BareSeenList l = bare__inspect(ctx, false);
    /* The size is the one that the app gave, and it can give another. */
    bool given = window == bare__window_main() && !h.resized && !bare__headless_asked()->width && bare__window_zoom(window) == 1;
    for (int k = 0; k < 2 && targets[k]; k++) {
        int i, width, height;
        char scroll[256], size[48], enlarge[128] = "";
        if (bare__pick(ctx, &l, targets[k], looks, &i, 1) != 1 || (!looks && l.at[i].disabled)) continue;
        const char *why = bare__unseen(ctx, &l, i, true);
        bool hidden = why && (!strncmp(why, "out of sight", 12) || (looks && !strncmp(why, "only ", 5)));
        if (!hidden || !bare__outgrown(ctx, &l, i, &width, &height, scroll, sizeof scroll)) continue;
        if (given && width && width <= WIDE && height <= TALL)
            snprintf(enlarge, sizeof enlarge, "make the window larger in bare_window(%d, %d, ...)", width, height);
        if (!enlarge[0] && !scroll[0]) continue;
        bool wide = width > (int)ctx->width, tall = height > (int)ctx->height;
        if (wide && tall) snprintf(size, sizeof size, "at least %d x %d", width, height);
        else if (wide || tall) snprintf(size, sizeof size, "at least %d of %s", wide ? width : height, wide ? "width" : "height");
        else snprintf(size, sizeof size, "more");
        bare__test_line("  hint     the window is %.0f x %.0f and this needs %s: %s", (double)ctx->width, (double)ctx->height, size,
                        enlarge[0] ? enlarge : scroll);
        return true;
    }
    return false;
}

/* The elements that the failing command itself points at. */
static bool tell_target(const BareCommand *c) {
    void *window = bare__aim_window();
    if (!wants(c) || !window || !bare__aim_open(window)) return false;
    BareSeenList l = bare__inspect(bare__window_ctx(window), false);
    int at[4], n = bare__find(&l, &c->target, at, 4);
    BareId ids[4];
    for (int i = 0; i < n && i < 4; i++) ids[i] = l.at[at[i]].id;   /* the list is made anew below */
    for (int i = 0; i < n && i < 4; i++) if (tell_cramped(window, ids[i])) return true;
    return false;
}

/* What the test saw for itself, the surest first. NULL: nothing that explains it. left: it says only when
 * the target was last there, and that an app slept explains more. */
static const char *surest(const BareCommand *c, bool *left) {
    const char *(*const why[])(const BareCommand *) = { bare__why_undone, bare__why_ran_away, bare__why_almost, bare__why_left, bare__why_enter, bare__why_label };
    const char *said = wants(c) ? bare__flash_hint(&c->target) : NULL;
    if (!said && c->kind == BARE_CMD_DRAG_TO) said = bare__flash_hint(&c->to);
    *left = false;
    for (int i = 0; i < (int)(sizeof why / sizeof *why) && !said; i++) {
        if (why[i] == bare__why_enter && h.swallowed) continue;   /* the hint about the key says which call was the wrong one */
        said = why[i](c);
        *left = said && why[i] == bare__why_left;
    }
    return said;
}

/* A control that the script used got no room. */
static bool tell_used(void) {
    for (int i = 0; i < h.count && i < USED; i++) if (tell_cramped(h.used[i].window, h.used[i].id)) return true;
    return false;
}

/* c expects something that more text in the field could have spoiled: a text, or that field. */
static bool of_the_lost(const BareCommand *c) {
    if (!wants(c)) return false;
    if (c->target.role == BARE_ROLE_TEXT) return true;
    void *window = bare__aim_window();
    if (!window || !bare__aim_open(window)) return false;
    BareSeenList l = bare__inspect(bare__window_ctx(window), false);
    int i;
    return bare__first(&l, &c->target, &i) && (l.at[i].role == BARE_ROLE_TEXT || (window == h.window && l.at[i].id == h.field_id));
}

static void tell_enter(const char *who) {
    bare__test_line("  hint     the app asked for the Enter key, but %s took it. Use .submitted of that bare_input, and "
                    "call it only once in a frame: bool enter = bare_input(...).submitted;", who);
}

/* All hints are printed here, and each ends it: two reasons for one failure would leave the choice to the reader. What is nearer to the
 * failure comes first: what was seen of the target, its room, what the last command ran into, and then what is only likely. */
void bare__hints_tell(const BareCommand *c) {
    bool left, check = c->kind == BARE_CMD_EXPECT;
    const char *said = surest(c, &left);
    if (said && !(left && h.slept)) { bare__test_line("  hint     %s", said); return; }
    if (tell_outgrown(c) || tell_target(c)) return;
    if (h.swallowed && (check || c->kind == BARE_CMD_EXPECT_EXIT)) {
        if (h.submits) tell_enter(h.who);
        else bare__test_line("  hint     the app asked for the %s key, but %s had the focus and took it%s", key_name(h.key), h.who,
                             h.field ? ". A field keeps the keys it types with: use another key or a button"
                                     : ": call bare_focus(0) after the click");
        return;
    }
    if (h.lost && check && of_the_lost(c)) { tell_enter(h.who); return; }
    if (h.last && tell_cramped(h.last_window, h.last)) return;
    if (h.lost || h.lost_before) return;   /* what follows is a guess, and would lead away from the key */
    if (h.slept) {
        bare__test_line("  hint     nothing asked for a frame while the script waited: an app sleeps until there is input. "
                        "bare_every(1) or bare_wake_in(1) wakes it, and bare_time() is its clock, not time()");
        return;
    }
    if (tell_used()) return;
    if (h.number) bare__test_line("  hint     %s", h.number);
}
