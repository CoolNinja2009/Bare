/* expect.c: reads an expect. Most of it is about wrong ones, where a repair must not lose a part of what is checked. */
#include "read.h"
#include "words.h"
#include <stdio.h>
#include <string.h>

/* The element as it was written. */
typedef struct Where { const char *from, *to; } Where;

static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool element(const BareToken *t) { return t->kind == BARE_TOK_ID || bare__role_of(t) >= 0; }
/* Words that say what an expect without a state says. */
static bool says_visible(const BareHint *h) {
    static const char *const words[] = { "visible", "exists", "shown", "present" };
    for (int i = 0; h && i < 4; i++) if (!strcmp(h->wrong, words[i])) return true;
    return false;
}
static const BareHint *state_hint(const BareRead *r, size_t *len) {
    return r->tok.kind == BARE_TOK_WORD ? bare__hint(bare__state_hints, r->tok.from, r->end, len) : NULL;
}

/* [from, to) becomes these pieces. Nothing when they're too long. */
static void repair(BareRead *r, const char *from, const char *to, const Where *piece, int pieces) {
    char text[sizeof r->repair[0].text];
    size_t n = 0;
    for (int i = 0; i < pieces; i++) {
        size_t k = (size_t)(piece[i].to - piece[i].from);
        if (n + k >= sizeof text) return;
        memcpy(text + n, piece[i].from, k);
        n += k;
    }
    text[n] = 0;
    bare__read_repair(r, from, to, text);
}
static Where words(const char *s) { return (Where){ s, s + strlen(s) }; }

/* The end of the element that starts at the token of r, NULL: it can't be read. */
static const char *element_end(BareRead r) {
    BareTarget t;
    memset(&t, 0, sizeof t);
    bool ok = bare__read_target(&r, &t, BARE_CMD_EXPECT);
    bare__free_target(&t);
    return ok ? bare__trim(r.begin, r.tok.from) : NULL;
}

/* A second check at the token of r, after what ends at `before`: another expect, of the same element unless it names one. */
static bool second(BareRead *r, Where target, const char *before) {
    bool after_state = before != target.to;
    if (bare__is_word(&r->tok, "and") && !bare__read_next(r)) return false;
    const BareToken *t = &r->tok;
    if (t->kind == BARE_TOK_END) return bare__read_wrong(r, "something is missing after \"and\"");
    size_t len = 0;
    const BareHint *h = state_hint(r, &len);
    bare__read_wrong(r, "one state per expect, so this takes two of them");
    if (element(t)) {
        /* #a and #b gone: both? Only one reading keeps the meaning when each has its state, or none has. */
        if ((bare__find_state(t->from, r->end) != NULL) == after_state) {
            const Where to[] = { words("; expect ") };
            repair(r, before, t->from, to, 1);
        }
    } else if (says_visible(h)) {
        const Where to[] = { words("; expect "), target };
        repair(r, before, t->from + len, to, 2);
    } else {
        const Where to[] = { words("; expect "), target, words(" ") };
        repair(r, before, t->from, to, 3);
    }
    return false;
}

/* What belongs to the element is behind the state: before it. */
static bool move(BareRead *r, Where target, const char *before, const char *end) {
    char what[BARE_SHOWN];
    bare__read_wrong(r, "%s goes before the state", bare__shown(what, r->tok.from, end));
    const Where to[] = { words(" "), { r->tok.from, end }, { target.to, before } };
    repair(r, target.to, end, to, 3);
    return false;
}

/* list "x" has list-item "y". False: it isn't that. */
static bool holds_element(BareRead *r, Where target) {
    size_t len = 0;
    const BareHint *h = state_hint(r, &len);
    bool has = h && (!strcmp(h->wrong, "has") || !strcmp(h->wrong, "have") || !strcmp(h->wrong, "to have") || !strcmp(h->wrong, "with"));
    if (bare__is_word(&r->tok, "contains")) has = true, len = 8;
    if (!has) return false;
    BareRead ahead = *r;
    ahead.at = r->tok.from + len;
    if (!bare__read_next(&ahead) || !element(&ahead.tok)) return false;
    bare__read_wrong(r, "an element in another one is checked by itself, with in");
    r->example = "expect list-item \"Milk\" in list \"Food\"";
    const char *end = element_end(ahead);
    if (!end) return true;
    const Where to[] = { { ahead.tok.from, end }, words(" in "), target };
    repair(r, target.from, end, to, 3);
    return true;
}

/* expect gone button "Save". False: it doesn't start with a state. */
static bool state_first(BareRead *r) {
    const BareToken t = r->tok;
    size_t len = (size_t)(t.to - t.from);
    BareWant want = bare__want_of(&t);
    const BareHint *h = want ? NULL : state_hint(r, &len);
    bool no = !want && !h && (bare__is_word(&t, "not") || bare__is_word(&t, "no"));
    if (!want && !h && !no) return false;
    char what[BARE_SHOWN];
    BareRead ahead = *r;
    ahead.at = t.from + len;
    const char *end = ahead.at;
    bool on = bare__read_next(&ahead);
    if (want >= BARE_WANT_VALUE && on && ahead.tok.kind != BARE_TOK_END) {   /* value "Ada" in edit "Name" */
        end = ahead.tok.to;
        on = bare__read_next(&ahead);
        if (on && (bare__is_word(&ahead.tok, "in") || bare__is_word(&ahead.tok, "of") || bare__is_word(&ahead.tok, "for")))
            on = bare__read_next(&ahead);
    }
    const char *from = ahead.tok.from;
    if (h && !h->right[0]) {
        bare__read_wrong(r, "leave out \"%s\"", bare__shown(what, t.from, end));
        bare__read_cut(r, t.from, end);
        return true;
    }
    if (no) bare__read_wrong(r, "for something that isn't there, name it and add gone or absent");
    else bare__read_wrong(r, "a state goes after its element: %s", bare__shown(what, t.from, end));
    if (!ahead.message[0] && ahead.tok.kind == BARE_TOK_END) return true;
    /* right behind the element. When that can't be read yet, at the end, but only if no other state is there */
    const char *at = on ? element_end(ahead) : NULL;
    bool other = bare__find_state(from, r->end) != NULL;
    if (no && other) return true;
    if (!at && other) return true;
    if (!at) at = r->end;
    const Where state = { t.from, end };
    for (int i = 0; i < 2; i++) {
        const char *right = no ? (i ? "absent" : "gone") : h ? (i ? h->other : h->right) : NULL;
        if (i && !right) break;
        const Where to[] = { { from, at }, words(" "), right ? words(right) : state };
        repair(r, t.from, at, to, 3);
    }
    return true;
}

static bool unknown_state(BareRead *r, Where target) {
    const BareToken t = r->tok;
    char what[BARE_SHOWN];
    size_t len = (size_t)(t.to - t.from);
    const char *near = bare__state_near(t.from, len);
    const BareHint *h = state_hint(r, &len);
    if (h && !h->right[0]) {
        bare__read_wrong(r, "leave out \"%s\"", bare__shown(what, t.from, t.from + len));
        BareRead ahead = *r;
        ahead.at = t.from + len;
        if (says_visible(h) && bare__read_next(&ahead) && (bare__is_word(&ahead.tok, "and") || bare__find_state(ahead.tok.from, ahead.end))) {
            r->at = ahead.at;
            r->tok = ahead.tok;
            if (!bare__is_word(&r->tok, "and") && element(&r->tok)) return false;
            bool and = bare__is_word(&r->tok, "and");
            if (and && !bare__read_next(r)) return false;
            if (r->tok.kind == BARE_TOK_END) return false;
            const Where to[] = { words("; expect "), target, words(" ") };
            bool names = element(&r->tok);
            if (!names || bare__find_state(r->tok.from, r->end)) repair(r, target.to, r->tok.from, to, names ? 1 : 3);
            return false;
        }
        bare__read_cut(r, t.from, t.from + len);
        return false;
    }
    bare__read_wrong(r, "unknown state \"%s\". States: gone, absent, checked, unchecked, selected, focused, enabled, disabled, "
                        "value \"text\", contains \"text\", count 3", bare__shown(what, t.from, t.from + len));
    if (h) {
        bare__read_repair(r, t.from, t.from + len, h->right);
        if (h->other) bare__read_repair(r, t.from, t.from + len, h->other);
    } else if (near) {
        bare__read_repair(r, t.from, t.to, near);
    }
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
        const Where to[] = { { t->in, t->in_to } };
        repair(r, t->from, t->to, to, 1);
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
    if (bare__is_word(t, "and")) return second(r, target, target.to);
    if (digit(*t->from) || (*t->from == '-' && t->to - t->from > 1 && digit(t->from[1]))) {   /* slider "Volume" 40 (0..100) */
        const char *end = bare__number_end(t, r->end);
        char what[BARE_SHOWN];
        bare__read_wrong(r, "a number is checked with value and in quotes: %s", bare__shown(what, t->from, t->to));
        const Where to[] = { words("value \""), { t->from, t->to }, words("\"") };
        repair(r, t->from, end, to, 3);
        return false;
    }
    if (strchr("[!(-", *t->from)) return bare__leftover(r, c->kind);
    if (holds_element(r, target)) return false;
    c->want = bare__want_of(t);
    if (!c->want) {
        bool remark = bare__is_word(t, "clickable?") || bare__is_word(t, "disabled?");
        return remark || bare__role_of(t) >= 0 ? bare__leftover(r, c->kind) : unknown_state(r, target);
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
    if (t->kind == BARE_TOK_STRING && text) {
        bare__read_wrong(r, "one text per expect, so this takes two of them");
        const Where to[] = { words("; expect "), target, words(" "), words(bare__states[c->want]), words(" ") };
        repair(r, before, t->from, to, 5);
        return false;
    }
    if (t->kind == BARE_TOK_STRING && !c->target.has_name && !c->target.in) return move(r, target, before, t->to);
    if (t->kind == BARE_TOK_ID && !has_id) {
        int had = r->repairs;
        bare__leftover(r, c->kind);          /* a comment, if it can be one */
        return r->repairs > had ? false : move(r, target, before, t->to);
    }
    if (bare__is_word(t, "in")) {
        BareRead ahead = *r;
        const char *end = bare__read_next(&ahead) ? element_end(ahead) : NULL;
        if (end) return move(r, target, before, end);
        return bare__read_wrong(r, "in and what follows it goes before the state");
    }
    if (bare__is_word(t, "and") || bare__is_word(t, "is") || bare__want_of(t)) return second(r, target, before);
    const BareHint *h = state_hint(r, &len);
    if (h && (h->right[0] || says_visible(h))) return second(r, target, before);
    if (h) return unknown_state(r, target);
    if (t->kind == BARE_TOK_WORD && bare__state_near(t->from, (size_t)(t->to - t->from))) return second(r, target, before);
    return bare__leftover(r, c->kind);
}
