/* suggest.c: what to write instead of a wrong line. The repairs that the reader noted are applied one after another until the line can
 * be read. A weak model copies what it's shown, so a suggestion that lost a word would make a test that passes for the wrong reason.
 * Everything is denied unless it's accounted for: loses_nothing looks at each repair, and is the only place that lets one through. */
#include "read.h"
#include <stdio.h>
#include <string.h>

#define SUGGESTED 200       /* a longer line isn't shown */

static bool space(char c) { return c == ' ' || c == '\t'; }

/* A line cut into what it says. Unlike the reader's tokens this works on wrong lines too. A ; is a word. */
typedef enum PieceKind { TEXT, ID, WORD, COMMENT } PieceKind;
typedef struct Piece {
    PieceKind   kind;
    const char *from, *to;      /* without the quotes or the # */
    bool        used;
} Piece;
typedef struct Line { Piece at[SUGGESTED]; int count; } Line;

static int other_quote(const char *s, const char *end) {
    uint32_t c = 0;
    int n = bare__utf8_read(s, end, &c);
    return c == '\'' || c == '`' || (c >= 0x2018 && c <= 0x201F) || c == 0xAB || c == 0xBB ? n : 0;
}

/* The end of a text that starts at s. NULL: it has none. */
static const char *text_end(const char *s, const char *end, bool plain) {
    for (; s < end; s++) {
        int n = plain ? *s == '"' : other_quote(s, end);
        if (n && (plain || s + n == end || space(s[n]) || s[n] == ';')) return s;
        if (plain && *s == '\\') s++;
    }
    return NULL;
}

/* Without what bare tree prints that can't be checked. false: more than there is room for. */
static bool cut_up(const char *s, const char *end, Line *out) {
    out->count = 0;
    while (s < end) {
        const char *printed = bare__printed(s, end);
        if (printed || space(*s)) { s = printed ? printed : s + 1; continue; }
        if (out->count == SUGGESTED) return false;
        Piece *p = &out->at[out->count];
        bool id = *s == '#';
        if (id && (s + 1 == end || space(s[1]))) {
            *p = (Piece){ COMMENT, s + 1, end, false };
            out->count++;
            return true;
        }
        const char *in = s + id;
        bool plain = *in == '"';
        int mark = plain ? 1 : id ? 0 : other_quote(in, end);
        const char *close = mark ? text_end(in + mark, end, plain) : NULL;
        if (close) {
            *p = (Piece){ id ? ID : TEXT, in + mark, close, false };
            s = close + (plain ? 1 : other_quote(close, end));
        } else if (plain) {         /* never closed: what follows are words, until a repair closes it */
            s = in + 1;
            continue;
        } else {
            for (s = in + (*in == ';'); s < end && *in != ';' && !space(*s) && *s != ';' && *s != '"'; s++) {}
            *p = (Piece){ id ? ID : WORD, in, s, false };
        }
        out->count++;
    }
    return true;
}

/* The same text; b may have more backslashes, which a repair adds. */
static bool same(const char *a, const char *a_end, const char *b, const char *b_end) {
    while (b < b_end) {
        if (a < a_end && *a == *b) a++;
        else if (*b != '\\') return false;
        b++;
    }
    return a == a_end;
}

static bool take(Line *l, PieceKind kind, const char *from, const char *to) {
    for (int i = 0; i < l->count; i++) {
        Piece *p = &l->at[i];
        if (!p->used && p->kind == kind && same(from, to, p->from, p->to)) return p->used = true;
    }
    return false;
}

/* What a line says is still there after this repair of it: each text, #id and word as often as before and as the same kind of thing. All
 * that can be missing are the words that the repair itself says in another way, those that mean nothing, and words that are a text now
 * because they got quotes. */
static bool loses_nothing(const char *s, const char *end, const BareRepair *f, const char *repaired, const char *repaired_end, bool turned) {
    Line was, now;
    if (!cut_up(s, end, &was) || !cut_up(repaired, repaired_end, &now)) return false;
    bool expects = false;
    for (int i = 0; i < now.count; i++) {
        BareToken t = { BARE_TOK_WORD, now.at[i].from, now.at[i].to, NULL, NULL, false };
        expects = expects || (now.at[i].kind == WORD && bare__is_word(&t, "expect"));
    }
    for (int i = 0; i < was.count; i++) {
        const Piece *p = &was.at[i];
        if (p->from < f->means_to && p->to > f->means) continue;
        if (take(&now, p->kind, p->from, p->to)) continue;
        if (p->kind != WORD) return false;
        int last = i;
        bool quoted = false;
        for (; !quoted && last < was.count && was.at[last].kind == WORD && bare__ordinary(was.at[last].from, was.at[last].to); last++) {
            if (last > i && bare__trim(p->from, was.at[last].from) != was.at[last - 1].to) break;   /* something printed is between them */
            quoted = take(&now, TEXT, p->from, was.at[last].to);
        }
        if (quoted) i = last - 1;
        else if (!bare__means_nothing(p->from, p->to, expects, turned)) return false;
    }
    return true;
}

/* ---- repairing ---------------------------------------------------------------- */

/* Reads all commands of a line. false: r is the first wrong one. */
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

/* The words that a repair says in another way are the author's own and in this order: a repair before it may have brought them together.
 * Quotes don't count, which another repair may have put there. */
static bool wrote(const char *s, const char *end, const char *from, const char *to) {
    if (to - from > 1 && *from == '"' && to[-1] == '"') from++, to--;
    size_t n = (size_t)(to - from);
    for (; (size_t)(end - s) >= n; s++) if (!memcmp(s, from, n)) return true;
    return false;
}

typedef struct Mended {
    const char *s, *end;        /* the author's line */
    char at[2][SUGGESTED + 4];
    int  count;
    bool comment, turned;       /* the line had one, and something in it is negated */
} Mended;

/* s to end: the line of r. Where it first can be repaired in two ways, each way gives one suggestion. */
static bool mend(const BareRead *r, const char *s, const char *end, int which, int depth, bool split, Mended *out) {
    const BareRepair *f = &r->repair[which];
    if (f->to > end) return false;  /* a repair opened a quote, and the comment is in it now */
    size_t before = (size_t)(f->from - s), n = strlen(f->text), after = (size_t)(end - f->to);
    if (before + n + after >= SUGGESTED) return false;
    char text[SUGGESTED + 4];
    memcpy(text, s, before);
    memcpy(text + before, f->text, n);
    memcpy(text + before + n, f->to, after);
    n = (size_t)(bare__trim(text, text + before + n + after) - text);
    if (!n || !wrote(out->s, out->end, f->means, f->means_to) || !loses_nothing(s, end, f, text, text + n, out->turned)) return false;
    memcpy(text + n, " #", 3);      /* the comment is still behind it, and mustn't hide anything now */
    BareRead again;
    if (readable(text, text + n + (out->comment ? 2 : 0), &again)) {
        memcpy(out->at[out->count], text, n);
        out->at[out->count++][n] = 0;
        return true;
    }
    bool any = false;
    for (int i = 0; depth < 8 && i < again.repairs && !(any && split); i++)
        any = mend(&again, text, text + n, i, depth + 1, split || again.repairs > 1, out) || any;
    return any;
}

void bare__suggest(const BareRead *r, const char *s, const char *end, char *out, size_t size) {
    Mended m;
    memset(&m, 0, sizeof m);
    while (s < end && space(*s)) s++;
    for (const char *c = s, *next; c < end; c = next) {
        const char *stop = bare__command_end(c, end, &next);
        if (stop < end && *stop == '#') end = stop, m.comment = true;
    }
    for (const char *c = s, *to; c < end; c = to + 1) {
        for (to = c; to < end && !space(*to); to++) {}
        m.turned = m.turned || bare__negates(c, to);
    }
    m.s = s, m.end = end;
    for (int i = 0; i < r->repairs; i++) mend(r, s, end, i, 0, r->repairs > 1, &m);
    char (*mended)[SUGGESTED + 4] = m.at;
    int n = m.count;
    if (n == 2 && !strcmp(mended[0], mended[1])) n = 1;
    size_t room = size - strlen(r->message) - 24;
    if (n == 2 && strlen(mended[0]) + strlen(mended[1]) > room) n = 0;   /* one of two would look certain */
    if (n == 1 && strlen(mended[0]) > room) n = 0;
    if (n == 2) snprintf(out, size, "%s. Did you mean: %s, or %s?", r->message, mended[0], mended[1]);
    else if (n) snprintf(out, size, "%s. Did you mean: %s?", r->message, mended[0]);
    else snprintf(out, size, "%s%s%s", r->message, r->example ? ". For example: " : "", r->example ? r->example : "");
}
