/* read.c: see read.h. */
#include "read.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static bool space(char c) { return c == ' ' || c == '\t'; }
static bool alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

int bare__utf8_read(const char *text, const char *end, uint32_t *c) {
    const unsigned char *s = (const unsigned char *)text;
    int n = s[0] < 0x80 ? 1 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3 : s[0] >= 0xF0 && s[0] < 0xF5 ? 4 : 0;
    if (!n || end - text < n) return 0;
    *c = n == 1 ? s[0] : s[0] & (0x7Fu >> n);
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
        *c = *c << 6 | (s[i] & 0x3Fu);
    }
    bool longer = (n == 3 && *c < 0x800) || (n == 4 && *c < 0x10000);   /* than it needs to be */
    return longer || (*c >= 0xD800 && *c < 0xE000) || *c > 0x10FFFF ? 0 : n;
}

/* The closing quote of the string whose text starts at s, NULL: there is none. */
static const char *string_end(const char *s, const char *end) {
    for (; s < end; s++) {
        if (*s == '"') return s;
        if (*s == '\\' && ++s == end) break;
    }
    return NULL;
}

const char *bare__command_end(const char *s, const char *end, const char **next) {
    for (const char *c = s; c < end; c++) {
        if (*c == '"') {
            c = string_end(c + 1, end);
            if (!c) break;
        } else if (*c == ';') {
            *next = c + 1;
            return c;
        } else if (*c == '#' && (c == s || space(c[-1])) && (c + 1 == end || space(c[1]))) {
            *next = end;
            return c;
        }
    }
    *next = end;
    return end;
}

/* ---- words ------------------------------------------------------------------ */

bool bare__is_word(const BareToken *t, const char *word) {
    size_t n = strlen(word);
    return t->kind == BARE_TOK_WORD && (size_t)(t->to - t->from) == n && !memcmp(t->from, word, n);
}

bool bare__is_number(const BareToken *t) {
    if (t->kind != BARE_TOK_WORD) return false;
    const char *s = t->from + (*t->from == '-'), *digits = s;
    while (s < t->to && ((*s >= '0' && *s <= '9') || (*s == '.' && s > digits))) s++;
    return s > digits && s == t->to;
}

BareWant bare__want_of(const BareToken *t) {
    for (int w = 1; w < BARE_WANTS; w++) if (bare__is_word(t, bare__states[w])) return (BareWant)w;
    return BARE_WANT_VISIBLE;
}

int bare__role_of(const BareToken *t) {
    char name[24];
    size_t n = (size_t)(t->to - t->from);
    if (t->kind != BARE_TOK_WORD || n >= sizeof name) return -1;
    memcpy(name, t->from, n);
    name[n] = 0;
    BareRole role = bare__role_from(name);
    return role ? (int)role : strcmp(name, bare__role_name(BARE_ROLE_NONE)) ? -1 : 0;
}

const char *bare__trim(const char *s, const char *end) {
    while (end > s && space(end[-1])) end--;
    return end;
}

const char *bare__find_state(const char *s, const char *end) {
    while (s < end) {
        const char *printed = bare__printed(s, end);
        if (printed || space(*s)) { s = printed ? printed : s + 1; continue; }
        if (*s == '"') {
            const char *close = string_end(s + 1, end);
            if (!close) return NULL;
            s = close + 1;
            continue;
        }
        BareToken t = { BARE_TOK_WORD, s, s, NULL, NULL, false };
        while (t.to < end && !space(*t.to) && *t.to != '"') t.to++;
        size_t len;
        const BareHint *h = bare__hint(bare__state_hints, s, end, &len);
        const char *to = t.to;
        while (t.to > s + 1 && strchr(".,:;?!)", t.to[-1])) t.to--;
        if (bare__want_of(&t) || (h && h->right[0]) || bare__says_visible(t.from, t.to) || bare__negates(t.from, t.to) ||
            (!bare__role_near(t.from, (size_t)(t.to - t.from)) && bare__state_near(t.from, (size_t)(t.to - t.from)))) return s;
        s = to;
    }
    return NULL;
}

/* 0 as count takes it: 00 and -0 too. With what may be around it: '0' and "0," lose that in a repair. */
static bool zero(const char *s, const char *to) {
    while (s < to && !alnum(*s)) s++;
    while (to > s && !alnum(to[-1])) to--;
    for (const char *c = s; c < to; c++) if (*c != '0') return false;
    return s < to;
}

bool bare__must_be_gone(const BareRead *r) {
    bool quoted = false, counts = false, none = false;
    for (const char *s = r->begin; s < r->end;) {
        if (*s == '"') quoted = !quoted;
        if (space(*s) || *s == '"') { s++; continue; }
        BareToken t = { BARE_TOK_WORD, s, s, NULL, NULL, false };
        while (t.to < r->end && !space(*t.to) && *t.to != '"') t.to++;
        s = t.to;
        size_t len = 0;
        const BareHint *h = quoted ? NULL : bare__hint(bare__state_hints, t.from, r->end, &len);
        if (h) s = t.from + len;                                   /* not enabled says disabled */
        const char *is = h ? h->right : quoted ? NULL : bare__state_near(t.from, (size_t)(t.to - t.from));
        if (is && (!strcmp(is, "gone") || !strcmp(is, "absent"))) return true;
        BareWant want = bare__want_of(&t);                         /* also in quotes: a repair may take them off */
        if (want == BARE_WANT_GONE || want == BARE_WANT_ABSENT || (!h && !quoted && bare__negates(t.from, t.to))) return true;
        counts = counts || want == BARE_WANT_COUNT || (is && !strcmp(is, "count"));
        none = none || zero(t.from, t.to);
    }
    return counts && none;   /* count 0 passes with nothing there too. Wherever the two are: a repair may bring them together */
}

/* ---- errors ----------------------------------------------------------------- */

const char *bare__shown(char *buf, const char *s, const char *end) {
    size_t n = 0;
    while (s < end) {
        uint32_t c;
        int k = bare__utf8_read(s, end, &c);
        if (!k) break;
        if (n + (size_t)k > BARE_SHOWN - 4) { memcpy(buf + n, "...", 3); n += 3; break; }
        memcpy(buf + n, s, (size_t)k);
        if (*s == '\t') buf[n] = ' ';
        n += (size_t)k, s += k;
    }
    buf[n] = 0;
    return buf;
}

bool bare__read_wrong(BareRead *r, const char *fmt, ...) {
    if (r->message[0]) return false;
    va_list args;
    va_start(args, fmt);
    vsnprintf(r->message, sizeof r->message, fmt, args);
    va_end(args);
    return false;
}

void bare__read_repair(BareRead *r, const char *from, const char *to, const char *text) {
    size_t n = strlen(text);
    if (r->repairs == 2 || n >= sizeof r->repair[0].text) return;
    BareRepair *f = &r->repair[r->repairs++];
    f->from = f->means = f->means_to = from;
    f->to = to;
    memcpy(f->text, text, n + 1);
}

void bare__read_replace(BareRead *r, const char *from, const char *to, const char *text) {
    int had = r->repairs;
    bare__read_repair(r, from, to, text);
    if (r->repairs > had) r->repair[had].means_to = to;
}

void bare__read_unquote(BareRead *r, const BareToken *t) {
    char out[32];
    size_t n = (size_t)(t->in_to - t->in);
    if (!n || n >= sizeof out) return;
    for (const char *c = t->in; c < t->in_to; c++) if (!alnum(*c) && !strchr("+-.", *c)) return;   /* one word, not a whole command */
    memcpy(out, t->in, n);
    out[n] = 0;
    bare__read_replace(r, t->from, t->to, out);
}

void bare__read_cut(BareRead *r, const char *from, const char *to) {
    while (to < r->end && space(*to)) to++;
    bare__read_repair(r, from, to, "");
}

void bare__read_quote(BareRead *r, const char *before, const char *from, const char *to) {
    char out[sizeof r->repair[0].text];
    size_t n = strlen(before);
    if (n + 2 * (size_t)(to - from) + 3 > sizeof out) return;
    memcpy(out, before, n);
    out[n++] = '"';
    for (const char *c = from; c < to; c++) {
        if (*c == '"' || *c == '\\') out[n++] = '\\';
        out[n++] = *c;
    }
    out[n++] = '"';
    out[n] = 0;
    bare__read_repair(r, from, to, out);
}

/* ---- tokens ----------------------------------------------------------------- */

/* A quotation mark that isn't ": its bytes, 0 = none. Text from web pages and word processors has them. */
static int other_quote(const char *s, const char *end) {
    uint32_t c = 0;
    int n = s < end ? bare__utf8_read(s, end, &c) : 0;
    if (!n) return 0;
    return c == '\'' || c == '`' || (c >= 0x2018 && c <= 0x201F) || c == 0xAB || c == 0xBB ? n : 0;
}

static bool wrong_quotes(BareRead *r, const char *from) {
    const char *in = from + other_quote(from, r->end);
    for (const char *c = in; c < r->end; c++) {
        int n = other_quote(c, r->end);
        if (!n || (c + n < r->end && !space(c[n]))) continue;   /* the ' of Don't isn't the end */
        bare__read_wrong(r, "text goes in double quotes, not in %.*s", (int)(in - from), from);
        bare__read_quote(r, "", in, c);
        if (r->repairs) r->repair[0].from = from, r->repair[0].to = c + n;
        return false;
    }
    return bare__read_wrong(r, "text goes in double quotes, not in %.*s", (int)(in - from), from);
}

/* What bare__seen_print writes without quotes. */
static bool plain_in_id(const char *s, int n, uint32_t c) {
    if (n > 1) return c != 0xA0 && c != 0x3000 && c != 0x2028 && c != 0x2029;
    return alnum(*s) || strchr("_-.:/[]", *s) != NULL;
}

static bool read_id(BareRead *r, BareToken *t) {
    const char *s = r->at + 1, *end = r->end, *bad = NULL;
    char what[BARE_SHOWN];
    t->kind = BARE_TOK_ID;
    t->in = s;
    int n = 1;
    for (; s < end && !space(*s) && *s != '"'; s += n) {
        uint32_t c = 0;
        n = bare__utf8_read(s, end, &c);
        if (!n) return bare__read_wrong(r, "bytes that aren't UTF-8");
        if (!bad && !plain_in_id(s, n, c)) bad = s;
    }
    t->in_to = t->to = r->at = s;
    if (bad) {
        bare__read_wrong(r, "an ID with other characters than letters, digits and _ - . : / [ ] goes in quotes: %s",
                         bare__shown(what, t->from, s));
        if (!bare__must_be_gone(r)) bare__read_quote(r, "", t->in, s);
        return false;
    }
    if (s == t->in) return bare__read_wrong(r, "there is no ID after the #");
    return true;
}

static bool read_string(BareRead *r, BareToken *t, const char *open) {
    char what[BARE_SHOWN];
    t->quoted = true;
    t->in = open + 1;
    t->in_to = string_end(t->in, r->end);
    if (!t->in_to) {
        bare__read_wrong(r, "the closing \" is missing: %s", bare__shown(what, open, r->end));
        const char *semicolon = memchr(open, ';', (size_t)(r->end - open)), *to = semicolon ? semicolon : r->end;
        BareRead command = *r;
        command.end = to;
        if (!bare__must_be_gone(&command)) bare__read_repair(r, to, to, "\"");   /* a command after a ; is likelier than a text with one */
        return false;
    }
    t->to = r->at = t->in_to + 1;
    if (r->at == r->end || space(*r->at)) return true;
    if (r->end - r->at >= 3 && !memcmp(r->at, "...", 3))
        return bare__read_wrong(r, "%s... is only the start of a long text. Use the element's #id, or contains with a part of "
                                   "the text",
                                bare__shown(what, open, t->to));
    return bare__read_wrong(r, "there is something right after the closing quote of %s. Put a space there, and write a \" inside a "
                               "text as \\\"", bare__shown(what, open, t->to));
}

bool bare__read_next(BareRead *r) {
    while (r->at < r->end && space(*r->at)) r->at++;
    BareToken *t = &r->tok;
    r->before = *t;
    memset(t, 0, sizeof *t);
    t->from = t->to = r->at;
    if (r->at == r->end) return true;
    if (*r->at == '"') {
        t->kind = BARE_TOK_STRING;
        return read_string(r, t, r->at);
    }
    if (*r->at == '#') {
        if (r->at + 1 == r->end || r->at[1] != '"') return read_id(r, t);
        t->kind = BARE_TOK_ID;
        return read_string(r, t, r->at + 1);
    }
    if (other_quote(r->at, r->end)) return wrong_quotes(r, r->at);
    t->kind = BARE_TOK_WORD;
    while (r->at < r->end && !space(*r->at) && *r->at != '"') {
        if ((unsigned char)r->at[0] == 0xC2 && r->at + 1 < r->end && (unsigned char)r->at[1] == 0xA0) {
            bare__read_wrong(r, "there is a no-break space, which only looks like a space");
            bare__read_replace(r, r->at, r->at + 2, " ");
            return false;
        }
        r->at++;
    }
    t->to = r->at;
    return true;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

long bare__read_text(BareRead *r, const BareToken *t, char *out, size_t size) {
    size_t n = 0;
    char what[BARE_SHOWN];
    for (const char *s = t->in; s < t->in_to; s++) {
        char c = *s;
        if (c == '\\' && t->quoted) {
            const char *from = s++;   /* there is a character after it, or it would have hidden the closing quote */
            int a = *s == 'x' && t->in_to - s > 2 ? hex(s[1]) : -1, b = a >= 0 ? hex(s[2]) : -1;
            if (*s == '"' || *s == '\\') c = *s;
            else if (*s == 'n') c = '\n';
            else if (*s == 't') c = '\t';
            else if (b >= 0 && a * 16 + b) { c = (char)(a * 16 + b); s += 2; }
            else if (b >= 0) { bare__read_wrong(r, "a text can't hold \\x00"); return -1; }
            else {
                uint32_t u;
                int k = bare__utf8_read(s, t->in_to, &u);
                bare__read_wrong(r, "%s isn't an escape. There are \\\" \\\\ \\n \\t and \\x with two hex digits; a \\ itself is "
                                    "\\\\",
                                 bare__shown(what, from, s + k));
                bare__read_repair(r, from, s, "\\\\");
                return -1;
            }
        }
        if (n + 1 < size) out[n] = c;
        n++;
    }
    if (size) out[n < size ? n : size - 1] = 0;
    return (long)n;
}
