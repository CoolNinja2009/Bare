/* command.c: reads one command: the grammar of the language, and which mistake is which. element.c has that
 * of an element, expect.c that of expect. */
#include "read.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIXELS 1000000      /* the most that something is scrolled or dragged by */
#define ITEMS  16777216     /* a float holds every whole number up to here */

static bool digit(char c) { return c >= '0' && c <= '9'; }

static bool no_memory(BareRead *r) { return bare__read_wrong(r, "out of memory"); }

/* ---- parts of a command ------------------------------------------------------ */

/* #todo [3] */
static bool index_apart(const BareRead *r) {
    const BareToken *t = &r->tok, *id = &r->before;
    if (t->kind != BARE_TOK_WORD || id->kind != BARE_TOK_ID || id->quoted || id->to[-1] == ']') return false;
    if (t->to - t->from < 3 || *t->from != '[' || t->to[-1] != ']') return false;
    for (const char *c = t->from + 1; c < t->to - 1; c++) if (!digit(*c)) return false;
    return true;
}

bool bare__leftover(BareRead *r, BareCommandKind kind) {
    const BareToken *t = &r->tok;
    char what[BARE_SHOWN];
    bare__shown(what, t->from, t->to);
    size_t len = 0;
    const BareHint *h;
    const char *printed = t->kind == BARE_TOK_WORD ? bare__printed(t->from, r->end) : NULL;
    if (t->kind == BARE_TOK_ID) {
        /* no guess: as a comment it might hide a second check */
        bare__read_wrong(r, "%s is one too many here. A comment needs a space after the #, and a second element needs a line of its own", what);
    } else if (t->kind == BARE_TOK_STRING) {
        bare__read_wrong(r, "%s is one text too many here", what);
    } else if (index_apart(r)) {
        bare__read_wrong(r, "an index is a part of the ID: there is no space before %s", what);
        bare__read_replace(r, r->before.from, t->to, "");
        BareRepair *f = &r->repair[0];
        if (t->to - r->before.from < (long)sizeof f->text) snprintf(f->text, sizeof f->text, "%.*s%.*s",
            (int)(r->before.to - r->before.from), r->before.from, (int)(t->to - t->from), t->from);
        else r->repairs = 0;
    } else if (printed) {
        bare__read_wrong(r, *t->from == '[' ? "leave out %s: a place isn't checked" : *t->from == '(' ? "leave out %s: it isn't checked here" :
                            "leave out %s: it's a remark of bare tree and isn't checked", bare__shown(what, t->from, printed));
        bare__read_cut(r, t->from, printed);
    } else if (bare__is_word(t, "disabled?")) {   /* no repair: it may have been meant as a check */
        bare__read_wrong(r, "leave out %s: it's a remark of bare tree and isn't checked", what);
    } else if (bare__is_number(t)) {
        const char *range = t->to;
        while (range < r->end && *range == ' ') range++;
        range = range < r->end && *range == '(' ? bare__printed(range, r->end) : NULL;
        if (!range) return bare__read_wrong(r, "%s is one number too many here", what);
        return bare__read_wrong(r, "leave out %s: it isn't checked here", bare__shown(what, t->from, range));
    } else if (bare__is_word(t, "and") || bare__is_word(t, "then")) {
        bare__read_wrong(r, "one command per line: start a new one at \"%s\"", what);
    } else if (bare__role_of(t) >= 0) {   /* no guess: which one is in the other? */
        r->example = "click button \"Delete\" in list-item \"Milk\"";
        bare__read_wrong(r, "%s is a second element. What it is in goes after in", what);
    } else if (bare__want_of(t) && kind != BARE_CMD_EXPECT) {
        bare__read_wrong(r, "only expect takes a state, so leave out %s", what);
    } else {
        bare__read_wrong(r, "%s is one word too many here", what);
        if (!bare__is_word(t, "to") && (h = bare__hint_here(r, bare__after_hints, &len)) != NULL) bare__repair_hint(r, h, len);
    }
    return false;
}

static bool done(BareRead *r, BareCommandKind kind) { return r->tok.kind == BARE_TOK_END || bare__leftover(r, kind); }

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
        bare__read_wrong(r, "%s takes a number without quotes", g->what);
        bare__read_unquote(r, t);
        return false;
    }
    return in_range(r, g, t->from, t->to, out) && bare__read_next(r);
}

/* ---- commands ----------------------------------------------------------------- */

bool bare__read_string(BareRead *r, BareCommand *c, const char *word, BareTextUse use) {
    char what[BARE_SHOWN];
    if (r->tok.kind != BARE_TOK_STRING) {
        if (r->tok.kind == BARE_TOK_END) return bare__read_wrong(r, "%s needs a text in quotes", word);
        const char *from = r->tok.from, *to = r->tok.kind == BARE_TOK_WORD ? bare__unquoted_end(r, c->kind, false) : r->tok.to;
        bare__read_wrong(r, "%s needs a text in quotes, not %s", word, bare__shown(what, from, to));
        if (bare__is_number(&r->tok) && use == BARE_TEXT_ANY) {   /* value 40 */
            bare__read_quote(r, "", from, r->tok.to);
            if (r->repairs) r->repair[0].means_to = r->tok.to;
        } else if (bare__ordinary(from, r->tok.to)) {
            bare__read_quote(r, "", from, to);
        }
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
        if (t.kind == BARE_TOK_STRING) bare__read_unquote(r, &t);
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
            if (h) bare__read_replace(r, s, to, h->right);
            else if (n == 1 && *s == '+') bare__read_replace(r, s, to, "equals");   /* they are one key */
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
        const BareToken way = *t;
        if (!bare__read_next(r) || !bare__is_number(t) || *t->from == '-') return false;
        bare__read_replace(r, way.from, t->from, bare__is_word(&way, "up") ? "-" : "");
        if (bare__is_word(&way, "up")) r->repair[0].means_to = t->to;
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
        if (bare__is_number(&t) && bare__read_next(&ahead) && bare__is_number(&ahead.tok)) {
            bare__read_repair(r, t.to, ahead.tok.from, "x");
            r->repair[0].means = t.from;
            r->repair[0].means_to = ahead.tok.to;
        }
        return false;
    }
    return in_range(r, &side, t.from, x, &c->x) && in_range(r, &side, x + 1, t.to, &c->y) && bare__read_next(r);
}

/* check checkbox "x": does it tick it, or see that it's ticked? An expect without a state would pass either way. true: s has a checkbox or
 * radio, or an ID that may be one, and no state. By its words only: the line may have other mistakes. */
static bool only_ticks(const char *s, const char *end) {
    const char *box = NULL, *id = NULL;
    bool quoted = false, other = false;
    for (const char *c = s, *to; c < end && !box; c = to) {
        for (to = c; to < end && *to != ' ' && *to != '\t' && *to != '"'; to++) {}
        const BareToken t = { BARE_TOK_WORD, c, to, NULL, NULL, false };
        if (to == c) {
            quoted = quoted != (*to++ == '"');
        } else if (!quoted && *c == '#') {
            id = c;
        } else if (!quoted) {
            if (bare__is_word(&t, "in")) break;
            size_t len;
            const BareHint *h = bare__hint(bare__role_hints, c, end, &len);
            int role = bare__role_of(&t);
            const char *name = role >= 0 ? bare__roles[role] : h ? h->right : bare__role_near(c, (size_t)(to - c));
            if (name && (!strcmp(name, "checkbox") || !strcmp(name, "radio"))) box = c;
            other = other || (name && name[0]);
        }
    }
    if (!box && !(id && !other)) return false;
    const char *state = bare__find_state(s, end);
    size_t len;
    if (box && state && state < box && !bare__hint(bare__state_hints, state, end, &len)) {
        BareToken t = { BARE_TOK_WORD, state, state, NULL, NULL, false };
        while (t.to < box && *t.to != ' ' && *t.to != '\t') t.to++;
        if (!bare__want_of(&t) && !bare__negates(t.from, t.to)) state = bare__find_state(box, end);   /* a name like one */
    }
    return !state;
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
    const BareHint *h = bare__hint_here(r, bare__command_hints, &len);
    if (h) {
        bare__read_wrong(r, bare__is_word(&t, "press") ? "unknown command \"%s\". A key is written like key ctrl+s" :
                            h->right[0] ? "unknown command \"%s\"" : "leave out the \"%s\": a line starts with a command", what);
        BareRead ahead = *r;
        bool on = bare__read_next(&ahead);
        if (!strcmp(h->wrong, "check") && only_ticks(t.to, r->end)) {
            char text[sizeof r->repair[0].text];
            bare__read_replace(r, t.from, t.to, "click");
            if (r->end - t.to > 150) return false;
            /* check on checkbox "x": that on goes with check. An expect loses no other on, which may be a state */
            const char *rest = on && bare__is_word(&ahead.tok, "on") ? ahead.tok.to : t.to;
            snprintf(text, sizeof text, "expect%.*s checked", (int)(r->end - rest), rest);
            bare__read_replace(r, t.from, r->end, text);
            if (r->repairs == 2) r->repair[1].means_to = rest;
            return false;
        }
        BareHint only = *h;
        BareCommand key = { 0 };
        if (bare__is_word(&t, "press") && on && ahead.tok.kind == BARE_TOK_WORD && read_chord(&ahead, &key)) only.other = NULL;
        bare__repair_hint(r, &only, len);
        if (!h->right[0]) r->repair[0].means_to = t.to;   /* - or *, the mark of a list */
        for (const BareWord *w = bare__commands; w->name; w++) if (!strcmp(w->name, h->right)) r->example = w->example;
        return false;
    }
    const char *near = bare__command_near(t.from, n);
    if (near) {
        bare__read_wrong(r, "unknown command \"%s\"", what);
        bare__read_replace(r, t.from, t.to, near);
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
            bare__read_replace(r, t->from, t->to, "cancel");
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
