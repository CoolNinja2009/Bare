/* suggest.c: what to write instead of a wrong command. The repairs that the reader noted are applied one after another until the
 * line can be read. A weak model copies what it's shown, so a suggestion that lost a check would make a test that passes for
 * the wrong reason. keeps_all is the one place that decides whether it may be shown. */
#include "read.h"
#include "words.h"
#include <stdio.h>
#include <string.h>

#define SUGGESTED 200       /* a longer line isn't shown */
#define PIECES    128

static bool space(char c) { return c == ' ' || c == '\t'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }
static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* A line cut into what it says. Unlike the reader's tokens this works on wrong lines too. */
typedef enum PieceKind { TEXT, ID, WORD, COMMENT } PieceKind;
typedef struct Piece {
    PieceKind   kind;
    const char *from, *to;      /* without the quotes or the # */
    bool        open;           /* after a quotation mark that is never closed: it may belong to a text */
    bool        used;
} Piece;

static int other_quote(const char *s, const char *end) {
    uint32_t c = 0;
    int n = bare__utf8_read(s, end, &c);
    return c == '\'' || c == '`' || (c >= 0x2018 && c <= 0x201F) || c == 0xAB || c == 0xBB ? n : 0;
}

/* The end of a text that starts at s, after a mark of `n` bytes. NULL: it has none. */
static const char *text_end(const char *s, const char *end, bool plain) {
    for (; s < end; s++) {
        if (plain) {
            if (*s == '"') return s;
            if (*s == '\\') s++;
        } else {
            int n = other_quote(s, end);
            if (n && (s + n == end || space(s[n]) || s[n] == ';')) return s;
        }
    }
    return NULL;
}

/* -1: more than there is room for */
static int cut_up(const char *s, const char *end, Piece *out) {
    int n = 0;
    bool open = false;
    while (s < end) {
        if (space(*s) || *s == ';') { s++; continue; }
        if (n == PIECES) return -1;
        Piece *p = &out[n];
        *p = (Piece){ WORD, s, s, open, false };
        bool id = *s == '#';
        if (id && (s + 1 == end || space(s[1]))) {
            *p = (Piece){ COMMENT, s + 1, end, open, false };
            return n + 1;
        }
        if (*s == '[' || *s == '(') {   /* a place or a range of bare tree */
            const char *c = s + 1;
            while (c < end && (digit(*c) || strchr(" ,.x-", *c))) c++;
            if (c < end && *c == (*s == '[' ? ']' : ')')) { s = c + 1; continue; }
        }
        if (*s == '!') {                /* and its remarks */
            static const char *const remarks[] = { "! no name", "! no role", "! .a11y.disabled" };
            for (int i = 0; i < 3; i++)
                if ((size_t)(end - s) >= strlen(remarks[i]) && !memcmp(s, remarks[i], strlen(remarks[i]))) return n;
        }
        const char *mark = id ? s + 1 : s;
        int size = *mark == '"' ? 1 : id ? 0 : other_quote(mark, end);
        const char *close = size ? text_end(mark + size, end, *mark == '"') : NULL;
        if (size && !close) { open = true; s = mark + size; continue; }
        if (close) {
            *p = (Piece){ id ? ID : TEXT, mark + size, close, open, false };
            s = close + (*mark == '"' ? 1 : other_quote(close, end));
        } else {
            for (s = mark; s < end && !space(*s) && *s != ';' && *s != '"'; s++)
                if (!id && s > mark && *s == '#' && s + 1 < end && !space(s[1])) break;   /* button#save */
            *p = (Piece){ id ? ID : WORD, mark, s, open, false };
        }
        n++;
    }
    return n;
}

/* The same text. The number of backslashes doesn't count: a repair adds them. */
static bool same(const char *a, const char *a_end, const char *b, const char *b_end) {
    for (;;) {
        while (a < a_end && *a == '\\') a++;
        while (b < b_end && *b == '\\') b++;
        if (a == a_end || b == b_end) return a == a_end && b == b_end;
        if (*a++ != *b++) return false;
    }
}

static bool is(const Piece *p, const char *word) {
    size_t n = strlen(word);
    if ((size_t)(p->to - p->from) != n) return false;
    for (size_t i = 0; i < n; i++) if (lower(p->from[i]) != word[i]) return false;
    return true;
}

typedef struct Line { Piece at[PIECES]; int count; } Line;

/* Takes the word from the suggestion: each of its words stands for one of the original. */
static bool take_word(Line *l, const char *word) {
    for (int i = 0; i < l->count; i++)
        if (l->at[i].kind == WORD && !l->at[i].used && is(&l->at[i], word)) return l->at[i].used = true;
    return false;
}
static bool in_a_text(const Line *l, const char *from, const char *to, bool number) {
    size_t n = (size_t)(to - from);
    for (int i = 0; i < l->count; i++) {
        const Piece *p = &l->at[i];
        if (p->kind == ID || p->kind == COMMENT || (p->kind == WORD && !number)) continue;
        for (const char *c = p->from; (size_t)(p->to - c) >= n; c++) {
            if (memcmp(c, from, n)) continue;
            if (!number || ((c == p->from || !digit(c[-1])) && (c + n == p->to || !digit(c[n])))) return true;
        }
    }
    return false;
}

static bool keeps_numbers(const Piece *p, const Line *in) {
    for (const char *c = p->from; c < p->to;) {
        if (!digit(*c)) { c++; continue; }
        const char *from = c;
        while (c < p->to && (digit(*c) || (*c == '.' && c + 1 < p->to && digit(c[1])))) c++;
        if (!in_a_text(in, from, c, true)) return false;
    }
    return true;
}

/* Only words follow, none of them a check: what was meant as a comment. */
static bool can_be_comment(const Line *l, int i) {
    if (i + 1 >= l->count) return false;
    for (i++; i < l->count; i++) if (l->at[i].kind != WORD || digit(*l->at[i].from)) return false;
    return true;
}

/* Every text, #id, number, state and role of the original is in the suggestion, apart from words that the lists in words.c replace,
 * and those have to be there as what they mean. */
static bool keeps_all(const char *s, const char *end, const char *suggestion) {
    Line was, now;
    was.count = cut_up(s, end, was.at);
    now.count = cut_up(suggestion, suggestion + strlen(suggestion), now.at);
    if (was.count < 0 || now.count < 0) return false;
    bool expects = false;
    for (int i = 0; i < now.count; i++) expects = expects || is(&now.at[i], "expect");
    for (int i = 0; i < was.count; i++) {
        Piece *p = &was.at[i];
        if (p->kind == TEXT || p->kind == ID) {
            bool found = false;
            for (int k = 0; k < now.count && !found; k++) {
                Piece *q = &now.at[k];
                bool fits = q->kind == p->kind || (p->kind == TEXT && q->kind == WORD);   /* "3" can become 3 */
                if (q->used || !fits || !same(p->from, p->to, q->from, q->to)) continue;
                found = q->used = true;
            }
            if (!found && p->kind == ID && now.count && now.at[now.count - 1].kind == COMMENT && can_be_comment(&was, i) &&
                !bare__find_state(p->from, end)) return true;
            if (!found && !(p->open && in_a_text(&now, p->from, p->to, false))) return false;
            continue;
        }
        if (p->kind == COMMENT) return false;
        /* a word */
        size_t len = 0;
        const BareHint *h = bare__hint(bare__state_hints, p->from, end, &len);
        const BareHint *role = h ? NULL : bare__hint(bare__role_hints, p->from, end, &len);
        while (p->to > p->from + 1 && strchr(".,:?!)", p->to[-1])) p->to--;
        size_t n = (size_t)(p->to - p->from);
        if (h && expects) {
            while (i + 1 < was.count && was.at[i + 1].from < p->from + len) i++;
            if (h->right[0] && !take_word(&now, h->right) && !(h->other && take_word(&now, h->other)) &&
                !in_a_text(&now, p->from, p->from + len, false)) return false;
            continue;
        }
        if (expects && bare__negates(p->from, p->to)) {   /* inside a new name it would be lost, too */
            if (!take_word(&now, "gone") && !take_word(&now, "absent") && !(p->open && in_a_text(&now, p->from, p->to, false))) return false;
            continue;
        }
        if (!keeps_numbers(p, &now)) return false;
        const char *must = NULL;
        for (int w = 1; w < BARE_WANTS; w++) if (is(p, bare__states[w])) must = bare__states[w];
        /* list "x" contains list-item "y" checks no text */
        if (must && is(p, "contains") && i + 1 < was.count && was.at[i + 1].kind != TEXT && take_word(&now, "in")) continue;
        for (int r = 0; r < BARE_ROLE_COUNT; r++) if (bare__roles[r] && is(p, bare__roles[r])) must = bare__roles[r];
        bool guess = !must;   /* it may also be a part of a name */
        if (!must && i && role && role->right[0]) must = role->right;
        if (!must && i && expects) must = bare__state_near(p->from, n);
        if (must && !take_word(&now, must) && !((guess || p->open) && in_a_text(&now, p->from, p->to, false))) return false;
    }
    return true;
}

/* ---- repairing ---------------------------------------------------------------- */

/* Reads all commands of a repaired line. false: r is the first wrong one. */
static bool readable(const char *s, const char *end, BareRead *r) {
    memset(r, 0, sizeof *r);
    bool exit = false;
    while (s < end) {
        const char *next, *stop = bare__command_end(s, end, &next), *comment = stop < end && *stop == '#' ? end : NULL;
        while (s < stop && space(*s)) s++;
        stop = bare__trim(s, stop);
        if (s < stop) {
            BareCommand c;
            if (exit || !bare__read_command(r, &c, s, stop, comment)) return false;
            exit = c.kind == BARE_CMD_EXPECT_EXIT;
            bare__free_command(&c);
        }
        s = next;
    }
    return true;
}

typedef struct Mended { char at[2][SUGGESTED]; int count; } Mended;

/* line to line_end holds the command of r. Where it first can be repaired in two ways, each way gives one suggestion. */
static bool mend(const BareRead *first, const char *line, const char *line_end, const BareRead *r, int which, int depth, bool split,
                 Mended *out) {
    const BareRepair *f = &r->repair[which];
    size_t before = (size_t)(f->from - line), n = strlen(f->text), after = (size_t)(line_end - f->to);
    if (before + n + after >= SUGGESTED) return false;
    char text[SUGGESTED];
    memcpy(text, line, before);
    memcpy(text + before, f->text, n);
    memcpy(text + before + n, f->to, after);
    n = (size_t)(bare__trim(text, text + n + before + after) - text);
    text[n] = 0;
    BareRead again;
    if (readable(text, text + n, &again)) {
        if (!n || !keeps_all(first->begin, first->end, text)) return false;
        memcpy(out->at[out->count++], text, n + 1);
        return true;
    }
    bool any = false;
    for (int i = 0; depth < 8 && i < again.repairs && !(any && split); i++)
        any = mend(first, text, text + n, &again, i, depth + 1, split || again.repairs > 1, out) || any;
    return any;
}

void bare__suggest(const BareRead *r, char *out, size_t size) {
    Mended m;
    m.count = 0;
    for (int i = 0; i < r->repairs; i++) mend(r, r->begin, r->end, r, i, 0, r->repairs > 1, &m);
    char (*mended)[SUGGESTED] = m.at;
    int n = m.count;
    if (n == 2 && !strcmp(mended[0], mended[1])) n = 1;
    size_t room = size - strlen(r->message) - 24;
    if (n == 2 && strlen(mended[0]) + strlen(mended[1]) > room) n = 0;   /* one of two would look certain */
    if (n == 1 && strlen(mended[0]) > room) n = 0;
    if (n == 2) snprintf(out, size, "%s. Did you mean: %s, or %s?", r->message, mended[0], mended[1]);
    else if (n) snprintf(out, size, "%s. Did you mean: %s?", r->message, mended[0]);
    else snprintf(out, size, "%s%s%s", r->message, r->example ? ". For example: " : "", r->example ? r->example : "");
}
