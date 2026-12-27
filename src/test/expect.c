/* expect.c: reads an expect. Most of it is about wrong ones, where a repair must not lose a part of what is checked. */
#include "read.h"
#include <stdio.h>
#include <string.h>

/* The element as it was written. */
typedef struct Where { const char *from, *to; } Where;

static bool element(const BareToken *t) { return t->kind == BARE_TOK_ID || bare__role_of(t) >= 0; }
/* [from, to) becomes these pieces. Nothing when they're too long. means: the words that they say in another way. */
static void repair(BareRead *r, const char *from, const char *to, const Where *piece, int pieces, Where means) {
    char text[sizeof r->repair[0].text];
    size_t n = 0;
    for (int i = 0; i < pieces; i++) {
        size_t k = (size_t)(piece[i].to - piece[i].from);
        if (n + k >= sizeof text) return;
        memcpy(text + n, piece[i].from, k);
        n += k;
    }
    text[n] = 0;
    int had = r->repairs;
    bare__read_repair(r, from, to, text);
    if (r->repairs > had && means.from) r->repair[had].means = means.from, r->repair[had].means_to = means.to;
}
static const Where none = { NULL, NULL };
static Where words(const char *s) { return (Where){ s, s + strlen(s) }; }

/* The end of the element that starts at the token of r, NULL: it can't be read. */
static const char *element_end(BareRead r) {
    BareTarget t;
    memset(&t, 0, sizeof t);
    bool ok = bare__read_target(&r, &t, BARE_CMD_EXPECT);
    bare__free_target(&t);
    return ok ? bare__trim(r.begin, r.tok.from) : NULL;
}

/* A second check at the token of r, after what ends at `before`: another expect, of the same element unless it names one. want: the
 * state before it, which a second text has too. */
static bool second(BareRead *r, Where target, const char *before, BareWant want) {
    const BareToken *t = &r->tok;
    Where and = none;
    if (bare__is_word(t, "and")) {
        and = (Where){ t->from, t->to };
        if (!bare__read_next(r)) return false;
        if (t->kind == BARE_TOK_END) return bare__read_wrong(r, "something is missing after \"and\"");
    }
    bool text = t->kind == BARE_TOK_STRING;
    bare__read_wrong(r, text ? "one text per expect, so this takes two of them" : "one state per expect, so this takes two of them");
    if (element(t)) {
        /* #a and #b gone: both? Only one reading keeps the meaning when each has its state, or none has. */
        const Where to[] = { words("; expect ") };
        if ((bare__find_state(t->from, r->end) != NULL) == (before != target.to)) repair(r, before, t->from, to, 1, and);
    } else if (bare__says_visible(t->from, t->to)) {
        const Where to[] = { words("; expect "), target };
        repair(r, before, t->to, to, 2, and);
    } else if (!text) {
        const Where to[] = { words("; expect "), target, words(" ") };
        repair(r, before, t->from, to, 3, and);
    } else if (want == BARE_WANT_VALUE || want == BARE_WANT_CONTAINS) {
        const Where to[] = { words("; expect "), target, words(" "), words(bare__states[want]), words(" ") };
        repair(r, before, t->from, to, 5, and);
    }
    return false;
}

/* What belongs to the element is behind the state: before it. */
static bool move(BareRead *r, Where target, const char *before, const char *end) {
    char what[BARE_SHOWN];
    bare__read_wrong(r, "%s goes before the state", bare__shown(what, r->tok.from, end));
    const Where to[] = { words(" "), { r->tok.from, end }, { target.to, before } };
    repair(r, target.to, end, to, 3, none);
    return false;
}

/* has, have, with, to have */
static bool says_has(const BareHint *h) { return h && !h->right[0] && (h->wrong[0] == 'h' || h->wrong[0] == 'w' || !strcmp(h->wrong, "to have")); }

/* list "x" has list-item "y". False: it isn't that. */
static bool holds_element(BareRead *r, Where target) {
    size_t len = 0;
    const char *has = r->tok.from;
    if (bare__is_word(&r->tok, "contains")) len = 8;
    else if (!says_has(bare__hint_here(r, bare__state_hints, &len))) return false;
    BareRead ahead = *r;
    ahead.at = has + len;
    if (!bare__read_next(&ahead) || !element(&ahead.tok)) return false;
    bare__read_wrong(r, "an element in another one is checked by itself, with in");
    r->example = "expect list-item \"Milk\" in list \"Food\"";
    const char *end = element_end(ahead);
    if (!end) return true;
    const Where to[] = { { ahead.tok.from, end }, words(" in "), target };
    while (bare__read_next(&ahead) && ahead.tok.kind != BARE_TOK_END)   /* and list-item "z": in it too, or anywhere? */
        if (bare__is_word(&ahead.tok, "and")) return true;
    repair(r, target.from, end, to, 3, (Where){ has, has + len });
    return true;
}

/* expect gone button "Save". False: it doesn't start with a state. */
static bool state_first(BareRead *r) {
    const BareToken t = r->tok;
    size_t len = (size_t)(t.to - t.from);
    BareWant want = bare__want_of(&t);
    const BareHint *h = want ? NULL : bare__hint_here(r, bare__state_hints, &len);
    bool no = !want && !h && (bare__is_word(&t, "not") || bare__is_word(&t, "no"));
    if (!want && !h && !no) return false;
    char what[BARE_SHOWN];
    BareRead ahead = *r;
    ahead.at = t.from + len;
    Where state = { t.from, ahead.at }, means = h || no ? state : none;
    bool on = bare__read_next(&ahead);
    if (want >= BARE_WANT_VALUE && on && (ahead.tok.kind == BARE_TOK_STRING || bare__is_number(&ahead.tok))) {
        state.to = ahead.tok.to;                                       /* value "Ada" in edit "Name" */
        on = bare__read_next(&ahead);
        if (on && (bare__is_word(&ahead.tok, "in") || bare__is_word(&ahead.tok, "of") || bare__is_word(&ahead.tok, "for"))) {
            if (want == BARE_WANT_COUNT) return bare__read_wrong(r, "count goes after the element that is counted"), true;
            means = (Where){ ahead.tok.from, ahead.tok.to };
            on = bare__read_next(&ahead);
        }
    }
    /* count list "x" 1: the lists, or what is in the list? */
    if (want == BARE_WANT_COUNT && state.to == t.to && on && ahead.tok.kind != BARE_TOK_END)
        return bare__read_wrong(r, "count goes after the element that is counted, and its number after it"), true;
    if (h && !h->right[0]) {
        bare__read_wrong(r, "leave out \"%s\"", bare__shown(what, state.from, state.to));
        bare__read_cut(r, state.from, state.to);
        return true;
    }
    if (no) bare__read_wrong(r, "for something that isn't there, name it and add gone or absent");
    else bare__read_wrong(r, "a state goes after its element: %s", bare__shown(what, state.from, state.to));
    const char *from = ahead.tok.from;
    if ((on && ahead.tok.kind == BARE_TOK_END) || (no && !element(&ahead.tok))) return true;
    /* right behind the element. When that can't be read yet, at the end, but only if no other state is there */
    const char *at = on ? element_end(ahead) : NULL;
    bool other = bare__find_state(from, r->end) != NULL;
    if ((no || h || !at) && other) return true;
    if (no && at && at != r->end) return true;
    if (!at) at = r->end;
    for (int i = 0; i < 2; i++) {
        const char *right = no ? (i ? "absent" : "gone") : h ? (i ? h->other : h->right) : NULL;
        if (i && !right) break;
        const Where to[] = { { from, at }, words(" "), right ? words(right) : state };
        repair(r, t.from, at, to, 3, means);
    }
    return true;
}

static bool unknown_state(BareRead *r, Where target) {
    const BareToken t = r->tok;
    char what[BARE_SHOWN];
    size_t len = (size_t)(t.to - t.from);
    const char *near = bare__state_near(t.from, len);
    const BareHint *h = bare__hint_here(r, bare__state_hints, &len);
    const char *to = t.from + len;
    bare__shown(what, t.from, to);
    if (h && !h->right[0]) {
        bare__read_wrong(r, says_has(h) ? "\"%s\" isn't a state" : "leave out \"%s\"", what);
        BareRead ahead = *r;
        ahead.at = to;
        if (!bare__read_next(&ahead)) return false;
        const BareToken *next = &ahead.tok;
        if (says_has(h)) {                                             /* has value "Ada" */
            if (bare__want_of(next)) bare__read_replace(r, t.from, next->to, bare__states[bare__want_of(next)]);
            return false;
        }
        bool visible = bare__says_visible(t.from, to), and = bare__is_word(next, "and");
        if (!visible || (!and && !bare__find_state(next->from, r->end))) {
            bare__read_cut(r, t.from, to);
            return false;
        }
        const Where joins = and ? (Where){ next->from, next->to } : none;
        if ((and && !bare__read_next(&ahead)) || next->kind == BARE_TOK_END || (!and && element(next))) return false;
        const Where with[] = { words("; expect "), target, words(" ") };
        if (!element(next)) repair(r, target.to, next->from, with, 3, joins);
        else if (bare__find_state(next->from, r->end)) repair(r, target.to, next->from, with, 1, joins);
        return false;
    }
    bare__read_wrong(r, "unknown state \"%s\". States: gone, absent, checked, unchecked, selected, focused, enabled, disabled, "
                        "value \"text\", contains \"text\", count 3", what);
    BareRead ahead = *r;
    bool on = bare__read_next(&ahead);
    if (h) bare__repair_hint(r, h, len);
    else if (near && !(to[-1] == ',' && on && (element(&ahead.tok) || ahead.tok.kind == BARE_TOK_STRING)))   /* disabled, #b: another one */
        bare__read_replace(r, t.from, t.to, near);
    return false;
}

/* A text where a state should be. */
static bool text_for_state(BareRead *r) {
    const BareToken *t = &r->tok;
    char what[BARE_SHOWN];
    bare__shown(what, t->from, t->to);
    BareToken in = { BARE_TOK_WORD, t->in, t->in_to, NULL, NULL, false };
    BareWant want = bare__want_of(&in);
    if (want && want < BARE_WANT_VALUE) {
        bare__read_wrong(r, "a state has no quotes: %s", what);
        bare__read_unquote(r, t);
    } else {
        bare__read_wrong(r, "a text is checked with value or contains before it, not only with %s", what);
        bare__read_repair(r, t->from, t->from, "value ");
    }
    return false;
}

bool bare__read_expect(BareRead *r, BareCommand *c) {
    static const BareRange count = { "count", "a whole number", 0, 16777216, true };   /* a float holds all of them */
    const BareToken *t = &r->tok;
    if (bare__is_word(t, "exit")) {
        c->kind = BARE_CMD_EXPECT_EXIT;
        return bare__read_next(r);
    }
    if (t->kind == BARE_TOK_WORD && bare__role_of(t) < 0 && state_first(r)) return false;
    Where target = { t->from, NULL };
    c->has_target = true;
    if (!bare__read_target(r, &c->target, c->kind)) return false;
    target.to = bare__trim(target.from, t->from);
    if (bare__is_word(t, "is")) {
        const char *is = t->from;
        if (!bare__read_next(r)) return false;
        if (t->kind == BARE_TOK_END) {
            bare__read_wrong(r, "a state is missing after \"is\"");
            bare__read_cut(r, is, r->end);
            return false;
        }
    }
    if (t->kind == BARE_TOK_END) return true;
    if (t->kind == BARE_TOK_STRING) return text_for_state(r);
    if (t->kind == BARE_TOK_ID) return bare__leftover(r, c->kind);
    if (bare__is_word(t, "and")) return second(r, target, target.to, 0);
    if (bare__is_number(t)) {   /* slider "Volume" 40 (0..100) */
        char what[BARE_SHOWN];
        bare__read_wrong(r, "a number is checked with value and in quotes: %s", bare__shown(what, t->from, t->to));
        const Where number = { t->from, t->to }, to[] = { words("value \""), number, words("\"") };
        const char *end = t->to;
        BareRead ahead = *r;
        if (bare__read_next(&ahead) && ahead.tok.kind == BARE_TOK_WORD && *ahead.tok.from == '(') end = bare__printed(ahead.tok.from, r->end);
        if (end) repair(r, t->from, end, to, 3, number);
        return false;
    }
    if (strchr("[!(-", *t->from) || bare__printed(t->from, r->end) || bare__is_word(t, "disabled?")) return bare__leftover(r, c->kind);
    if (holds_element(r, target)) return false;
    c->want = bare__want_of(t);
    if (!c->want) {
        return bare__role_of(t) >= 0 ? bare__leftover(r, c->kind) : unknown_state(r, target);
    }
    if (!bare__read_next(r)) return false;
    if (c->want == BARE_WANT_COUNT && !bare__read_number(r, &count, &c->x)) return false;
    bool text = c->want == BARE_WANT_VALUE || c->want == BARE_WANT_CONTAINS;
    if (text) {
        if (!bare__read_string(r, c, bare__states[c->want], BARE_TEXT_ANY)) return false;
        if (c->want == BARE_WANT_CONTAINS && !c->text[0]) return bare__read_wrong(r, "contains \"\" is always true");
    }

    /* the command should end here */
    if (t->kind == BARE_TOK_END) return true;
    const char *before = bare__trim(r->begin, t->from);
    bool has_id = c->target.id[0] || c->target.has_index || c->target.in;
    size_t len;
    if (t->kind == BARE_TOK_STRING && text) return second(r, target, before, c->want);
    if (t->kind == BARE_TOK_STRING && !c->target.has_name && !c->target.in) return move(r, target, before, t->to);
    if (t->kind == BARE_TOK_ID && !has_id) {
        if (c->want == BARE_WANT_GONE || c->want == BARE_WANT_ABSENT) return bare__leftover(r, c->kind);   /* or is it another one? */
        return move(r, target, before, t->to);
    }
    if (bare__is_word(t, "in")) {
        BareRead ahead = *r;
        const char *end = bare__read_next(&ahead) ? element_end(ahead) : NULL;
        if (end) return move(r, target, before, end);
        return bare__read_wrong(r, "in and what follows it goes before the state");
    }
    if (bare__is_word(t, "and") || bare__is_word(t, "is") || bare__want_of(t)) return second(r, target, before, c->want);
    const BareHint *h = bare__hint_here(r, bare__state_hints, &len);
    if (h && (h->right[0] || bare__says_visible(t->from, t->to))) return second(r, target, before, c->want);
    if (h) return unknown_state(r, target);
    if (t->kind == BARE_TOK_WORD && bare__state_near(t->from, (size_t)(t->to - t->from))) return second(r, target, before, c->want);
    return bare__leftover(r, c->kind);
}
