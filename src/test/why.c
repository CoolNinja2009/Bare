#include "why.h"
#include "aim.h"
#include "numbers.h"
#include "../backend/headless/headless.h"
#include "../core/internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AHEAD    64     /* so many commands from the running one on are watched: a long script must not make every frame slow */
#define CONTROLS 64     /* those after them aren't watched */
#define VALUE    128    /* a longer text of a field isn't looked at */
#define PIECES   4

/* When the target of a command was there. In one window: the last one that had it. */
typedef struct Last {
    void *window;           /* NULL: it was never there */
    void *in;               /* the window that was looked at for it, last in frame `looked`: with a gap nothing is certain */
    int   looked;
    int   from, to;         /* the frames, the first is 1 */
    bool  older;            /* it was there before `from`, and nobody looked */
    bool  gone;             /* after `to` */
    int   came;             /* the command that ran when it came, -1: none */
    int   acted, during;    /* when it was gone: the last command that did something, the one that ran */
} Last;

/* A slider, a checkbox or a field. */
typedef struct Control {
    void    *window;
    BareId   id;
    BareRole role;
    bool     wrote;         /* in the last frame: the control itself, for its user */
    float    now;           /* what is in it: of a checkbox 0 or 1 */
    char     text[VALUE];
    bool     undone;        /* right after that the app put this back: */
    float    had;           /* what the user had made of it */
    char     had_text[VALUE];
    int      looked;        /* the frame */
} Control;

static struct {
    const BareScript *script;
    Last    *last;          /* one for each command */
    int      frame;
    int      acted, during; /* -1: none yet */
    int      did;           /* the last one that acted and was no wait, -1 */
    bool     input;         /* of the last frame */
    int      input_at;      /* the last frame that had some */
    Control  control[CONTROLS];
    int      count;
    bool     entered;       /* Enter went down in a one-line field, and since then no text on the screen has changed: */
    uint64_t screen;
    void    *window;
    BareId   field;
} y;

static bool only_looks(BareCommandKind k) {
    return k == BARE_CMD_EXPECT || k == BARE_CMD_EXPECT_EXIT || k == BARE_CMD_SHOT || k == BARE_CMD_TREE || k == BARE_CMD_WINDOW;
}

static bool says_gone(const BareCommand *c) {
    return c->kind == BARE_CMD_EXPECT && (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT || (c->want == BARE_WANT_COUNT && c->x == 0));
}

void bare__why_script(const BareScript *s) {
    free(y.last);
    memset(&y, 0, sizeof y);
    y.script = s;
    y.acted = y.during = y.did = -1;
    if (s && s->count) y.last = calloc((size_t)s->count, sizeof *y.last);   /* NULL: nothing is said */
}

void bare__why_begin(const BareCommand *c) {
    if (!y.script) return;
    y.during = (int)(c - y.script->at);
    if (only_looks(c->kind)) return;
    y.acted = y.during;
    if (c->kind != BARE_CMD_WAIT) y.entered = false, y.did = y.during;
}

/* ---- what happens, frame by frame -------------------------------------------------- */

static bool is_there(const BareContext *ctx, const BareSeen *s) { return ctx->elems[s->hit].opacity >= 0.01f && s->rect.w > 0 && s->rect.h > 0; }

static void look_for(int i, void *window, const BareContext *ctx, const BareSeenList *l) {
    Last *p = &y.last[i];
    bool known = p->looked == y.frame - 1 && (!p->looked || p->in == window);
    int at;
    p->in = window, p->looked = y.frame;
    if (bare__first(l, &y.script->at[i].target, &at) && is_there(ctx, &l->at[at])) {
        if (!known || !p->window || p->gone) p->from = y.frame, p->came = known ? y.during : -1, p->older = !known;
        p->window = window, p->to = y.frame, p->gone = false;
    } else if (!known) {
        p->window = NULL;
    } else if (p->window && !p->gone) {
        /* What a command did can show a frame later, more so in another window. */
        bool late = y.did >= 0 && y.frame <= y.input_at + 2;
        p->gone = true, p->acted = y.acted, p->during = late ? y.did : y.during;
    }
}

/* Each target in the window that it will be looked for in. l: of the one that commands are for now. */
static void look_ahead(void *window, BareSeenList l, int from) {
    BareContext *ctx = bare__window_ctx(window);
    for (int i = from; i < y.script->count && i < from + AHEAD; i++) {
        const BareCommand *c = &y.script->at[i];
        if (c->kind == BARE_CMD_WINDOW) {
            int count;
            bool hidden;
            void *w = bare__aim_titled(c->text, &count, &hidden);
            if (count != 1) w = NULL;   /* it comes later, or has another title now */
            if (w != window) {
                window = w;
                ctx = w ? bare__window_ctx(w) : NULL;
                l = ctx ? bare__inspect(ctx, false) : (BareSeenList){ 0 };
            }
        } else if (l.count && c->has_target && !says_gone(c)) {
            look_for(i, window, ctx, &l);
        }
    }
}

static Control *control_of(void *window, const BareSeen *s, bool *is_new) {
    int i = 0;
    while (i < y.count && (y.control[i].window != window || y.control[i].id != s->id)) i++;
    *is_new = i == y.count;
    if (i == CONTROLS) return NULL;
    if (*is_new) y.control[y.count++] = (Control){ .window = window, .id = s->id, .role = s->role };
    return &y.control[i];
}

/* A slider and a checkbox say what the app gave them and what they made of it. A field has only its text: what changes in a frame with input was
 * typed, and what changes in the next one without any wasn't. */
static void look_at_control(void *window, const BareElem *e, const BareSeen *s) {
    bool slider = s->role == BARE_ROLE_SLIDER && e->slider, check = s->role == BARE_ROLE_CHECKBOX, field = s->role == BARE_ROLE_EDIT && s->value;
    if (!slider && !check && !field) return;
    if (field && strlen(s->value) >= VALUE) return;
    bool is_new, wrote = false;
    Control *c = control_of(window, s, &is_new);
    if (!c) return;
    if (c->looked != y.frame - 1) is_new = true, c->wrote = false;   /* what happened meanwhile isn't known */
    c->looked = y.frame;
    if (field) {
        BareCommandKind k = y.during < 0 ? BARE_CMD_WAIT : y.script->at[y.during].kind;
        bool other = !is_new && strcmp(c->text, s->value);
        wrote = other && y.input && s->value[0] && (k == BARE_CMD_TYPE || k == BARE_CMD_KEY);
        if (other && !y.input && c->wrote) c->undone = true, memcpy(c->had_text, c->text, VALUE);
        snprintf(c->text, VALUE, "%s", s->value);
    } else {
        float given = slider ? e->box.a11y.now : e->box.a11y.checked;
        wrote = e->late & (slider ? BARE__LATE_NOW : BARE__LATE_CHECKED);
        if (!is_new && c->wrote && given != c->now) c->undone = true, c->had = c->now;
        c->now = slider ? s->now : s->checked;
    }
    if (wrote) c->undone = false;
    c->wrote = wrote;
}

static uint64_t mix(uint64_t h, const char *s) {
    for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    return (h ^ 0xFF) * 1099511628211u;
}

/* All that can be read on the screen. */
static uint64_t screen(void) {
    uint64_t h = 14695981039346656037u;
    void *w;
    for (int i = 0; (w = bare__headless_window(i)) != NULL; i++) {
        BareContext *ctx = bare__window_ctx(w);
        if (!ctx || !bare__headless_shown(w)) continue;
        BareSeenList l = bare__inspect(ctx, false);
        for (int j = 0; j < l.count; j++) {
            const BareSeen *s = &l.at[j];
            char state[64];
            snprintf(state, sizeof state, "%d %g %d%d%d%d", (int)s->role, (double)s->now, s->checked, s->mixed, s->selected, s->disabled);
            h = mix(mix(mix(h, s->name), s->value), state);
        }
    }
    return h;
}

void bare__why_look(int from) {
    void *window = bare__aim_window();
    BareContext *ctx = window ? bare__window_ctx(window) : NULL;
    if (y.entered && screen() != y.screen) y.entered = false;
    if (!y.script) return;
    BareSeenList l = { 0 };
    if (ctx) l = bare__inspect(ctx, false);
    if (!l.count) { y.frame += y.frame > 0; return; }   /* not the first yet, or one that nobody looked at */
    y.frame++;
    for (int i = 0; i < l.count; i++) look_at_control(window, &ctx->elems[l.at[i].hit], &l.at[i]);
    if (y.last) look_ahead(window, l, from);   /* last: it can make the list anew */
}

void bare__why_drew(bool input, bool enter) {
    y.input = input;
    if (input) y.input_at = y.frame + 1;
    void *window = enter ? bare__aim_window() : NULL;
    BareContext *ctx = window ? bare__window_ctx(window) : NULL;
    if (!ctx || !y.script) return;
    y.entered = (ctx->focus_kind & BARE__FOCUS_LINE) && ctx->focus_id;
    if (!y.entered) return;
    y.window = window, y.field = ctx->focus_id, y.screen = screen();
    ctx->saw_submit = 0;
}

/* ---- the reasons --------------------------------------------------------------------- */

static char line[BARE_SEEN_LINE * 2 + 400];

/* The start of s, at most max bytes and only whole characters. */
static size_t start_of(const char *s, size_t max) {
    size_t n = strlen(s);
    if (n <= max) return n;
    for (n = max; n && ((unsigned char)s[n] & 0xC0) == 0x80;) n--;
    return n;
}

/* s in quotes, cut after so many bytes: a line is no place for a whole page. */
static void quote_start(const char *s, size_t max, char *out, size_t size) {
    char text[BARE_SEEN_TEXT + 1];
    size_t n = start_of(s, max);
    snprintf(text, sizeof text, "%.*s", (int)n, s);
    bare__quote(text, out, size);
    if (s[n]) snprintf(out + strlen(out), size - strlen(out), "...");
}

/* edit "Celsius". Valid until the call after the next. */
static const char *called(const BareSeen *s) {
    static char out[2][BARE_SEEN_LINE];
    static int next;
    char *o = out[next = !next], name[BARE_SEEN_LINE] = "";
    bool named = s->name && s->name[0];
    if (named) quote_start(s->name, 150, name, sizeof name);
    snprintf(o, BARE_SEEN_LINE, "%s%s%s", bare__role_name(s->role), named || s->id_name ? " " : "", named ? name : s->id_name ? s->id_name : "");
    return o;
}

/* The elements of the window that commands are for. false: there are none to look at. */
static bool list_now(BareSeenList *l, void **window) {
    *window = bare__aim_window();
    BareContext *ctx = *window ? bare__window_ctx(*window) : NULL;
    if (ctx) *l = bare__inspect(ctx, false);
    return ctx && l->count;
}

/* c looks for something that should be there, and nothing there is written like it. */
static bool is_missing(const BareCommand *c, BareSeenList *l, void **window) {
    int at;
    if (!c->has_target || says_gone(c) || !list_now(l, window) || bare__find(l, &c->target, &at, 1)) return false;
    return (c->kind == BARE_CMD_EXPECT && c->want == BARE_WANT_COUNT) || bare__aim_plain_miss();
}

static bool is_digit(char c) { return c >= '0' && c <= '9'; }

/* One of the numbers in s is v, but for what is behind its point, and isn't `other`. */
static bool has_number(const char *s, float v, float other) {
    for (const char *c = s; *c; c++) {
        if (!is_digit(*c) || (c > s && (is_digit(c[-1]) || (c[-1] == '.' && c - s > 1 && is_digit(c[-2]))))) continue;
        double n = 0;
        for (const char *d = c; is_digit(*d); d++) n = n * 10 + (*d - '0');
        if (c > s && c[-1] == '-') n = -n;
        if (fabs(n - (double)v) < 1 && fabs(n - (double)other) >= 1) return true;
    }
    return false;
}

static bool is_word_char(char c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (unsigned char)c >= 0x80; }

static bool has_word(const char *s, const char *word) {
    size_t n = strlen(word);
    for (const char *at = s; n && (at = strstr(at, word)) != NULL; at++)
        if ((at == s || !is_word_char(at[-1])) && !is_word_char(at[n])) return true;
    return false;
}

/* What the user had made of it is what c wants to see, in it or in a text. */
static bool wants_back(const BareCommand *c, const BareSeenList *l, const Control *k, const BareSeen *s) {
    int at;
    if (c->kind != BARE_CMD_EXPECT || !c->has_target) return false;
    bool found = bare__find(l, &c->target, &at, 1) == 1;
    char number[32];
    if (found && l->at[at].id == k->id) {
        switch (c->want) {
        case BARE_WANT_CHECKED:   return k->role == BARE_ROLE_CHECKBOX && k->had == 1;
        case BARE_WANT_UNCHECKED: return k->role == BARE_ROLE_CHECKBOX && k->had == 0;
        case BARE_WANT_VALUE:
            if (k->role == BARE_ROLE_EDIT) return !strcmp(k->had_text, c->text);
            BareSeen was = *s;
            was.now = k->had;
            return bare__seen_number(&was, number, sizeof number) && !strcmp(number, c->text);
        default: return false;
        }
    }
    if (found || says_gone(c) || c->target.role != BARE_ROLE_TEXT || !c->target.has_name) return false;
    if (k->role == BARE_ROLE_SLIDER) return has_number(c->target.name, k->had, k->now);
    return k->role == BARE_ROLE_EDIT && has_word(c->target.name, k->had_text) && !has_word(k->text, k->had_text);
}

const char *bare__why_undone(const BareCommand *c) {
    BareSeenList l;
    void *window;
    if (!list_now(&l, &window)) return NULL;
    for (int i = 0; i < y.count; i++) {
        const Control *k = &y.control[i];
        const BareSeen *s = l.at, *end = l.at + l.count;
        if (!k->undone || k->window != window) continue;
        while (s < end && s->id != k->id) s++;
        if (s == end || !wants_back(c, &l, k, s)) continue;
        if (k->role == BARE_ROLE_EDIT) {
            char had[BARE_SEEN_LINE], now[BARE_SEEN_LINE];
            if (!strcmp(k->text, k->had_text)) continue;
            quote_start(k->had_text, 100, had, sizeof had);
            quote_start(k->text, 100, now, sizeof now);
            snprintf(line, sizeof line, "%s had %s typed into it, and then the app itself set its text to %s", called(s), had, now);
        } else if (k->now == k->had) {
            continue;
        } else if (k->role == BARE_ROLE_CHECKBOX) {
            snprintf(line, sizeof line, "%s was %s, and then the app itself set its variable to %s", called(s), k->had == 1 ? "checked" : "unchecked", k->now == 1 ? "true" : "false");
        } else {
            char had[32], now[32];
            BareSeen was = *s;
            was.now = k->had;
            bare__seen_number(&was, had, sizeof had);
            bare__seen_number(s, now, sizeof now);
            snprintf(line, sizeof line, "%s was moved to %s, and then the app itself set its variable to %s", called(s), had, now);
        }
        return line;
    }
    return NULL;
}

/* The text of the target with another number. NULL: none is there. */
static const BareSeen *other_number(const BareSeenList *l, const BareTarget *t) {
    int at[BARE_NEAR], n = t->role == BARE_ROLE_TEXT && t->has_name ? bare__near(l, t, -1, at, BARE_NEAR) : 0;
    for (int i = 0; i < n; i++) {
        const BareSeen *s = &l->at[at[i]];
        if (s->role == BARE_ROLE_TEXT && s->name && strcmp(s->name, t->name) && bare__same_but_numbers(s->name, t->name)) return s;
    }
    return NULL;
}

const char *bare__why_ran_away(const BareCommand *c) {
    BareSeenList l;
    void *window;
    const BareSeen *s = is_missing(c, &l, &window) ? other_number(&l, &c->target) : NULL;
    return s ? bare__numbers_ran_away(window, s, c->target.name) : NULL;
}

/* ---- almost the same text -------------------------------------------------------------- */

/* bare_fmt("Total: %d", n) for "Total: 6". false: that isn't how it can be written. */
static bool as_format(const char *text, char *out, size_t size) {
    size_t n = 0;
    int numbers = 0;
    for (const char *c = text; *c; c++) {
        if (n + 3 >= size || *c == '%' || *c == '"' || *c == '\\' || (unsigned char)*c < 0x20) return false;
        if (!is_digit(*c)) { out[n++] = *c; continue; }
        if ((c > text && c[-1] == '-') || (*c == '0' && is_digit(c[1]))) return false;   /* %d brings its own minus, and no zero before */
        while (is_digit(c[1])) c++;
        if (++numbers > 1) return false;
        out[n++] = '%', out[n++] = 'd';
    }
    out[n] = 0;
    return numbers == 1;
}

/* b goes on where a ends: on its line, and not far to the side. */
static bool goes_on(BareRect a, BareRect b) {
    float height = fminf(a.h, b.h), shared = fminf(a.y + a.h, b.y + b.h) - fmaxf(a.y, b.y);
    return shared > height / 2 && b.x > a.x && b.x - (a.x + a.w) < height * 2;
}

/* How many texts from i on, one after another but for controls between them, make up the wanted one, with or without spaces. 0: they don't. */
static int pieces(const BareSeenList *l, int i, const char *wanted, int *at) {
    const char *rest = wanted;
    BareRect last = { 0 };
    for (int n = 0; i < l->count && n < PIECES; i++) {
        const BareSeen *s = &l->at[i];
        size_t len = s->role == BARE_ROLE_TEXT && s->name ? strlen(s->name) : 0;
        if (!len && !n) return 0;
        if (!len) { if (s->role && goes_on(last, s->visible)) last = s->visible; continue; }   /* as the button of "Milk:" [-] "6" [+] */
        if (n && !goes_on(last, s->visible)) return 0;
        if (n && *rest == ' ' && s->name[0] != ' ') rest++;
        else if (n && is_digit(rest[-1]) && is_digit(*rest)) return 0;   /* two numbers beside each other aren't one */
        if (strncmp(rest, s->name, len) || !(s->visible.w > 0 && s->visible.h > 0)) return 0;
        at[n++] = i;
        last = s->visible;
        rest += len;
        if (!*rest) return n > 1 ? n : 0;
    }
    return 0;
}

static const char *in_pieces(const BareSeenList *l, const BareTarget *t) {
    static const char *const words[] = { "", "", "two", "three", "four" };
    int at[PIECES], n = 0;
    for (int i = 0; i < l->count && !n; i++) n = pieces(l, i, t->name, at);
    if (!n) return NULL;
    int len = snprintf(line, sizeof line, "it stands in %s texts:", words[n]);
    for (int i = 0; i < n; i++) {
        char one[BARE_SEEN_LINE];
        quote_start(l->at[at[i]].name, 60, one, sizeof one);
        len += snprintf(line + len, sizeof line - (size_t)len, "%s %s", i == 0 ? "" : i == n - 1 ? " and" : ",", one);
    }
    char format[128];
    if (as_format(t->name, format, sizeof format)) snprintf(line + len, sizeof line - (size_t)len, ". Make it one: bare_text(bare_fmt(\"%s\", n))", format);
    else snprintf(line + len, sizeof line - (size_t)len, ". Make it one bare_text");
    return line;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool same_but_case(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) a++, b++;
    return !*a && !*b;
}

/* No letter and no digit: a sign, a space or the end of a line. Another word or number is another text. */
static bool is_sign(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) if (is_word_char(s[i]) && (unsigned char)s[i] < 0x80) return false;
    return n <= 4;
}

/* "%d", "%.1f": what bare_fmt would have filled in. */
static bool is_format(const char *s, size_t n) {
    size_t i = 1;
    if (n < 2 || n > 6 || s[0] != '%') return false;
    while (i < n - 1 && (is_digit(s[i]) || strchr(".+- l", s[i]))) i++;
    return i == n - 1 && strchr("dufgsic", s[i]);
}

static const char *part(const char *s, size_t n, char *out, size_t size) {
    char text[16];
    if (n == 1 && *s == ' ') return "a space";
    snprintf(text, sizeof text, "%.*s", (int)n, s);
    bare__quote(text, out, size);
    return out;
}

/* Where the difference is: before the word that follows it, or at an end. */
static const char *place(const char *from, const char *rest, const char *whole) {
    static char out[80];
    char word[24], quoted[60];
    size_t n = strcspn(rest, " \t\n");
    if (!*rest) return "at the end";
    if (from == whole) return "at the start";
    if (!n || n >= sizeof word) return "in it";
    snprintf(word, sizeof word, "%.*s", (int)n, rest);
    bare__quote(word, quoted, sizeof quoted);
    snprintf(out, sizeof out, "before %s", quoted);
    return out;
}

/* got: what is there, whose: "the app's text". */
static const char *difference(const char *want, const char *got, const char *whose, bool text) {
    char quoted[BARE_SEEN_LINE], a[80], b[80];
    if (same_but_case(want, got)) {
        bare__quote(got, quoted, sizeof quoted);
        snprintf(line, sizeof line, "the only difference is capital letters: the app writes %s", quoted);
        return line;
    }
    size_t w = strlen(want), g = strlen(got), start = 0, end = 0;
    while (start < w && start < g && want[start] == got[start]) start++;
    while (end < w - start && end < g - start && want[w - 1 - end] == got[g - 1 - end]) end++;
    while (start && ((want[start] & 0xC0) == 0x80 || (got[start] & 0xC0) == 0x80)) start--;   /* whole characters */
    while (end && ((want[w - end] & 0xC0) == 0x80 || (got[g - end] & 0xC0) == 0x80)) end--;
    const char *more = got + start, *less = want + start;
    size_t extra = g - start - end, lacks = w - start - end;
    if (start + end < 2) return NULL;
    if (is_format(more, extra) && lacks && lacks <= 12) {
        snprintf(line, sizeof line, "the only difference: %s has %s in place of %s. %s", whose, part(more, extra, a, sizeof a), part(less, lacks, b, sizeof b),
                 text ? "bare_text shows a % as it is: bare_text(bare_fmt(...)) fills it in" : "A % is shown as it is: bare_fmt(...) fills it in");
        return line;
    }
    if (!is_sign(more, extra) || !is_sign(less, lacks) || (start + end) * 2 < w) return NULL;
    if (!lacks) snprintf(line, sizeof line, "the only difference: %s has %s %s", whose, part(more, extra, a, sizeof a), place(more, more + extra, got));
    else if (!extra) snprintf(line, sizeof line, "the only difference: %s lacks %s %s", whose, part(less, lacks, b, sizeof b), place(less, less + lacks, want));
    else snprintf(line, sizeof line, "the only difference: %s has %s in place of %s", whose, part(more, extra, a, sizeof a), part(less, lacks, b, sizeof b));
    return line;
}

/* The script knows it as a thing of its own. */
static bool is_named(const char *name) {
    for (int i = 0; i < y.script->count; i++) {
        const BareTarget *t = &y.script->at[i].target;
        if (y.script->at[i].has_target && t->has_name && !strcmp(t->name, name)) return true;
    }
    return false;
}

const char *bare__why_almost(const BareCommand *c) {
    BareSeenList l;
    void *window;
    const BareTarget *t = &c->target;
    if (!y.script || !is_missing(c, &l, &window) || !t->has_name || !t->name[0] || t->id[0] || t->has_index) return NULL;
    const char *said = t->role == BARE_ROLE_TEXT ? in_pieces(&l, t) : NULL;
    int at[BARE_NEAR], n = said ? 0 : bare__near(&l, t, -1, at, BARE_NEAR);
    for (int i = 0; i < n && !said; i++) {
        const BareSeen *s = &l.at[at[i]];
        if (s->role != t->role || !s->name || !s->name[0] || bare__same_but_numbers(s->name, t->name) || is_named(s->name)) continue;
        char whose[64] = "the app's text";
        if (s->role != BARE_ROLE_TEXT) snprintf(whose, sizeof whose, "the %.40s's name", s->role == BARE_ROLE_EDIT ? "field" : bare__role_name(s->role));
        said = difference(t->name, s->name, whose, s->role == BARE_ROLE_TEXT);
    }
    return said;
}

/* ---- the others ------------------------------------------------------------------------- */

static bool same_target(const BareTarget *a, const BareTarget *b) {
    for (; a && b; a = a->in, b = b->in)
        if (a->role != b->role || a->has_name != b->has_name || (a->has_name && strcmp(a->name, b->name)) || strcmp(a->id, b->id) ||
            a->has_index != b->has_index || a->index != b->index) return false;
    return !a && !b;
}

const char *bare__why_left(const BareCommand *c) {
    BareSeenList l;
    void *window;
    if (!y.last || !is_missing(c, &l, &window)) return NULL;
    int me = (int)(c - y.script->at);
    const Last *p = &y.last[me];
    if (p->window != window || !p->gone) return NULL;
    for (int i = p->during < 0 ? 0 : p->during; i < me; i++) {   /* the script knows that it left: it should have come back */
        const BareCommand *b = &y.script->at[i];
        if (says_gone(b) && same_target(&b->target, &c->target)) return NULL;
        if (b->kind == BARE_CMD_EXPECT && c->target.has_name && b->target.has_name && b->target.role == c->target.role &&
            strcmp(b->target.name, c->target.name) && bare__same_but_numbers(b->target.name, c->target.name)) return NULL;
    }
    int frames = p->to - p->from + 1;
    char times[48] = "";
    if (!p->older) snprintf(times, sizeof times, frames == 1 ? " for one frame" : " for %d frames", frames);
    if (p->during < 0 || p->acted < 0) {
        if (p->from == 1 && frames == 1) snprintf(line, sizeof line, "it was there in the first frame, and gone in the next one, without any input");
        else snprintf(line, sizeof line, "it was there%s, and then gone, without any input", times);
        return line;
    }
    const BareCommand *during = &y.script->at[p->during];
    const char *source = during->source;
    size_t cut = start_of(source, 200);
    const char *dots = source[cut] ? "..." : "";
    if (p->came == p->during) snprintf(line, sizeof line, "it was there%s only, during %.*s%s", times, (int)cut, source, dots);
    else if (during->kind == BARE_CMD_WAIT || only_looks(during->kind))
        snprintf(line, sizeof line, "it was there, and left without any input, during %.*s%s", (int)cut, source, dots);
    else snprintf(line, sizeof line, "it was there until %.*s%s", (int)cut, source, dots);
    return line;
}

const char *bare__why_enter(const BareCommand *c) {
    BareSeenList l;
    void *window;
    if (!y.entered || c->kind != BARE_CMD_EXPECT || !is_missing(c, &l, &window) || window != y.window) return NULL;
    if (bare__window_ctx(window)->saw_submit != y.field) return NULL;
    for (int i = 0; i < l.count; i++) {
        if (l.at[i].id != y.field) continue;
        snprintf(line, sizeof line, "%s took Enter (.submitted was true), and no text on the screen changed. What Enter should do goes into "
                 "if (bare_input(...).submitted)", called(&l.at[i]));
        return line;
    }
    return NULL;
}

const char *bare__why_label(const BareCommand *c) {
    BareSeenList l;
    void *window;
    const BareTarget *t = &c->target;
    if (!is_missing(c, &l, &window) || t->role != BARE_ROLE_EDIT || !t->has_name || !t->name[0]) return NULL;
    const BareContext *ctx = bare__window_ctx(window);
    const BareSeen *field = NULL;
    int fields = 0, texts = 0;
    for (int i = 0; i < l.count; i++) {
        const BareSeen *s = &l.at[i];
        if (s->role == BARE_ROLE_TEXT && s->name) {
            size_t n = strlen(t->name);   /* also with the usual colon */
            texts += !strncmp(s->name, t->name, n) && (!s->name[n] || !strcmp(s->name + n, ":"));
        }
        if (s->role == BARE_ROLE_EDIT && ctx->elems[s->hit].no_label) field = s, fields++;
    }
    if (!texts || !fields) return NULL;
    char name[BARE_SEEN_LINE], where[128] = "";
    bare__quote(t->name, name, sizeof name);
    if (fields == 1 && field->file) {
        const char *file = field->file;
        for (const char *f = file; *f; f++) if (*f == '/' || *f == '\\') file = f + 1;
        snprintf(where, sizeof where, " (%.100s:%d)", file, field->line);
    }
    snprintf(line, sizeof line, "a text beside a field doesn't name it: give that bare_input%s .label = %s", where, name);
    return line;
}
