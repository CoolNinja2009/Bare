/* command.c: reads one command: the grammar of the language, and which mistake is which. expect.c has that of expect. */
#include "read.h"
#include "words.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIXELS 1000000      /* the most that something is scrolled or dragged by */
#define ITEMS  16777216     /* a float holds every whole number up to here */

static bool digit(char c) { return c >= '0' && c <= '9'; }

static bool no_memory(BareRead *r) { return bare__read_wrong(r, "out of memory"); }

static const BareHint *hint_here(const BareRead *r, const BareHint *list, size_t *len) {
    return r->tok.kind == BARE_TOK_WORD ? bare__hint(list, r->tok.from, r->end, len) : NULL;
}

static void repair_hint(BareRead *r, const BareHint *h, size_t len) {
    if (h->right[0]) bare__read_repair(r, r->tok.from, r->tok.from + len, h->right);
    else bare__read_cut(r, r->tok.from, r->tok.from + len);
    if (h->other) bare__read_repair(r, r->tok.from, r->tok.from + len, h->other);
}

const char *bare__number_end(const BareToken *t, const char *end) {
    const char *open = t->to;
    while (open < end && *open == ' ') open++;
    const char *close = *t->from == '(' || (open < end && *open == '(') ? memchr(t->from, ')', (size_t)(end - t->from)) : NULL;
    return close ? close + 1 : t->to;
}

/* ---- parts of a command ------------------------------------------------------ */

bool bare__leftover(BareRead *r, BareCommandKind kind) {
    const BareToken *t = &r->tok;
    char what[BARE_SHOWN];
    bare__shown(what, t->from, t->to);
    size_t len = 0;
    const BareHint *h;
    if (t->kind == BARE_TOK_ID) {
        bare__read_wrong(r, "%s is one too many here. If it's a comment, it needs a space after the #", what);
        BareRead ahead = *r;   /* only words after it can be one: anything else may be a check */
        bool words = false, ok;
        while ((ok = bare__read_next(&ahead)) && ahead.tok.kind == BARE_TOK_WORD && !digit(*ahead.tok.from)) words = true;
        if (words && ok && t->from[1] != '"' && ahead.tok.kind == BARE_TOK_END && !bare__find_state(t->to, r->end))
            bare__read_repair(r, t->from, t->from + 1, "# ");
    } else if (t->kind == BARE_TOK_STRING) {
        bare__read_wrong(r, "%s is one text too many here", what);
    } else if (*t->from == '[') {   /* the end of a line that bare tree printed */
        const char *close = memchr(t->from, ']', (size_t)(r->end - t->from)), *to = close ? close + 1 : t->to;
        bare__read_wrong(r, "leave out %s: a place isn't checked", bare__shown(what, t->from, to));
        bare__read_cut(r, t->from, to);
    } else if (*t->from == '!') {
        bare__read_wrong(r, "leave out %s: it's a remark of bare tree and isn't checked", bare__shown(what, t->from, r->end));
        bare__read_cut(r, t->from, r->end);
    } else if (t->to[-1] == '?') {
        bare__read_wrong(r, "leave out %s: it's a remark of bare tree and isn't checked", what);
        bare__read_cut(r, t->from, t->to);
    } else if (digit(*t->from) || *t->from == '-' || *t->from == '(') {
        const char *to = bare__number_end(t, r->end);
        if (to == t->to && *t->from != '(') return bare__read_wrong(r, "%s is one number too many here", what);
        return bare__read_wrong(r, "leave out %s: it isn't checked here", bare__shown(what, t->from, to));
    } else if (bare__is_word(t, "and") || bare__is_word(t, "then")) {
        bare__read_wrong(r, "one command per line: start a new one at \"%s\"", what);
    } else if (bare__role_of(t) >= 0) {   /* no guess: which one is in the other? */
        r->example = "click button \"Delete\" in list-item \"Milk\"";
        bare__read_wrong(r, "%s is a second element. What it is in goes after in", what);
    } else if (bare__want_of(t) && kind != BARE_CMD_EXPECT) {
        bare__read_wrong(r, "only expect takes a state, so leave out %s", what);
    } else {
        bare__read_wrong(r, "%s is one word too many here", what);
        if (!bare__is_word(t, "to") && (h = hint_here(r, bare__after_hints, &len)) != NULL) repair_hint(r, h, len);
    }
    return false;
}

static bool done(BareRead *r, BareCommandKind kind) { return r->tok.kind == BARE_TOK_END || bare__leftover(r, kind); }

/* A name without quotes: from this word to the next one that means something. numbers: those do too. */
static const char *unquoted_end(const BareRead *r, BareCommandKind kind, bool numbers) {
    static const char *const next[] = { "in", "to", "by", "is", "should", "inside" };
    BareRead ahead = *r;
    const char *to = r->tok.to;
    while (bare__read_next(&ahead) && ahead.tok.kind == BARE_TOK_WORD) {
        const BareToken *t = &ahead.tok;
        size_t len;
        bool stop = bare__want_of(t) || (numbers && digit(*t->from));
        for (size_t i = 0; i < sizeof next / sizeof next[0]; i++) stop = stop || bare__is_word(t, next[i]);
        if (kind == BARE_CMD_EXPECT)   /* Save not visible: no part of what is checked may end up in the name */
            stop = stop || bare__negates(t->from, t->to) || hint_here(&ahead, bare__state_hints, &len) ||
                   bare__state_near(t->from, (size_t)(t->to - t->from));
        if (stop) break;
        to = t->to;
    }
    return to;
}

/* "Save" button, or Save button: the role is behind the name [from, to), and nothing is behind the role that belongs to it. */
static bool role_behind(BareRead *r, BareCommandKind kind, const char *from, const char *to) {
    BareRead ahead = *r;
    char before[24];
    if (r->tok.kind == BARE_TOK_WORD) {   /* up to the first role */
        bool ok;
        while ((ok = bare__read_next(&ahead)) && ahead.tok.kind == BARE_TOK_WORD && bare__role_of(&ahead.tok) < 0) {}
        if (!ok) return false;
        to = bare__trim(from, ahead.tok.from);
    } else if (!bare__read_next(&ahead)) {
        return false;
    }
    const BareToken role = ahead.tok;
    if (bare__role_of(&role) < 0) return false;
    if (bare__read_next(&ahead) && (ahead.tok.kind == BARE_TOK_STRING || ahead.tok.kind == BARE_TOK_ID)) return false;
    snprintf(before, sizeof before, "%.*s ", (int)(role.to - role.from), role.from);
    int had = r->repairs;
    const char *number = from;
    while (number < to && digit(*number)) number++;
    if (r->tok.kind == BARE_TOK_WORD && number == to && kind == BARE_CMD_EXPECT) {   /* 3 list-item */
        char text[sizeof r->repair[0].text];
        if (to - from < 10) {
            snprintf(text, sizeof text, "%scount %.*s", before, (int)(to - from), from);
            bare__read_repair(r, from, to, text);
        }
    } else if (r->tok.kind == BARE_TOK_WORD) {
        bare__read_quote(r, before, from, to);
    } else {
        char text[sizeof r->repair[0].text];
        int n = snprintf(text, sizeof text, "%s%.*s", before, to - from < 150 ? (int)(to - from) : 150, from);
        if (n > 0 && to - from < 150) bare__read_repair(r, from, to, text);
    }
    if (r->repairs > had) r->repair[had].to = role.to;
    return true;
}

/* What an element without a role may be, the likeliest first. */
static void guess_roles(const char *before[2], BareCommandKind kind) {
    before[0] = kind == BARE_CMD_EXPECT ? "text " : kind == BARE_CMD_TYPE ? "edit " : "button ";
    before[1] = kind == BARE_CMD_EXPECT ? "button " : kind == BARE_CMD_TYPE ? NULL : "text ";
}

static bool no_role(BareRead *r, BareCommandKind kind) {
    const char *roles[2];
    char what[BARE_SHOWN];
    guess_roles(roles, kind);
    bare__read_wrong(r, "%s needs its role before it", bare__shown(what, r->tok.from, r->tok.to));
    if (role_behind(r, kind, r->tok.from, r->tok.to)) return false;
    for (int i = 0; i < 2 && roles[i]; i++) bare__read_repair(r, r->tok.from, r->tok.from, roles[i]);
    return false;
}

static bool unknown_role(BareRead *r, BareCommandKind kind) {
    const BareToken t = r->tok;
    size_t n = (size_t)(t.to - t.from), len = 0;
    char what[BARE_SHOWN];
    bare__shown(what, t.from, t.to);
    BareRead ahead = *r;
    bool more = bare__read_next(&ahead) && (ahead.tok.kind == BARE_TOK_STRING || ahead.tok.kind == BARE_TOK_ID);
    const BareHint *h = hint_here(r, bare__role_hints, &len);
    const char *near = more ? bare__role_near(t.from, n) : NULL, *roles[2];
    guess_roles(roles, kind);
    if (h) {
        bare__read_wrong(r, "unknown role \"%s\"", what);
        repair_hint(r, h, len);
    } else if (near) {
        bare__read_wrong(r, "unknown role \"%s\"", what);
        bare__read_repair(r, t.from, t.to, near);
    } else if (more) {
        bare__read_wrong(r, "unknown role \"%s\". Some roles: button, text, edit, checkbox, radio, slider, link, list-item, tab, "
                            "menu-item, dialog, box", what);
        for (int i = 0; i < 2 && roles[i]; i++) {
            char role[16];
            snprintf(role, sizeof role, "%.*s", (int)strlen(roles[i]) - 1, roles[i]);
            bare__read_repair(r, t.from, t.to, role);
        }
    } else {
        const char *to = unquoted_end(r, kind, kind == BARE_CMD_SCROLL_BY);
        bare__read_wrong(r, "%s isn't a role. An element is a role and its name in quotes, or its #id",
                         bare__shown(what, t.from, to));
        if (role_behind(r, kind, t.from, to)) return false;
        for (int i = 0; i < 2 && roles[i]; i++) bare__read_quote(r, roles[i], t.from, to);
    }
    return false;
}

static bool read_name(BareRead *r, BareTarget *t) {
    long n = bare__read_text(r, &r->tok, t->name, sizeof t->name);
    if (n < 0) return false;
    if (n > BARE_SEEN_TEXT)
        return bare__read_wrong(r, "this name has %ld bytes, and a name can have %d. Use the element's #id", n, BARE_SEEN_TEXT);
    t->has_name = true;
    return bare__read_next(r);
}

/* "room[1]" is the ID "room" and the index 1, as BARE_IDI makes it; the search tries the whole text too (target.c). Only an index
 * as it's printed: row[01] is just a text. */
static bool read_id(BareRead *r, BareTarget *t) {
    char text[BARE__ID_BYTES + 16];
    long n = bare__read_text(r, &r->tok, text, sizeof text);
    if (n < 0) return false;
    if (!n) return bare__read_wrong(r, "an ID can't be empty");
    if (n < (long)sizeof text && text[n - 1] == ']') {
        long open = n - 2;
        while (open >= 0 && digit(text[open])) open--;
        uint64_t index = 0;
        int digits = (int)(n - 2 - open);
        if (open >= 0 && text[open] == '[' && digits > 0 && digits <= 10 && (digits == 1 || text[open + 1] != '0')) {
            for (long i = open + 1; i < n - 1; i++) index = index * 10 + (uint64_t)(text[i] - '0');
            if (index <= UINT32_MAX) {
                t->has_index = true;
                t->index = (uint32_t)index;
                n = open;
            }
        }
    }
    if (n >= BARE__ID_BYTES) return bare__read_wrong(r, "this ID is too long: it can have %d bytes", BARE__ID_BYTES - 1);
    memcpy(t->id, text, (size_t)n);
    return bare__read_next(r);
}

/* dialog # settings gone: that would check any dialog, and not that it's gone. The comment is still there after the command. */
static bool hidden_id(BareRead *r) {
    const char *from = r->end;
    while (*from != '#') from++;
    for (from++; from < r->line_end && (*from == ' ' || *from == '\t');) from++;
    const char *to = from;
    while (to < r->line_end && *to != ' ' && *to != '\t') to++;
    char what[BARE_SHOWN];
    return bare__read_wrong(r, "a comment starts where an element isn't complete. In a target, an ID is written without a space: #%s",
                            to > from ? bare__shown(what, from, to) : "save");
}

/* A role, name and ID, in the order that bare tree has them. */
static bool read_element(BareRead *r, BareTarget *t, BareCommandKind kind) {
    char what[BARE_SHOWN];
    bool has_id = false, has_role = false;
    memset(t, 0, sizeof *t);
    if (r->tok.kind == BARE_TOK_END) return r->comment ? hidden_id(r) : bare__read_wrong(r, "an element is missing at the end");
    if (r->tok.kind == BARE_TOK_STRING) return no_role(r, kind);
    if (r->tok.kind == BARE_TOK_WORD) {
        int role = bare__role_of(&r->tok);
        if (role < 0) return unknown_role(r, kind);
        t->role = (BareRole)role;
        t->any_box = !role;
        has_role = true;
        if (!bare__read_next(r)) return false;
    }
    for (;;) {
        if (r->tok.kind == BARE_TOK_STRING && !t->has_name) {
            if (!read_name(r, t)) return false;
        } else if (r->tok.kind == BARE_TOK_ID && !has_id) {
            has_id = true;
            if (!read_id(r, t)) return false;
        } else {
            break;
        }
    }
    if (has_role && !t->has_name && !has_id && r->tok.kind == BARE_TOK_END && r->comment) return hidden_id(r);
    /* button Save */
    char c = r->tok.kind == BARE_TOK_WORD ? *r->tok.from : 0;
    if (!c || !has_role || t->has_name || has_id || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (unsigned char)c >= 0x80))
        return true;
    size_t n = (size_t)(r->tok.to - r->tok.from), len;
    static const char *const next[] = { "in", "to", "by", "is", "and", "then" };
    for (size_t i = 0; i < sizeof next / sizeof next[0]; i++) if (bare__is_word(&r->tok, next[i])) return true;
    if (bare__want_of(&r->tok) || bare__role_of(&r->tok) >= 0 || r->tok.to[-1] == '?' || hint_here(r, bare__after_hints, &len)) return true;
    if (kind == BARE_CMD_EXPECT && (bare__state_near(r->tok.from, n) || hint_here(r, bare__state_hints, &len))) return true;
    if (kind == BARE_CMD_SCROLL_BY && (bare__is_word(&r->tok, "down") || bare__is_word(&r->tok, "up"))) return true;
    bool numbers = kind == BARE_CMD_SCROLL_BY || t->role == BARE_ROLE_SLIDER || t->role == BARE_ROLE_PROGRESS;
    const char *from = r->tok.from, *to = unquoted_end(r, kind, numbers);
    bare__read_wrong(r, "a name goes in quotes: \"%s\"", bare__shown(what, from, to));
    bare__read_quote(r, "", from, to);
    return false;
}

bool bare__read_target(BareRead *r, BareTarget *t, BareCommandKind kind) {
    if (!read_element(r, t, kind)) return false;
    for (int n = 0; bare__is_word(&r->tok, "in"); n++) {
        if (n == BARE_SCRIPT_IN) return bare__read_wrong(r, "at most %d times in: leave out the outer ones", BARE_SCRIPT_IN);
        BareTarget *in = malloc(sizeof *in);
        if (!in) return no_memory(r);
        memset(in, 0, sizeof *in);
        t->in = in;   /* freed with the command, also after an error */
        t = in;
        if (!bare__read_next(r) || !read_element(r, t, kind)) return false;
    }
    return true;
}

/* [-]digits[.digits]; no exponent, no other writing. Not strtof: it follows the locale. */
static bool number_from(const char *s, const char *end, bool whole, double *out) {
    bool minus = s < end && *s == '-';
    if (minus) s++;
    if (s == end || !digit(*s)) return false;
    double v = 0, part = 0, scale = 1;
    for (; s < end && digit(*s); s++) if (v < 1e15) v = v * 10 + (*s - '0');   /* past every limit already */
    if (s < end && *s == '.' && !whole) {
        if (++s == end) return false;
        for (; s < end && digit(*s); s++) if (scale < 1e9) { part = part * 10 + (*s - '0'); scale *= 10; }
    }
    v += part / scale;
    *out = minus && v > 0 ? -v : v;
    return s == end;
}

static bool in_range(BareRead *r, const BareRange *g, const char *from, const char *to, float *out) {
    char what[BARE_SHOWN];
    double v = 0;
    bare__shown(what, from, to);
    if (!number_from(from, to, g->whole, &v))
        return bare__read_wrong(r, "%s takes %s, not \"%s\"", g->what, g->takes, what);
    if (v < g->min || v > g->max) return bare__read_wrong(r, "%s takes %d to %d, not %s", g->what, g->min, g->max, what);
    *out = (float)v;
    return true;
}

bool bare__read_number(BareRead *r, const BareRange *g, float *out) {
    const BareToken *t = &r->tok;
    if (t->kind == BARE_TOK_END) return bare__read_wrong(r, "%s needs a number", g->what);
    if (t->kind == BARE_TOK_STRING) {
        char inner[32];
        bare__read_wrong(r, "%s takes a number without quotes", g->what);
        if (t->in_to - t->in < (long)sizeof inner) {
            snprintf(inner, sizeof inner, "%.*s", (int)(t->in_to - t->in), t->in);
            bare__read_repair(r, t->from, t->to, inner);
        }
        return false;
    }
    return in_range(r, g, t->from, t->to, out) && bare__read_next(r);
}

/* ---- commands ----------------------------------------------------------------- */

bool bare__read_string(BareRead *r, BareCommand *c, const char *word, BareTextUse use) {
    char what[BARE_SHOWN];
    if (r->tok.kind != BARE_TOK_STRING) {
        if (r->tok.kind == BARE_TOK_END) return bare__read_wrong(r, "%s needs a text in quotes", word);
        const char *from = r->tok.from, *to = r->tok.kind == BARE_TOK_WORD ? unquoted_end(r, c->kind, false) : r->tok.to;
        bare__read_wrong(r, "%s needs a text in quotes, not %s", word, bare__shown(what, from, to));
        if (r->tok.kind == BARE_TOK_WORD && bare__role_of(&r->tok) < 0) bare__read_quote(r, "", from, to);
        return false;
    }
    size_t size = (size_t)(r->tok.in_to - r->tok.in) + 1;
    char *text = malloc(size);
    if (!text) return no_memory(r);
    c->text = text;
    long n = bare__read_text(r, &r->tok, text, size);
    if (n < 0) return false;
    uint32_t u;
    int k;
    for (const char *s = text, *end = text + n; use != BARE_TEXT_ANY && s < end; s += k)   /* only a name on the screen can be broken */
        if (!(k = bare__utf8_read(s, end, &u))) return bare__read_wrong(r, "the \\x bytes in this text aren't UTF-8");
    if (use == BARE_TEXT_TITLE && !n) return bare__read_wrong(r, "%s needs a title, and this one is empty", word);
    if (use == BARE_TEXT_PATH) {
        if (!n) return bare__read_wrong(r, "%s needs a path, and this one is empty", word);
        for (const char *s = text; *s; s++) {
            if ((unsigned char)*s >= 0x20 && *s != 0x7F) continue;
            return bare__read_wrong(r, "\\n and \\t are a line break and a tab, which no path has. Write a path with / or with "
                                       "\\\\");
        }
    }
    return bare__read_next(r);
}

/* "ctrl+shift+s" */
static bool read_chord(BareRead *r, BareCommand *c) {
    const BareToken t = r->tok;
    char what[BARE_SHOWN], near[64];
    if (t.kind == BARE_TOK_END) return bare__read_wrong(r, "key needs a key");
    if (t.kind != BARE_TOK_WORD) {
        bare__read_wrong(r, "key takes the name of a key without quotes, not %s", bare__shown(what, t.from, t.to));
        if (t.kind == BARE_TOK_STRING && t.in_to - t.in < BARE_SHOWN) {
            snprintf(what, sizeof what, "%.*s", (int)(t.in_to - t.in), t.in);
            bare__read_repair(r, t.from, t.to, what);
        }
        return false;
    }
    for (const char *s = t.from;;) {
        const char *plus = s < t.to ? memchr(s + 1, '+', (size_t)(t.to - s - 1)) : NULL, *to = plus ? plus : t.to;
        size_t n = (size_t)(to - s), len = 0;
        int mod = bare__mod_from(s, n);
        const BareHint *h = bare__hint(bare__key_hints, s, to, &len);
        bare__shown(what, s, to);
        if (!n || (mod && !plus)) return bare__read_wrong(r, "a key is missing after %s. There are no spaces around +",
                                                          bare__shown(what, t.from, t.to));
        if (mod && (c->mods & mod)) return bare__read_wrong(r, "%s is there twice", what);
        if (!mod && !plus && (c->key = bare__key_from(s, n)) != 0) return bare__read_next(r);
        if (!mod) {
            bool can_be = plus && bare__key_from(s, n);
            if (can_be) return bare__read_wrong(r, "%s can't be held down with another key: only ctrl, shift, alt, super and shortcut "
                                                   "can", what);
            if (h) near[0] = 0;
            else bare__keys_near(s, n, near, sizeof near);
            if (h) bare__read_wrong(r, "unknown key \"%s\"", what);
            else bare__read_wrong(r, "unknown key \"%s\". %s%s", what, near[0] ? "Near: " : "", near[0] ? near :
                                  "Keys: a to z, 0 to 9, f1 to f12, enter, esc, tab, space, backspace, delete, home, end, pageup, "
                                  "pagedown, up, down, left, right, minus, equals, comma, period, slash");
            if (h) bare__read_repair(r, s, to, h->right);
            else if (n == 1 && *s == '+') bare__read_repair(r, s, to, "equals");   /* they are one key */
            return false;
        }
        c->mods |= mod;
        s = plus + 1;
    }
}

static bool read_scroll(BareRead *r, BareCommand *c) {
    static const BareRange by = { "scroll", "a number of pixels", -PIXELS, PIXELS, false };
    static const BareRange to = { "scroll to", "a whole number", 0, ITEMS, true };
    const BareToken *t = &r->tok;
    if (t->kind == BARE_TOK_WORD && (digit(*t->from) || *t->from == '-' || bare__is_word(t, "down") || bare__is_word(t, "up")))
        return bare__read_wrong(r, "scroll needs the element to scroll first");
    if (!bare__read_target(r, &c->target, c->kind)) return false;
    if (bare__is_word(t, "to")) {
        c->kind = BARE_CMD_SCROLL_TO;
        return bare__read_next(r) && bare__read_number(r, &to, &c->x);
    }
    if (bare__is_word(t, "by") || bare__is_word(t, "down") || bare__is_word(t, "up")) {
        bare__read_wrong(r, "scroll takes only the pixels: more than 0 is down, less is up");
        if (!bare__is_word(t, "up")) bare__read_cut(r, t->from, t->to);
        else if (t->to + 1 < r->end) bare__read_repair(r, t->from, t->to + 1, "-");
        return false;
    }
    if (t->kind != BARE_TOK_END && t->kind != BARE_TOK_WORD) return bare__leftover(r, c->kind);
    if (t->kind == BARE_TOK_WORD && !digit(*t->from) && *t->from != '-') return bare__leftover(r, c->kind);
    if (!bare__read_number(r, &by, &c->y)) return false;
    return c->y != 0 || bare__read_wrong(r, "scroll by 0 does nothing");
}

static bool read_drag(BareRead *r, BareCommand *c) {
    static const BareRange by = { "drag by", "numbers of pixels", -PIXELS, PIXELS, false };
    if (!bare__read_target(r, &c->target, c->kind)) return false;
    if (bare__is_word(&r->tok, "to")) {
        if (!bare__read_next(r)) return false;
        if (bare__is_word(&r->tok, "by") || (r->tok.kind == BARE_TOK_WORD && (digit(*r->tok.from) || *r->tok.from == '-'))) {
            r->example = "drag #card by 40 0";
            return bare__read_wrong(r, "drag takes an element after to, and two numbers after by");
        }
        return bare__read_target(r, &c->to, c->kind);
    }
    if (bare__is_word(&r->tok, "by")) {
        c->kind = BARE_CMD_DRAG_BY;
        if (!bare__read_next(r) || !bare__read_number(r, &by, &c->x) || !bare__read_number(r, &by, &c->y)) return false;
        return c->x != 0 || c->y != 0 || bare__read_wrong(r, "drag by 0 0 does nothing");
    }
    if (r->tok.kind != BARE_TOK_END) return bare__leftover(r, c->kind);
    return bare__read_wrong(r, "drag needs to and an element, or by and two numbers");
}

static bool read_size(BareRead *r, BareCommand *c) {
    static const BareRange side = { "resize", "whole numbers", 1, 16384, true };
    const BareToken t = r->tok;
    const char *x = t.from;
    while (x < t.to && *x != 'x' && *x != 'X') x++;
    if (t.kind != BARE_TOK_WORD || x == t.to) {
        bare__read_wrong(r, "resize needs a width, an x and a height, without spaces");
        BareRead ahead = *r;
        if (bare__read_next(&ahead) && ahead.tok.kind == BARE_TOK_WORD) bare__read_repair(r, t.to, ahead.tok.from, "x");
        return false;
    }
    return in_range(r, &side, t.from, x, &c->x) && in_range(r, &side, x + 1, t.to, &c->y) && bare__read_next(r);
}

static bool unknown_command(BareRead *r) {
    const BareToken t = r->tok;
    size_t n = (size_t)(t.to - t.from), len = 0;
    char what[BARE_SHOWN];
    bare__shown(what, t.from, t.to);
    r->example = bare__commands[0].example;
    if (t.kind != BARE_TOK_WORD || bare__role_of(&t) >= 0) {
        bare__read_wrong(r, t.kind == BARE_TOK_ID ? "a line starts with a command, not %s. A comment has a space after the #"
                                                  : "a line starts with a command, not %s", what);
        bare__read_repair(r, t.from, t.from, "click ");
        bare__read_repair(r, t.from, t.from, "expect ");
        return false;
    }
    if (n > 1 && t.from[0] == '/' && t.from[1] == '/')
        return bare__read_wrong(r, "a comment starts with # and a space, not with //");
    const BareHint *h = hint_here(r, bare__command_hints, &len);
    if (h) {
        bare__read_wrong(r, bare__is_word(&t, "press") ? "unknown command \"%s\". A key is written like key ctrl+s" :
                            h->right[0] ? "unknown command \"%s\"" : "leave out the \"%s\": a line starts with a command", what);
        BareRead ahead = *r;
        bool on = bare__read_next(&ahead), box = on && (bare__is_word(&ahead.tok, "checkbox") || bare__is_word(&ahead.tok, "radio"));
        BareHint only = *h;
        if (bare__is_word(&t, "check") && !box) only.other = NULL;
        BareCommand key = { 0 };
        if (bare__is_word(&t, "press") && on && ahead.tok.kind == BARE_TOK_WORD && read_chord(&ahead, &key)) only.other = NULL;
        repair_hint(r, &only, len);
        for (const BareWord *w = bare__commands; w->name; w++) if (!strcmp(w->name, h->right)) r->example = w->example;
        return false;
    }
    const char *near = bare__command_near(t.from, n);
    if (near) {
        bare__read_wrong(r, "unknown command \"%s\"", what);
        bare__read_repair(r, t.from, t.to, near);
        return false;
    }
    return bare__read_wrong(r, "unknown command \"%s\". Commands: click, double-click, right-click, hover, type, key, scroll, drag, "
                               "wait, resize, drop, answer-dialog, close, window, expect, shot, tree", what);
}

static bool says_cancel(const BareToken *t) {
    const char *s = t->kind == BARE_TOK_STRING ? t->in : t->from, *end = t->kind == BARE_TOK_STRING ? t->in_to : t->to;
    if (end - s != 6) return false;
    for (int i = 0; i < 6; i++) if ((s[i] | 32) != "cancel"[i]) return false;
    return true;
}

static bool read_command(BareRead *r, BareCommand *c) {
    static const BareRange wait = { "wait", "a number of seconds", 0, 3600, false };
    if (r->end - r->at >= 3 && !memcmp(r->at, "```", 3)) {
        r->example = NULL;
        return bare__read_wrong(r, "leave out the lines with ```: a script has only commands");
    }
    r->example = bare__commands[0].example;
    if (!bare__read_next(r)) return false;
    const BareWord *word = bare__commands;
    while (word->name && !bare__is_word(&r->tok, word->name)) word++;
    if (!word->name) return unknown_command(r);
    r->example = word->example;
    c->kind = word->kind;
    if (!bare__read_next(r)) return false;
    const BareToken *t = &r->tok;
    bool ok = true;
    switch (word->kind) {
    case BARE_CMD_CLICK: case BARE_CMD_DOUBLE: case BARE_CMD_RIGHT: case BARE_CMD_HOVER:
        c->has_target = true;
        ok = bare__read_target(r, &c->target, c->kind);
        break;
    case BARE_CMD_TYPE:
        ok = bare__read_string(r, c, word->name, BARE_TEXT_TYPED);
        if (ok && !c->text[0]) {
            r->example = "key shortcut+a, then key backspace";
            return bare__read_wrong(r, "type \"\" types nothing. To empty the field that has the focus, use two commands");
        }
        if (ok && bare__is_word(t, "in")) {
            c->has_target = true;
            ok = bare__read_next(r) && bare__read_target(r, &c->target, c->kind);
        } else if (ok && (t->kind == BARE_TOK_ID || bare__role_of(t) >= 0)) {
            ok = bare__read_wrong(r, "the element to type in goes after in");
            bare__read_repair(r, t->from, t->from, "in ");
        }
        break;
    case BARE_CMD_KEY: ok = read_chord(r, c); break;
    case BARE_CMD_SCROLL_BY: c->has_target = true; ok = read_scroll(r, c); break;
    case BARE_CMD_DRAG_TO: c->has_target = true; ok = read_drag(r, c); break;
    case BARE_CMD_WAIT:
        if (t->kind == BARE_TOK_WORD && !digit(*t->from) && *t->from != '-' && *t->from != '.') {
            r->example = "expect text \"Saved\"";
            return bare__read_wrong(r, "wait takes only seconds, such as wait 0.5. expect waits for something by itself");
        }
        ok = bare__read_number(r, &wait, &c->x);
        break;
    case BARE_CMD_RESIZE: ok = read_size(r, c); break;
    case BARE_CMD_DROP: ok = bare__read_string(r, c, word->name, BARE_TEXT_PATH); break;
    case BARE_CMD_ANSWER:
        if (!bare__is_word(t, "cancel") && says_cancel(t)) {
            bare__read_wrong(r, "cancel is written in lower case and without quotes");
            bare__read_repair(r, t->from, t->to, "cancel");
            return false;
        }
        ok = bare__is_word(t, "cancel") ? bare__read_next(r) : bare__read_string(r, c, word->name, BARE_TEXT_PATH);
        break;
    case BARE_CMD_WINDOW: ok = bare__read_string(r, c, word->name, BARE_TEXT_TITLE); break;
    case BARE_CMD_SHOT:
        ok = bare__read_string(r, c, word->name, BARE_TEXT_PATH);
        if (ok) {
            size_t n = strlen(c->text);
            if (n < 5 || (strcmp(c->text + n - 4, ".png") && strcmp(c->text + n - 4, ".PNG")))
                return bare__read_wrong(r, "shot saves a PNG file, so its name ends with .png");
        }
        break;
    case BARE_CMD_EXPECT: ok = bare__read_expect(r, c); break;
    default: break;   /* close, tree */
    }
    return ok && done(r, c->kind);
}

void bare__free_target(BareTarget *t) {
    for (BareTarget *in = t->in, *next; in; in = next) { next = in->in; free(in); }
    t->in = NULL;
}

void bare__free_command(BareCommand *c) {
    free((void *)c->source);
    free((void *)c->text);
    bare__free_target(&c->target);
    bare__free_target(&c->to);
}

bool bare__read_command(BareRead *r, BareCommand *c, const char *s, const char *end, const char *line_end) {
    memset(r, 0, sizeof *r);
    memset(c, 0, sizeof *c);
    r->begin = r->at = s;
    r->end = end;
    r->line_end = line_end;
    r->comment = line_end != NULL;
    if (read_command(r, c)) return true;
    bare__free_command(c);
    return false;
}
