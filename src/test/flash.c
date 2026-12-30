#include "flash.h"
#include "aim.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <stdio.h>
#include <string.h>

#define WATCHED 32     /* more checks after one command aren't watched */
#define NAMES   1024   /* in a frame with more, nothing is certain */

typedef struct Flash {
    const BareTarget *target;
    const BareCommand *after;   /* the command that acted */
    void    *window;
    int      frames;            /* it was there in so many, each with an event */
    bool     live, gone;        /* in the last frame; no longer, in one without an event */
} Flash;

typedef struct Names { struct { uint32_t text, words; } at[NAMES]; int count; } Names;   /* of a frame; words: without the digits */

static struct {
    Flash at[WATCHED];
    int   count;
    Flash next[2];              /* those that the running command itself looks for, after the one before it */
    Names before, during;       /* the frame before the command; the last one that had a watched target */
    bool  input, release;       /* of the last frame */
} f;

static bool acts(const BareCommand *c) {
    switch (c->kind) {
    case BARE_CMD_EXPECT: case BARE_CMD_EXPECT_EXIT: case BARE_CMD_WAIT: case BARE_CMD_SHOT: case BARE_CMD_TREE: case BARE_CMD_WINDOW:
        return false;
    default: return true;
    }
}

/* What an app is told with one event, and tells its code once. */
static bool is_once(BareCommandKind k) {
    return k == BARE_CMD_CLICK || k == BARE_CMD_DOUBLE || k == BARE_CMD_RIGHT || k == BARE_CMD_KEY || k == BARE_CMD_TYPE;
}

static bool wants_it(const BareCommand *c) {
    return c->has_target && !(c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT ||
                                                             (c->want == BARE_WANT_COUNT && c->x == 0)));
}

static uint32_t name_of(const BareSeen *s, bool digits) {   /* 0: it has none */
    if (!s->name || !s->name[0]) return 0;
    uint32_t h = 2166136261u ^ (uint32_t)s->role;
    for (const char *c = s->name; *c; c++) if (digits || *c < '0' || *c > '9') h = (h ^ (unsigned char)*c) * 16777619u;
    return h ? h : 1;
}

static void keep_names(Names *n, const BareSeenList *l) {
    n->count = 0;
    for (int i = 0; i < l->count && n->count <= NAMES; i++) {
        uint32_t text = name_of(&l->at[i], true);
        if (text && n->count < NAMES) n->at[n->count].text = text, n->at[n->count].words = name_of(&l->at[i], false);
        n->count += text != 0;
    }
}

static bool has_text(const Names *n, uint32_t text) {
    for (int i = 0; i < n->count; i++) if (n->at[i].text == text) return true;
    return false;
}

static bool has_words(const Names *n, uint32_t words) {
    for (int i = 0; i < n->count; i++) if (n->at[i].words == words) return true;
    return false;
}

static bool is_there(const BareContext *ctx, const BareSeen *s) { return ctx->elems[s->hit].opacity >= 0.01f && s->rect.w > 0 && s->rect.h > 0; }

static void watch(const BareTarget *t, const BareCommand *after, void *window, const BareSeenList *l) {
    int i;
    if (f.count < WATCHED && !bare__find(l, t, &i, 1)) f.at[f.count++] = (Flash){ .target = t, .after = after, .window = window };
}

void bare__flash_begin(const BareScript *s, const BareCommand *c) {
    if (!acts(c)) return;
    /* Its own target is looked for before it does anything, so what the command before did counts for that. */
    int own = 0;
    f.next[0].gone = f.next[1].gone = false;
    for (int i = 0; i < f.count && own < 2; i++)
        if (f.at[i].gone && (f.at[i].target == &c->target || f.at[i].target == &c->to)) f.next[own++] = f.at[i];
    f.count = 0;
    void *window = bare__aim_window();
    BareContext *ctx = window ? bare__window_ctx(window) : NULL;
    if (!ctx || !is_once(c->kind)) return;
    BareSeenList l = bare__inspect(ctx, false);
    if (!l.count) return;
    keep_names(&f.before, &l);
    ctx->saw_key_down = false;
    for (const BareCommand *n = c + 1; n < s->at + s->count; n++) {
        if (wants_it(n)) watch(&n->target, c, window, &l);
        if (n->kind == BARE_CMD_DRAG_TO) watch(&n->to, c, window, &l);
        if (acts(n)) break;
    }
}

/* The app itself went on in the frame without an event: to something new, as from "Saving" to "Saved", or back, as from "Computer's turn" to
 * "Your turn". What is drawn once by mistake leaves the rest as it is. A number may be one frame late, so its digits don't make a text new. */
static bool went_on(const BareSeenList *l) {
    static Names now;
    keep_names(&now, l);
    if (now.count > NAMES || f.before.count > NAMES || f.during.count > NAMES) return true;
    for (int i = 0; i < now.count; i++) {
        if (!has_words(&f.before, now.at[i].words) && !has_words(&f.during, now.at[i].words)) return true;
        if (has_text(&f.before, now.at[i].text) && !has_text(&f.during, now.at[i].text)) return true;
    }
    return false;
}

void bare__flash_look(void) {
    bool any = f.input;   /* without an event only what was seen matters */
    for (int i = 0; i < f.count; i++) any = any || f.at[i].live || f.at[i].gone;
    if (!any || !f.count) return;
    BareContext *ctx = bare__aim_open(f.at[0].window) ? bare__window_ctx(f.at[0].window) : NULL;
    BareSeenList l = bare__inspect(ctx, false);
    if (!l.count) { f.count = 0; return; }
    /* The button of a mouse going up can end a .pressed, and a key going up a bare_key_down: then it was there for as long as that. */
    bool quiet = !f.input || (f.release && !ctx->saw_key_down), live = false;
    for (int i = 0; i < f.count; i++) {
        Flash *w = &f.at[i];
        int at;
        bool there = bare__find(&l, w->target, &at, 1) && is_there(ctx, &l.at[at]), other;
        if (there) other = !f.input;   /* it stays without an event */
        else other = w->live && (!quiet || went_on(&l));
        if (other) { *w = f.at[--f.count]; i--; continue; }
        if (there) w->frames++, live = true;
        w->gone = !there && (w->gone || w->live);
        w->live = there;
    }
    if (live) keep_names(&f.during, &l);
}

void bare__flash_drew(bool input, bool release) { f.input = input, f.release = release; }

static const char *asked_with(const BareCommand *c) {
    switch (c->kind) {
    case BARE_CMD_KEY:   return "if (bare_key_pressed(...)) or if (....submitted)";
    case BARE_CMD_TYPE:  return strpbrk(c->text, "\n\r") ? "if (....changed) or if (....submitted)" : "if (....changed)";
    case BARE_CMD_RIGHT: return "if (....right_clicked)";
    default:             return c->target.role == BARE_ROLE_CHECKBOX ? "if (bare_checkbox(...))" : "if (....clicked)";
    }
}

const char *bare__flash_hint(const BareTarget *t) {
    static char line[BARE_SEEN_LINE + 400], name[BARE_SEEN_LINE];
    const Flash *w = NULL;
    for (int i = 0; i < 2; i++) if (f.next[i].gone && f.next[i].target == t) w = &f.next[i];
    for (int i = 0; i < f.count; i++) if (f.at[i].gone && f.at[i].target == t) w = &f.at[i];
    if (!w || w->window != bare__aim_window()) return NULL;
    BareSeenList l = bare__inspect(bare__window_ctx(w->window), false);
    int at;
    if (!l.count || bare__find(&l, t, &at, 1)) return NULL;

    int n = snprintf(line, sizeof line, "%s", bare__role_name(t->role));
    if (t->has_name) bare__quote(t->name, name, sizeof name), n += snprintf(line + n, sizeof line - (size_t)n, " %s", name);
    if (t->id[0]) n += snprintf(line + n, sizeof line - (size_t)n, t->has_index ? " #%s[%u]" : " #%s", t->id, (unsigned)t->index);
    if (w->frames == 1) n += snprintf(line + n, sizeof line - (size_t)n, " was there for one frame only");
    else n += snprintf(line + n, sizeof line - (size_t)n, " was there for %d frames only", w->frames);
    const char *word = w->after->source;
    int len = w->after->kind == BARE_CMD_TYPE ? 6 : (int)strcspn(word, " \t");
    snprintf(line + n, sizeof line - (size_t)n, ", right after the %.*s. If it stands inside %s, it is drawn once: set a bool there, declared before the "
             "loop, and draw it under if (the bool)", len, w->after->kind == BARE_CMD_TYPE ? "typing" : word, asked_with(w->after));
    return line;
}
