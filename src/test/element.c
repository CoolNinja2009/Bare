/* element.c: reads an element: a role, a name and an ID, and what it's in. Most of it is about what people write instead. */
#include "read.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool digit(char c) { return c >= '0' && c <= '9'; }

const BareHint *bare__hint_here(const BareRead *r, const BareHint *list, size_t *len) {
    return r->tok.kind == BARE_TOK_WORD ? bare__hint(list, r->tok.from, r->end, len) : NULL;
}

void bare__repair_hint(BareRead *r, const BareHint *h, size_t len) {
    const char *from = r->tok.from;
    if (h->right[0]) bare__read_replace(r, from, from + len, h->right);
    else bare__read_cut(r, from, from + len);
    if (h->other) bare__read_replace(r, from, from + len, h->other);
}

void bare__free_target(BareTarget *t) {
    for (BareTarget *in = t->in, *next; in; in = next) { next = in->in; free(in); }
    t->in = NULL;
}

const char *bare__unquoted_end(const BareRead *r, BareCommandKind kind, bool numbers) {
    static const char *const next[] = { "in", "to", "by", "is", "should", "inside" };
    BareRead ahead = *r;
    const char *to = r->tok.to;
    while (bare__read_next(&ahead) && ahead.tok.kind == BARE_TOK_WORD) {
        const BareToken *t = &ahead.tok;
        size_t len;
        bool stop = bare__want_of(t) || strchr("[(!", *t->from) || bare__printed(t->from, r->end) || (numbers && digit(*t->from));
        for (size_t i = 0; i < sizeof next / sizeof next[0]; i++) stop = stop || bare__is_word(t, next[i]);
        if (kind == BARE_CMD_EXPECT)   /* Save not visible: no part of what is checked may end up in the name */
            stop = stop || bare__negates(t->from, t->to) || bare__hint_here(&ahead, bare__state_hints, &len) ||
                   bare__state_near(t->from, (size_t)(t->to - t->from));
        if (stop) break;
        to = t->to;
    }
    return to;
}

/* A name without quotes, from the token of r on, gets them. Not when it starts with a word that has a meaning. */
static void quote_name(BareRead *r, BareCommandKind kind, const char *before, const char *from, const char *to) {
    if (bare__ordinary(r->tok.from, r->tok.to) && !(kind == BARE_CMD_EXPECT && bare__must_be_gone(r))) bare__read_quote(r, before, from, to);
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
        if (to - from < 10 && !bare__is_word(&r->before, "in")) {   /* in 0 list: count would be of the first element, not of this one */
            snprintf(text, sizeof text, "%scount %.*s", before, (int)(to - from), from);
            bare__read_repair(r, from, to, text);
        }
    } else if (r->tok.kind == BARE_TOK_WORD) {
        quote_name(r, kind, before, from, to);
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
    if (kind == BARE_CMD_EXPECT && bare__must_be_gone(r)) return false;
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
    const BareHint *h = bare__hint_here(r, bare__role_hints, &len);
    const char *near = more ? bare__role_near(t.from, n) : NULL, *roles[2];
    for (const BareWord *w = bare__commands; w->name; w++) if (bare__is_word(&t, w->name)) near = NULL;   /* click isn't a wrong link */
    guess_roles(roles, kind);
    if (h) {
        bare__read_wrong(r, "unknown role \"%s\"", what);
        bare__repair_hint(r, h, len);
    } else if (near) {
        bare__read_wrong(r, "unknown role \"%s\"", what);
        bare__read_replace(r, t.from, t.to, near);
    } else if (more) {
        bare__read_wrong(r, "unknown role \"%s\". Some roles: button, text, edit, checkbox, radio, slider, link, list-item, tab, "
                            "menu-item, dialog, box", what);
    } else {
        const char *to = bare__unquoted_end(r, kind, kind == BARE_CMD_SCROLL_BY);
        bare__read_wrong(r, "%s isn't a role. An element is a role and its name in quotes, or its #id",
                         bare__shown(what, t.from, to));
        if (role_behind(r, kind, t.from, to)) return false;
        for (int i = 0; i < 2 && roles[i]; i++) quote_name(r, kind, roles[i], t.from, to);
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
    const char *hash = r->end;
    while (*hash != '#') hash++;
    const char *from = hash + 1;
    while (from < r->line_end && (*from == ' ' || *from == '\t')) from++;
    const char *to = from;
    while (to < r->line_end && *to != ' ' && *to != '\t') to++;
    char what[BARE_SHOWN], id[BARE_SHOWN];
    return bare__read_wrong(r, "\"%s\" comes where the element could go on. If it starts with an ID, leave out the space: #%s. If it's a "
                               "comment, put it on a line of its own", bare__shown(what, hash, r->line_end),
                            to > from ? bare__shown(id, from, to) : "save");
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
    if (bare__want_of(&r->tok) || bare__role_of(&r->tok) >= 0 || r->tok.to[-1] == '?' || bare__hint_here(r, bare__after_hints, &len)) return true;
    if (kind == BARE_CMD_EXPECT && (bare__state_near(r->tok.from, n) || bare__hint_here(r, bare__state_hints, &len))) return true;
    if (kind == BARE_CMD_SCROLL_BY && (bare__is_word(&r->tok, "down") || bare__is_word(&r->tok, "up"))) return true;
    bool numbers = kind == BARE_CMD_SCROLL_BY || t->role == BARE_ROLE_SLIDER || t->role == BARE_ROLE_PROGRESS;
    const char *from = r->tok.from, *to = bare__unquoted_end(r, kind, numbers);
    bare__read_wrong(r, "a name goes in quotes: \"%s\"", bare__shown(what, from, to));
    quote_name(r, kind, "", from, to);
    return false;
}

bool bare__read_target(BareRead *r, BareTarget *t, BareCommandKind kind) {
    if (!read_element(r, t, kind)) return false;
    for (int n = 0; bare__is_word(&r->tok, "in"); n++) {
        if (n == BARE_SCRIPT_IN) return bare__read_wrong(r, "at most %d times in: leave out the outer ones", BARE_SCRIPT_IN);
        BareTarget *in = malloc(sizeof *in);
        if (!in) return bare__read_wrong(r, "out of memory");
        memset(in, 0, sizeof *in);
        t->in = in;   /* freed with the command, also after an error */
        t = in;
        if (!bare__read_next(r) || !read_element(r, t, kind)) return false;
    }
    return true;
}
